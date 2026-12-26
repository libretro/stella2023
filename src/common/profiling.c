/*============================================================================
//
//   SSSS    tt          lll  lll
//  SS  SS   tt           ll   ll
//  SS     tttttt  eeee   ll   ll   aaaa
//   SSSS    tt   ee  ee  ll   ll      aa
//      SS   tt   eeeeee  ll   ll   aaaaa  --  "An Atari 2600 VCS Emulator"
//  SS  SS   tt   ee      ll   ll  aa  aa
//   SSSS     ttt  eeeee llll llll  aaaaa
//
// Copyright (c) 1995-2024 by Bradford W. Mott, Stephen Anthony
// and the Stella Team
//
// See the file "License.txt" for information on usage and redistribution of
// this file, and for a DISCLAIMER OF ALL WARRANTIES.
//==========================================================================*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <features/features_cpu.h>

#include "cart_create.h"
#include "controller.h"
#include "emulation_timing.h"
#include "fs_node.h"
#include "machine.h"
#include "md5_text.h"
#include "profiling.h"
#include "tia.h"

#define DEFAULT_SECONDS 60

static void on_message(void *data, const char *text)
{
   (void)data;
   (void)text;
}

/* Finds out how many lines the picture has. */
static enum frame_layout detect_layout(machine_t *machine)
{
   frame_manager_t detector;
   enum frame_layout layout;
   int i;

   printf("detecting frame layout... ");
   fflush(stdout);
   frame_manager_init(&detector, FRAME_MANAGER_DETECTOR);
   tia_set_frame_manager(&machine->tia, &detector, false);
   system_reset(&machine->system, false);
   for (i = 0; i < 60; i++)
      machine_run(machine, NULL, MACHINE_FRAME_CYCLES);
   layout = frame_manager_detected_layout(&detector, false, false);
   tia_set_frame_manager(&machine->tia, &machine->frame_manager, false);
   printf("%s\n", layout == FRAME_LAYOUT_PAL ? "PAL" : "NTSC");
   return layout;
}

static bool measure(machine_t *machine, int seconds)
{
   enum frame_layout layout = detect_layout(machine);
   tia_t *tia               = &machine->tia;
   uint64_t cycles          = 0;
   int percent              = 0;
   dispatch_result_t result;
   emulation_timing_t timing;
   uint64_t wanted;
   int64_t start;

   tia_set_layout(tia, layout);
   system_reset(&machine->system, false);

   emulation_timing_init(&timing);
   timing.is_50hz = layout == FRAME_LAYOUT_PAL;
   timing.console = layout == FRAME_LAYOUT_PAL ? CONSOLE_PAL : CONSOLE_NTSC;
   emulation_timing_update(&timing);
   wanted = (uint64_t)seconds * timing.cycles_per_second;

   printf("0%%");
   fflush(stdout);
   dispatch_result_init(&result);
   dispatch_result_set_ok(&result, 0);
   start = cpu_features_get_time_usec();
   while (cycles < wanted && result.status == DISPATCH_OK)
   {
      int now;

      machine_run(machine, &result, MACHINE_FRAME_CYCLES);
      cycles += result.cycles;
      if (tia_new_frame_pending(tia))
         tia_render_to_frame_buffer(tia);

      now = cycles < wanted ? (int)(100 * cycles / wanted) : 100;
      if (percent == now)
         continue;
      for (; percent < now; percent++)
         if (percent && percent % 10 == 0)
            printf("%d%%", percent);
         else
            printf(".");
      fflush(stdout);
   }
   if (result.status != DISPATCH_OK)
   {
      printf("\nERROR: emulation failed after %lu cycles\n", (unsigned long)cycles);
      return false;
   }
   printf("100%%\nreal time: %g seconds\n",
         (double)(cpu_features_get_time_usec() - start) / 1e6);
   return true;
}

static bool run_machine(cartridge_t *cart, settings_t *settings, int seconds)
{
   rng_t rng          = { 0 };
   events_t *events   = (events_t*)calloc(1, sizeof(*events));
   machine_t *machine = NULL;
   controller_t *controllers[2];
   controller_config_t joystick;
   system_host_t host;
   bool is_done = false;
   int i;

   memset(&host, 0, sizeof(host));
   memset(&joystick, 0, sizeof(joystick));
   controllers[0] = controllers[1] = NULL;
   host.settings  = settings;
   if (events && (machine = machine_new(&rng, &cart->device, &host)))
   {
      joystick.events = events;
      joystick.system = &machine->system;
      joystick.type   = CONTROLLER_JOYSTICK;
      for (i = 0; i < 2; i++)
      {
         joystick.jack  = i ? CONTROLLER_JACK_RIGHT : CONTROLLER_JACK_LEFT;
         controllers[i] = controller_new(&joystick);
      }
   }

   if (machine && controllers[0] && controllers[1])
   {
      switches_init(&machine->switches, events, SWITCH_COLOR | SWITCH_LEFT_A | SWITCH_RIGHT_A,
            false);
      machine_plug(machine, controllers[0], controllers[1]);
      system_initialize(&machine->system);
      is_done = measure(machine, seconds);
   }
   else
      printf("ERROR: no memory for the emulation\n");

   controller_delete(controllers[0]);
   controller_delete(controllers[1]);
   machine_delete(machine);
   free(events);
   return is_done;
}

static bool run_rom(const char *path, int seconds, settings_t *settings)
{
   fs_node_t node = { NULL, NULL, 0, 0, FS_NOTHING };
   const char *error;
   cart_source_t source;
   cartridge_t *cart;
   fs_data_t rom;
   bool is_done = false;

   if (!*path || !fs_node_init(&node, path) || !fs_node_is_file(&node))
      printf("ERROR: %s is not a ROM image\n", path);
   else if ((error = fs_node_open(&node, &rom, 0)))
      printf("ERROR: unable to read %s: %s\n", path, error);
   else
   {
      memset(&source, 0, sizeof(source));
      source.image    = rom.data;
      source.size     = rom.size;
      source.path     = fs_node_path(&node);
      source.type     = "";
      source.settings = settings;
      source.message  = on_message;
      md5_text(rom.data, rom.size, source.md5);
      cart = cart_create(&source);
      fs_data_close(&rom);
      if (cart)
      {
         is_done = run_machine(cart, settings, seconds);
         cartridge_delete(cart);
      }
      else
         printf("ERROR: %s\n", source.error);
   }
   fs_node_free(&node);
   return is_done;
}

bool profiling_run(const char *const *roms, int count)
{
   settings_t settings;
   bool is_done = true;

   if (!settings_init(&settings))
      return false;
   settings_set(&settings, "fastscbios", "1");

   printf("Profiling Stella...\n");
   for (; count-- > 0 && is_done; roms++)
   {
      const char *end = strchr(*roms, ':');
      size_t length   = end ? (size_t)(end - *roms) : strlen(*roms);
      int seconds     = end ? atoi(end + 1) : 0;
      char *path      = (char*)malloc(length + 1);

      if (!path)
         return false;
      memcpy(path, *roms, length);
      path[length] = '\0';
      if (seconds <= 0)
         seconds = DEFAULT_SECONDS;
      printf("\nrunning %s for %d seconds...\n", path, seconds);
      is_done = run_rom(path, seconds, &settings);
      free(path);
   }
   settings_free(&settings);
   return is_done;
}
