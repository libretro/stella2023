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
/*
  Checks the states of the player, in files and for the time machine, the
  emulation on a thread of its own, and how the frames are counted.

  Build and run, from the top of the tree:

    cc -std=c89 -D_GNU_SOURCE -DHAVE_THREADS -Isrc/emucore \
       -Isrc/emucore/tia -Isrc/common \
       -Ilibretro-common/include test/libretro/states_test.c \
       src/common/rewind.c src/common/state_manager.c \
       src/common/fps_meter.c src/emucore/emulation_worker.c \
       src/emucore/console.c src/emucore/cart*.c \
       src/emucore/emulation_timing.c src/common/audio_queue.c \
       src/emucore/plus_rom.c src/emucore/controller_type.c \
       src/emucore/bankswitch.c src/emucore/rom_detect.c \
       src/emucore/md5_text.c src/emucore/thumbulator.c \
       src/emucore/properties.c src/emucore/def_props.c \
       src/emucore/machine.c \
       src/emucore/system.c src/emucore/switches.c src/emucore/m6502.c \
       src/emucore/m6532.c src/emucore/serializer.c \
       src/emucore/controller.c src/emucore/ctrl_*.c src/emucore/eeprom.c \
       src/emucore/tia/tia.c src/emucore/tia/tia_audio.c \
       src/emucore/tia/tia_input.c src/emucore/tia/delay_queue.c \
       src/emucore/tia/draw_counter_decodes.c \
       src/emucore/tia/frame-manager/frame_manager.c \
       src/emucore/settings.c src/common/audio_settings.c src/common/logger.c \
       libretro-common/rthreads/rthreads.c \
       libretro-common/rthreads/retro_eventcount.c \
       libretro-common/queues/retro_spsc.c libretro-common/utils/md5.c \
       libretro-common/string/stdstring.c libretro-common/string/rstrtod.c \
       libretro-common/compat/compat_strl.c \
       libretro-common/encodings/encoding_utf.c -lpthread -lm -o states_test \
       && ./states_test
*/
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cart_create.h"
#include "emulation_worker.h"
#include "fps_meter.h"
#include "state_manager.h"

static int failures;
static settings_t settings;
static audio_settings_t audio;
static properties_t properties;
static events_t events;
static rng_t rng;
static uint8_t image[4096];
static char said[400];
static bool said_wind;

static void check(bool ok, const char *what)
{
   if (ok)
      return;
   printf("FAILED: %s (\"%s\")\n", what, said);
   failures++;
}

static void check_said(const char *text)
{
   check(!strcmp(said, text), text);
}

static void on_said(void *data, const char *text, bool is_wind)
{
   (void)data;
   strcpy(said, text);
   said_wind = is_wind;
}

static void on_message(void *data, const char *text)  { (void)data; (void)text; }
static void on_gauge(void *data, const char *what, const char *text, int value, int min, int max)
{
   (void)data; (void)what; (void)text; (void)value; (void)min; (void)max;
}
static void on_event(void *data)                      { (void)data; }
static bool on_question(void *data)                   { (void)data; return false; }
static bool on_format(void *data)                     { (void)data; return true; }
static void on_phosphor(void *data, bool enable, int blend)
{
   (void)data; (void)enable; (void)blend;
}
static void on_detected(void *data, bool enable)      { (void)data; (void)enable; }
static void on_audio(void *data, audio_queue_t *queue, const emulation_timing_t *timing)
{
   (void)data; (void)queue; (void)timing;
}
static void on_map(void *data, enum controller_type type, enum controller_jack jack,
      enum controller_type first, enum controller_type second)
{
   (void)data; (void)type; (void)jack; (void)first; (void)second;
}

