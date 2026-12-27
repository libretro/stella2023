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
  Checks the cheats: what they do to a console, and that it is undone.

  Build and run, from the top of the tree:

    cc -std=c89 -D_GNU_SOURCE -Isrc/emucore -Isrc/emucore/tia -Isrc/common \
       -Isrc/cheat -Ilibretro-common/include test/libretro/cheats_test.c \
       src/cheat/cheats.c src/emucore/cart*.c src/emucore/plus_rom.c \
       src/emucore/controller_type.c src/emucore/bankswitch.c \
       src/emucore/rom_detect.c src/emucore/md5_text.c \
       src/emucore/thumbulator.c src/emucore/properties.c \
       src/emucore/def_props.c src/emucore/machine.c src/emucore/system.c \
       src/emucore/switches.c src/emucore/m6502.c src/emucore/m6532.c \
       src/emucore/serializer.c src/emucore/controller.c \
       src/emucore/ctrl_*.c src/emucore/eeprom.c src/emucore/tia/tia.c \
       src/emucore/tia/tia_audio.c src/emucore/tia/tia_input.c \
       src/emucore/tia/delay_queue.c src/emucore/tia/draw_counter_decodes.c \
       src/emucore/tia/frame-manager/frame_manager.c src/emucore/settings.c \
       src/common/audio_settings.c \
       libretro-common/features/features_cpu.c libretro-common/utils/md5.c \
       libretro-common/time/rtime.c libretro-common/string/stdstring.c \
       libretro-common/string/rstrtod.c libretro-common/compat/compat_strl.c \
       libretro-common/encodings/encoding_utf.c -lm -o cheats_test && \
       ./cheats_test
*/
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cart_create.h"
#include "cheats.h"
#include "logger.h"
#include "machine.h"
#include "tia.h"

#define MD5   "0123456789abcdef0123456789abcdef"

static int failures;
static settings_t settings;
static properties_t properties;
static rng_t rng;
static events_t events;
static uint8_t image[8192];
static console_t console;

/* What the core would write into the log */
void logger_log(const char *message, enum logger_level level) { (void)message; (void)level; }

static void check(bool ok, const char *what)
{
   if (ok)
      return;
   printf("FAILED: %s\n", what);
   failures++;
}

static void on_message(void *data, const char *text)
{
   (void)data;
   (void)text;
}

/* One with two banks, which are filled with 0x11 and 0x22 */
static bool make_console(void)
{
   cart_source_t source;
   system_host_t host;
   controller_config_t joystick;
   int i;

   memset(image, 0x11, 4096);
   memset(image + 4096, 0x22, 4096);
   memset(&source, 0, sizeof(source));
   source.image    = image;
   source.size     = sizeof(image);
   source.path     = "game.bin";
   source.type     = "F8";
   source.settings = &settings;
   source.message  = on_message;
   strcpy(source.md5, MD5);

   memset(&host, 0, sizeof(host));
   host.settings            = &settings;
   console.config.settings  = &settings;
   console.config.properties = &properties;
   if (!(console.config.cart = cart_create(&source))
         || !(console.machine = machine_new(&rng, &console.config.cart->device, &host)))
      return false;

   memset(&joystick, 0, sizeof(joystick));
   joystick.events = &events;
   joystick.system = &console.machine->system;
   joystick.type   = CONTROLLER_JOYSTICK;
   for (i = 0; i < 2; i++)
   {
      joystick.jack = i ? CONTROLLER_JACK_RIGHT : CONTROLLER_JACK_LEFT;
      if (!(console.controllers[i] = controller_new(&joystick)))
         return false;
   }
   switches_init(&console.machine->switches, &events, SWITCH_COLOR, false);
   machine_plug(console.machine, console.controllers[0], console.controllers[1]);
   system_initialize(&console.machine->system);
   system_reset(&console.machine->system, false);
   return true;
}

static uint8_t peek(uint16_t bank, uint16_t address)
{
   cartridge_t *cart = console.config.cart;
   uint16_t before   = cart->ops->get_bank(cart, address);
   uint8_t value;

   cart->ops->bank(cart, bank, 0);
   value = cart->ops->peek(cart, address);
   cart->ops->bank(cart, before, 0);
   return value;
}

