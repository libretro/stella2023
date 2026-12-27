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
  Runs small programs on a whole machine: how its chips, the controllers and
  the switches are connected, and that a state brings all of it back.

  Build and run, from the top of the tree:

    cc -std=c89 -D_GNU_SOURCE -Isrc/emucore -Isrc/emucore/tia -Isrc/common \
       -Ilibretro-common/include test/libretro/machine_test.c \
       src/emucore/machine.c src/emucore/system.c src/emucore/switches.c \
       src/emucore/m6502.c src/emucore/m6532.c src/emucore/serializer.c \
       src/emucore/controller.c src/emucore/ctrl_*.c src/emucore/eeprom.c \
       src/emucore/tia/tia.c src/emucore/tia/tia_audio.c \
       src/emucore/tia/tia_input.c src/emucore/tia/delay_queue.c \
       src/emucore/tia/draw_counter_decodes.c \
       src/emucore/tia/frame-manager/frame_manager.c \
       src/emucore/settings.c \
       libretro-common/string/stdstring.c libretro-common/string/rstrtod.c \
       libretro-common/compat/compat_strl.c \
       libretro-common/encodings/encoding_utf.c -lm -o machine_test \
       && ./machine_test
*/
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "logger.h"
#include "machine.h"

static int failures;
static rng_t rng;
static events_t events;
static uint8_t rom[4096];
static system_device_t cart;
static settings_t settings;

/* What the core would write into the log */
void logger_log(const char *message, enum logger_level level) { (void)message; (void)level; }

static void check(bool ok, const char *what)
{
   if (ok)
      return;
   printf("FAILED: %s\n", what);
   failures++;
}

static uint8_t cart_peek(void *data, uint16_t address)
{
   (void)data;
   return rom[address & 0xfff];
}

static void cart_install(void *data, system_t *system)
{
   unsigned address;
   system_page_access_t page;

   (void)data;
   memset(&page, 0, sizeof(page));
   page.device = &cart;
   for (address = 0x1000; address < 0x2000; address += SYSTEM_PAGE_SIZE)
      system_set_page_access(system, address, &page);
}

static bool cart_state(void *data, serializer_t *stream)
{
   (void)data;
   (void)stream;
   return true;
}

/* The program starts at $F000 */
static machine_t *start(const uint8_t *program, size_t size,
                        controller_t *controllers[2], enum controller_type type)
{
   unsigned i;
   system_host_t host;
   machine_t *machine;

   memset(rom, 0xea, sizeof(rom));
   memcpy(rom, program, size);
   rom[0xffc] = 0x00;
   rom[0xffd] = 0xf0;

   memset(&host, 0, sizeof(host));
   host.settings = &settings;
   cart.peek     = cart_peek;
   cart.install  = cart_install;
   cart.save     = cart_state;
   cart.load     = cart_state;

   for (i = 0; i < EVENT_LAST_TYPE; i++)
      events_set(&events, i, 0);
   rng_seed(&rng, 1);

   machine = machine_new(&rng, &cart, &host);
   if (!machine)
      exit(1);
   switches_init(&machine->switches, &events, SWITCH_COLOR | SWITCH_LEFT_A, false);

   for (i = 0; i < 2; i++)
   {
      controller_config_t config;

      memset(&config, 0, sizeof(config));
      config.events  = &events;
      config.system  = &machine->system;
      config.type    = type;
      config.jack    = i == 0 ? CONTROLLER_JACK_LEFT : CONTROLLER_JACK_RIGHT;
      controllers[i] = controller_new(&config);
      if (!controllers[i])
         exit(1);
   }
   machine_plug(machine, controllers[0], controllers[1]);
   system_initialize(&machine->system);
   system_reset(&machine->system, false);
   return machine;
}

static void stop(machine_t *machine, controller_t *controllers[2])
{
   controller_delete(controllers[0]);
   controller_delete(controllers[1]);
   machine_delete(machine);
}

/* SWCHA, SWCHB, INPT4, INPT5 and TIMINT to $80 and up, over and over */
static const uint8_t read_ports[] = {
   0xad, 0x80, 0x02, 0x85, 0x80,
   0xad, 0x82, 0x02, 0x85, 0x81,
   0xa5, 0x0c, 0x85, 0x82,
   0xa5, 0x0d, 0x85, 0x83,
   0xad, 0x85, 0x02, 0x85, 0x84,
   0x4c, 0x00, 0xf0
};