/* 262 lines per frame, which are counted at $80 */
static console_t *make_console(cartridge_t **cart)
{
   static const uint8_t program[] = {
      0x78, 0xd8, 0xa2, 0xff, 0x9a,             /* sei; cld; ldx #$ff; txs */
      0xa9, 0x02, 0x85, 0x02, 0x85, 0x00,       /* lda #2; sta WSYNC; sta VSYNC */
      0x85, 0x02, 0x85, 0x02, 0x85, 0x02,       /* sta WSYNC (3 times) */
      0xa9, 0x00, 0x85, 0x00,                   /* lda #0; sta VSYNC */
      0xa2, 0xc8, 0x85, 0x02, 0xca, 0xd0, 0xfb, /* ldx #200; sta WSYNC; dex; bne */
      0xa2, 0x3a, 0x85, 0x02, 0xca, 0xd0, 0xfb, /* ldx #58; sta WSYNC; dex; bne */
      0xe6, 0x80, 0x4c, 0x05, 0xf0              /* inc $80; jmp */
   };
   cart_source_t source;
   console_config_t config;

   memset(image, 0xea, sizeof(image));
   memcpy(image, program, sizeof(program));
   image[4092] = 0x00;
   image[4093] = 0xf0;

   memset(&source, 0, sizeof(source));
   source.image    = image;
   source.size     = sizeof(image);
   source.path     = "game.bin";
   source.type     = "4K";
   source.settings = &settings;
   source.message  = on_message;
   strcpy(source.md5, "0123456789abcdef0123456789abcdef");
   *cart = cart_create(&source);

   memset(&config, 0, sizeof(config));
   config.host.message             = on_message;
   config.host.gauge               = on_gauge;
   config.host.open_video          = on_event;
   config.host.format_changed      = on_format;
   config.host.filter_changed      = on_event;
   config.host.set_phosphor        = on_phosphor;
   config.host.has_phosphor        = on_question;
   config.host.phosphor_detected   = on_detected;
   config.host.open_audio          = on_audio;
   config.host.map_controller      = on_map;
   config.host.controllers_changed = on_event;
   config.host.mode_changed        = on_event;
   config.host.is_recording        = on_question;
   config.settings                 = &settings;
   config.audio_settings           = &audio;
   config.properties               = &properties;
   config.cart                     = *cart;
   config.events                   = &events;
   config.rng                      = &rng;
   config.seed                     = 1;
   config.rom_name                 = "game.bin";
   return console_new(&config);
}

#define frame_of(console) ((console)->machine->riot.ram[0])

static void run_frames(state_manager_t *states, console_t *console, int frames)
{
   while (frames-- > 0)
   {
      machine_run(console->machine, NULL, 76 * 262);
      if (states)
         state_manager_update(states, console);
   }
}

static void check_time_machine(state_manager_t *states, console_t *console)
{
   unsigned i;
   uint8_t frame;
   uint8_t frames[5];
   rewind_buffer_t *rewind = &states->rewind;

   check(states->is_recording && !rewind->count, "recording from the start");
   check(rewind_at_first(rewind) && rewind_at_last(rewind), "nothing is both ends");
   check(!state_manager_back(states, console, 1), "nothing to go back to");
   check_said("Rewind not possible");
   check(said_wind, "it is about the time machine");

   run_frames(states, console, 1);
   for (i = 0; i < 5; i++)
   {
      frames[i] = frame_of(console);
      run_frames(states, console, 1);
   }
   check(rewind->count == 6 && rewind_position(rewind) == 6, "one state per frame");

   /* The last one is of right now */
   check(state_manager_back(states, console, 1) == 1, "back to the last one");
   check_said("No wind [6/6] (Time Machine)");
   check(state_manager_back(states, console, 1) == 1 && frame_of(console) == frames[4],
         "one frame back");
   check_said("Rewind 1 frame [5/6] (Time Machine)");
   check(state_manager_back(states, console, 100) == 4 && frame_of(console) == frames[0],
         "all the way back");
   check_said("Rewind 4 frames [1/6]");
   check(state_manager_forward(states, console, 2) == 2 && frame_of(console) == frames[2],
         "and forward again");
   check_said("Unwind 2 frames [3/6]");

   /* The future is another one now */
   check(state_manager_add(states, console, "by hand") && rewind->count == 4 &&
         rewind_at_last(rewind), "a new state replaces the future");
   check(!state_manager_forward(states, console, 1), "there is none");
   check_said("Unwind not possible");

   /* All of them in a file */
   frame = frame_of(console);
   check(state_manager_save_all(states, console), "save all");
   check_said("Saved 4 states");
   check(!said_wind && frame_of(console) == frame && rewind_position(rewind) == 4,
         "saving changes nothing");
   run_frames(states, console, 20);
   check(state_manager_load_all(states, console), "load all");
   check_said("Loaded 4 states");
   check(rewind->count == 4 && frame_of(console) == frame, "they are back");
   check(state_manager_back(states, console, 3) == 3 && frame_of(console) == frames[0],
         "with their contents");
}