static uint8_t ram(uint16_t address)
{
   return system_peek(&console.machine->system, address, SYSTEM_ACCESS_NONE);
}

static void set_ram(uint16_t address, uint8_t value)
{
   system_poke(&console.machine->system, address, value, SYSTEM_ACCESS_NONE);
}

static void check_cheats(void)
{
   cartridge_t *cart = console.config.cart;
   cheats_t cheats;

   memset(&cheats, 0, sizeof(cheats));
   check(cheat_is_valid("8012") && cheat_is_valid("fffEE0") && cheat_is_valid("1123456")
         && cheat_is_valid("01123456") && !cheat_is_valid("") && !cheat_is_valid("12345")
         && !cheat_is_valid("80g2") && !cheat_is_valid("123456789"), "valid codes");

   cart->ops->bank(cart, 1, 0);
   cheats_open(&cheats, &console);
   check(cheats_add(&cheats, "one", "8033", true, -1)
         && cheats_add(&cheats, "two", "123440", false, -1)
         && cheats_add(&cheats, "", "1123551", true, -1)
         && cheats_add(&cheats, "", "8144", true, -1), "some are added");
   check(cheats.count == 4 && !strcmp(cheats.cheats[2].name, "1123551")
         && !strcmp(cheats.cheats[2].code, "01123551"), "one without a name has its code");
   set_ram(0x80, 0);
   set_ram(0x81, 0);
   cheats_update(&cheats);
   check(ram(0x80) == 0x33 && ram(0x81) == 0x44, "RAM");

   check(peek(1, 0xf123) == 0x55 && peek(1, 0xf124) == 0x55 && peek(1, 0xf125) == 0x22
         && peek(0, 0xf123) == 0x11 && cart->ops->get_bank(cart, 0xf000) == 1, "ROM of a bank");
   cart->ops->bank(cart, 0, 0);
   cheats_enable(&cheats, 2, false);
   check(peek(1, 0xf123) == 0x22 && peek(1, 0xf124) == 0x22 && peek(0, 0xf123) == 0x11
         && cart->ops->get_bank(cart, 0xf000) == 0, "which gets back what it had");
   cheats_enable(&cheats, 1, true);
   check(peek(0, 0xf123) == 0x44 && peek(0, 0xf124) == 0x11, "ROM");

   /* What an older one has done is undone. */
   check(cheats_add(&cheats, "two", "124660", true, -1) && cheats.count == 4
         && !strcmp(cheats.cheats[3].name, "two") && peek(0, 0xf123) == 0x11
         && peek(0, 0xf124) == 0x66, "the same name");
   check(cheats_add(&cheats, "three", "8055", true, 0) && cheats.count == 4
         && !strcmp(cheats.cheats[0].name, "three"), "another one in this place");
   cheats_update(&cheats);
   check(ram(0x80) == 0x55, "with its value");
   check(!cheats_add(&cheats, "bad", "1", true, -1) && cheats.count == 4, "a wrong code");
   cheats_remove(&cheats, 3);
   check(cheats.count == 3 && peek(0, 0xf124) == 0x11, "one is removed");
   cheats_use_once(&cheats, "8277");
   set_ram(0x80, 0);
   check(ram(0x82) == 0x77 && cheats.count == 3, "one that is used once");

   cheats_close(&cheats);
   cheats_update(&cheats);
   check(!cheats.count && !ram(0x80), "they are gone");
   cheats_free(&cheats);
}

int main(void)
{
   check(settings_init(&settings), "settings");
   properties_init(&properties);
   settings_set(&settings, "plr.ramrandom", "0");
   settings_set(&settings, "plr.bankrandom", "0");
   check(make_console(), "a console");
   if (!failures)
   {
      check_cheats();
      controller_delete(console.controllers[0]);
      controller_delete(console.controllers[1]);
      machine_delete(console.machine);
      cartridge_delete(console.config.cart);
   }
   properties_free(&properties);
   settings_free(&settings);
   printf("%d failures\n", failures);
   return failures != 0;
}