static const uint8_t *run(machine_t *machine)
{
   m6532_update(&machine->riot);
   machine_run(machine, 200);
   return machine->riot.ram;
}

static void test_ports(void)
{
   static const uint8_t invalid[] = { 0xea, 0x02 };
   const uint8_t *ram;
   uint64_t start_cycles;
   controller_t *controllers[2];
   machine_t *machine;

   machine = start(read_ports, sizeof(read_ports), controllers, CONTROLLER_JOYSTICK);

   ram = run(machine);
   check(ram[0] == 0xff, "no joystick is moved");
   check(ram[1] == (0xff & ~SWITCH_RIGHT_A), "the switches are as they were set");
   check((ram[2] & 0x80) && (ram[3] & 0x80), "no trigger is pressed");
   check(!(ram[4] & M6532_PA7_BIT), "no edge on PA7");

   events_set(&events, EVENT_LeftJoystickRight, 1);
   events_set(&events, EVENT_RightJoystickUp, 1);
   events_set(&events, EVENT_RightJoystickFire, 1);
   events_set(&events, EVENT_ConsoleSelect, 1);
   events_set(&events, EVENT_ConsoleBlackWhite, 1);
   machine->riot.interrupt_flag = 0;
   m6532_update(&machine->riot);
   check(machine->riot.interrupt_flag == M6532_PA7_BIT, "a falling edge on PA7");
   ram = run(machine);
   check(ram[0] == 0x7e, "left goes to the upper bits, and right to the lower ones");
   check(!(ram[1] & (SWITCH_SELECT | SWITCH_COLOR)) && (ram[1] & SWITCH_RESET),
         "Select and black and white");
   check((ram[2] & 0x80) && !(ram[3] & 0x80), "the trigger of the right one");

   events_set(&events, EVENT_LeftJoystickRight, 0);
   machine->riot.interrupt_flag = 0;
   m6532_update(&machine->riot);
   check(!machine->riot.interrupt_flag, "the rising edge doesn't count");
   events_set(&events, EVENT_LeftJoystickRight, 1);
   m6532_update(&machine->riot);
   machine->riot.interrupt_flag       = 0;
   machine->riot.edge_detect_positive = true;
   events_set(&events, EVENT_LeftJoystickRight, 0);
   m6532_update(&machine->riot);
   check(machine->riot.interrupt_flag == M6532_PA7_BIT, "unless it is asked for");

   start_cycles = machine->system.cycles;
   check(machine_run(machine, 100) && machine->system.cycles >= start_cycles + 100,
         "a run takes the cycles it is given");
   stop(machine, controllers);
   machine = start(invalid, sizeof(invalid), controllers, CONTROLLER_JOYSTICK);
   check(!machine_run(machine, 100) && machine->cpu.pc == 0xf002, "an invalid instruction ends it");
   stop(machine, controllers);
}

/* Rows of the keyboards, which make the TIA read their columns */
static void test_analog(void)
{
   static const uint8_t program[] = {
      0xa9, 0xff, 0x8d, 0x81, 0x02,       /* SWACNT */
      0xa9, 0xee, 0x8d, 0x80, 0x02,       /* SWCHA: the first row of both */
      0xa2, 0x00, 0xca, 0xd0, 0xfd,       /* that takes some time */
      0xa5, 0x08, 0x85, 0x80,             /* INPT0 to INPT3 */
      0xa5, 0x09, 0x85, 0x81,
      0xa5, 0x0a, 0x85, 0x82,
      0xa5, 0x0b, 0x85, 0x83,
      0x4c, 0x00, 0xf0
   };
   const uint8_t *ram;
   controller_t *controllers[2];
   machine_t *machine = start(program, sizeof(program), controllers, CONTROLLER_KEYBOARD);

   events_set(&events, EVENT_LeftKeyboard1, 1);
   events_set(&events, EVENT_RightKeyboard1 + 1, 1);
   m6532_update(&machine->riot);
   machine_run(machine, 5000);
   ram = machine->riot.ram;
   check(!(ram[0] & 0x80), "1 on the left one");
   check((ram[1] & 0x80) != 0, "but not 2");
   check((ram[2] & 0x80) != 0, "not 1 on the right one");
   check(!(ram[3] & 0x80), "but 2");
   stop(machine, controllers);
}