/* More states than there is room for */
static void check_compression(state_manager_t *states, console_t *console)
{
   unsigned i;
   uint64_t reach;
   rewind_buffer_t *rewind = &states->rewind;

   settings_set(&settings, "plr.tm.size", "20");
   settings_set(&settings, "plr.tm.uncompressed", "10");
   settings_set(&settings, "plr.tm.interval", "1f");
   settings_set(&settings, "plr.tm.horizon", "10s");
   state_manager_mode_changed(states);
   check(!rewind->count && rewind->capacity == 20, "another size is another start");

   run_frames(states, console, 3000);
   check(rewind->count == 20, "never more than fit");
   reach = rewind_last_cycles(rewind) - rewind_first_cycles(rewind);
   check(reach > rewind_horizons[1].cycles / 2 && reach < rewind_horizons[1].cycles * 2,
         "they reach as far back as wanted");
   for (i = 1; i < rewind->count; i++)
      check(rewind->states[i]->cycles > rewind->states[i - 1]->cycles, "in their order");

   /* This can't be: ten seconds between the states, but only three in all */
   settings_set(&settings, "plr.tm.interval", "10s");
   settings_set(&settings, "plr.tm.horizon", "3s");
   state_manager_mode_changed(states);
   check(rewind->interval == rewind_intervals[6].cycles, "impossible settings");

   state_manager_toggle_recording(states, console);
   check_said("Time Machine disabled");
   check(!settings_get_bool(&settings, "plr.timemachine"), "in the settings, too");
   i = rewind->count;
   run_frames(states, console, 700);
   check(rewind->count == i && !state_manager_add(states, console, ""), "not recording");
}

static void write_file(const char *name, const char *data, size_t size)
{
   FILE *file = fopen(name, "wb");

   fwrite(data, 1, size, file);
   fclose(file);
}