static void test_state(void)
{
   static uint8_t state[2][400000];
   serializer_t stream;
   size_t size;
   controller_t *controllers[2];
   machine_t *machine = start(read_ports, sizeof(read_ports), controllers, CONTROLLER_DRIVING);

   events_set(&events, EVENT_LeftDrivingCW, 1);
   events_set(&events, EVENT_ConsoleRightDiffA, 1);
   run(machine);
   /* Lines that repeat the one before are only drawn then, as when a state is
      loaded */
   tia_flush_line_cache(&machine->tia);
   serializer_init_write(&stream, state[0], sizeof(state[0]));
   check(machine_save(machine, &stream), "a state is saved");
   size = serializer_size(&stream);

   events_set(&events, EVENT_ConsoleRightDiffA, 0);
   events_set(&events, EVENT_ConsoleRightDiffB, 1);
   run(machine);
   machine_run(machine, MACHINE_FRAME_CYCLES);
   check(!switches_is_set(&machine->switches, SWITCH_RIGHT_A), "something changes");

   serializer_init_read(&stream, state[0], size);
   check(machine_load(machine, &stream), "and loaded");
   check(switches_is_set(&machine->switches, SWITCH_RIGHT_A), "with the switches");
   serializer_init_write(&stream, state[1], sizeof(state[1]));
   machine_save(machine, &stream);
   check(serializer_size(&stream) == size && !memcmp(state[0], state[1], size),
         "and is the same then");

   serializer_init_read(&stream, state[0], size / 2);
   check(!machine_load(machine, &stream), "half of one is refused");
   stop(machine, controllers);
}

static void test_reset(void)
{
   int delay;
   controller_t *controllers[2];
   machine_t *machine;

   settings_set(&settings, "plr.console", "7800");
   machine = start(read_ports, sizeof(read_ports), controllers, CONTROLLER_JOYSTICK);
   check(machine->riot.ram[0] == 0xa9, "a 7800 leaves a program in the RAM");
   machine->switches.is_7800 = true;
   events_set(&events, EVENT_Console7800Pause, 1);
   switches_update(&machine->switches);
   check(!switches_is_set(&machine->switches, SWITCH_COLOR), "and has a Pause button");
   settings_set(&settings, "plr.console", "2600");
   system_reset(&machine->system, false);
   check(!machine->riot.ram[0], "a 2600 doesn't");
   check(!machine->cpu.a && machine->cpu.sp == 0xfd, "the registers have fixed values");

   settings_set(&settings, "plr.cpurandom", "sa");
   settings_set(&settings, "plr.ramrandom", "1");
   system_reset(&machine->system, false);
   check(machine->cpu.a && machine->cpu.sp != 0xfd && !machine->cpu.x,
         "or random ones if they are asked for");
   check(machine->riot.ram[0] || machine->riot.ram[1], "and so has the RAM");
   settings_set(&settings, "plr.cpurandom", "");
   settings_set(&settings, "plr.ramrandom", "0");

   settings_set(&settings, "dev.settings", "1");
   settings_set(&settings, "dev.tia.type", "pesco");
   settings_set(&settings, "dev.cpurandom", "");
   delay = machine->tia.pf_bits_delay;
   system_reset(&machine->system, false);
   check(machine->tia.pf_bits_delay == delay + 1 && !machine->tia.pf_color_delay, "a kind of TIA");
   settings_set(&settings, "dev.tia.type", "Custom");
   settings_set(&settings, "dev.tia.delaypfbits", "0");
   system_reset(&machine->system, false);
   check(machine->tia.pf_bits_delay == delay && machine->tia.pf_color_delay, "and one of one's own");
   settings_set(&settings, "dev.settings", "0");
   stop(machine, controllers);
}

int main(void)
{
   if (!settings_init(&settings))
      return 1;
   settings_set(&settings, "plr.cpurandom", "");
   settings_set(&settings, "plr.ramrandom", "0");

   test_ports();
   test_analog();
   test_state();
   test_reset();
   settings_free(&settings);

   if (!failures)
      printf("all passed\n");
   return failures != 0;
}