static void check_files(state_manager_t *states, console_t *console)
{
   uint8_t frame;
   char data[400];
   FILE *file;

   check(!state_manager_load(states, console, 3), "there is no such file");
   check_said("Can't open/load from state file 3");
   check(!state_manager_save(states, NULL, 3), "nothing without a console");

   frame = frame_of(console);
   check(state_manager_save(states, console, -1), "save");
   check_said("State 0 saved");
   run_frames(NULL, console, 7);
   check(state_manager_load(states, console, 0) && frame_of(console) == frame, "load");
   check_said("State 0 loaded");

   state_manager_toggle_auto_slot(states);
   check_said("Automatic slot change enabled");
   check(state_manager_save(states, console, 9) && states->slot == 0, "around the last one");
   check_said("State 9 saved, switching to slot 0");
   state_manager_change_slot(states, -1);
   check_said("Changed to state slot 9");
   state_manager_change_slot(states, 0);
   check_said("State slot 9");

   /* Broken ones */
   write_file("states_test.st5", "\4\0\0\0nope", 8);
   check(!state_manager_load(states, console, 5), "another version");
   check_said("Incompatible state 5 file");
   file = fopen("states_test.st0", "rb");
   check(fread(data, 1, sizeof(data), file) == sizeof(data), "read it");
   fclose(file);
   write_file("states_test.st5", data, sizeof(data));
   check(!state_manager_load(states, console, 5), "cut off");
   check_said("Invalid data in state 5 file");

   write_file("states_test.sta", "\4\0\0\0nope", 8);
   check(!state_manager_load_all(states, console), "all of another version");
   check_said("Incompatible all states file");
   check(!states->rewind.count, "and none are left");
   check(!state_manager_save_all(states, console), "none to save");
   check_said("Nothing to save");

   /* The header, one state, and a size that is not there */
   data[0] = (char)strlen(MACHINE_STATE_HEADER);
   memset(data + 1, 0, 3);
   strcpy(data + 4, MACHINE_STATE_HEADER);
   memcpy(data + 4 + strlen(MACHINE_STATE_HEADER), "\1\0\377\377\377\377", 6);
   write_file("states_test.sta", data, 10 + strlen(MACHINE_STATE_HEADER));
   check(!state_manager_load_all(states, console), "a wrong size");
   check_said("Error loading all states");
   remove("states_test.sta");
   check(!state_manager_load_all(states, console), "there is no such file");
   check_said("Can't load from all states file");

   remove("states_test.st0");
   remove("states_test.st5");
   remove("states_test.st9");
}

static void check_worker(console_t *console)
{
   emulation_worker_t worker;
   uint64_t before;
   int i;

   check(emulation_worker_init(&worker), "a thread");
   for (i = 0; i < 300; i++)
   {
      uint64_t cycles;

      before = console->machine->system.cycles;
      emulation_worker_start(&worker, &console->timing, console->machine);
      cycles = emulation_worker_stop(&worker);
      if (worker.result.status != DISPATCH_OK || cycles < console->timing.min_cycles_per_timeslice
            || console->machine->system.cycles - before != cycles)
      {
         check(false, "a run");
         break;
      }
   }
   /* As after an exception */
   emulation_worker_start(&worker, &console->timing, console->machine);
   emulation_worker_free(&worker);
   check(!worker.thread, "the thread is gone");
   emulation_worker_free(&worker);
}

static void check_fps(void)
{
   int i;
   fps_meter_t meter;

   fps_meter_reset(&meter, 10);
   for (i = 0; i < 10; i++)
      fps_meter_add(&meter, 1, i * 1000);
   check(!meter.count, "these don't count");
   for (i = 0; i < 50; i++)
      fps_meter_add(&meter, 1, 100000 + i * (int64_t)20000);
   check(meter.fps > 49.99 && meter.fps < 50.01, "50 per second");
   for (i = 0; i < 100; i++)
      fps_meter_add(&meter, 2, 5000000 + i * (int64_t)10000);
   check(meter.fps > 199.9 && meter.fps < 200.1, "only the last ones count");
}

int main(void)
{
   state_manager_t states;
   cartridge_t *cart;
   console_t *console;

   settings_init(&settings);
   settings_set(&settings, "plr.tm.interval", "1f");
   settings_set(&settings, "plr.timemachine", "1");
   audio_settings_init(&audio, &settings);
   properties_init(&properties);
   properties_set(&properties, PROP_CART_NAME, "_test");
   console = make_console(&cart);
   run_frames(NULL, console, 20);

   check(state_manager_init(&states, &settings, "states", on_said, NULL), "init");
   check_time_machine(&states, console);
   check_compression(&states, console);
   check_files(&states, console);
   check_worker(console);
   check_fps();

   state_manager_free(&states);
   console_delete(console);
   cartridge_delete(cart);
   properties_free(&properties);
   settings_free(&settings);
   printf("%d failures\n", failures);
   return failures != 0;
}
