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
       -Ilibretro-common/include test/libretro/cheats_test.c \
       src/common/cheats.c src/emucore/cart*.c src/emucore/plus_rom.c \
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
static uint8_t image[512 * 1024];
static uint8_t before[512 * 1024];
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

/* The program starts at $F000 */
static bool make_console(const char *type, size_t size)
{
   cart_source_t source;
   system_host_t host;
   controller_config_t joystick;
   int i;

   memset(&console, 0, sizeof(console));
   memset(&source, 0, sizeof(source));
   source.image    = image;
   source.size     = size;
   source.path     = "game.bin";
   source.type     = type;
   source.settings = &settings;
   source.message  = on_message;
   strcpy(source.md5, MD5);

   memset(&host, 0, sizeof(host));
   host.settings             = &settings;
   console.config.settings   = &settings;
   console.config.properties = &properties;
   if (!(console.config.cart = cart_create(&source)))
      return false;
   if (!(console.machine = machine_new(&rng, &console.config.cart->device, &host)))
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

static void free_console(void)
{
   controller_delete(console.controllers[0]);
   controller_delete(console.controllers[1]);
   machine_delete(console.machine);
   cartridge_delete(console.config.cart);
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
   return system_peek(&console.machine->system, address);
}

static void set_ram(uint16_t address, uint8_t value)
{
   system_poke(&console.machine->system, address, value);
}

static void check_codes(void)
{
   static const char *const good[] = { "8012", "80:12", "fffEE0", "1123456", "01123456", "", "+ ,;" };
   static const char *const bad[]  = { "1", "12345", "80g2", "123456789", "8012+x" };
   cheats_t cheats;
   size_t i;

   memset(&cheats, 0, sizeof(cheats));
   for (i = 0; i < sizeof(good) / sizeof(good[0]); i++)
      check(cheats_set(&cheats, 0, good[i]) && cheats.count == (i < 5), good[i]);
   for (i = 0; i < sizeof(bad) / sizeof(bad[0]); i++)
      check(!cheats_set(&cheats, 0, bad[i]), bad[i]);
   check(cheats.count == 1, "the good ones of several still count");
   cheats_free(&cheats);
}

/* F8, with a bank of 0x11 and one of 0x22 */
static void check_cheats(void)
{
   cartridge_t *cart;
   cheats_t cheats;

   memset(image, 0x11, 4096);
   memset(image + 4096, 0x22, 4096);
   if (!make_console("F8", 8192))
   {
      check(false, "a console");
      return;
   }
   cart = console.config.cart;
   memset(&cheats, 0, sizeof(cheats));

   /* As the frontend does it when the content isn't there yet */
   cart->ops->bank(cart, 1, 0);
   check(cheats_set(&cheats, 3, "8033") && cheats_set(&cheats, 5, "1123551+8144"), "some are set");
   cheats_set_console(&cheats, &console);
   set_ram(0x80, 0);
   set_ram(0x81, 0);
   cheats_update(&cheats);
   check(ram(0x80) == 0x33 && ram(0x81) == 0x44, "RAM");
   check(peek(1, 0xf123) == 0x55 && peek(1, 0xf124) == 0x55 && peek(1, 0xf125) == 0x22
         && peek(0, 0xf123) == 0x11 && cart->ops->get_bank(cart, 0xf000) == 1, "ROM of a bank");

   cart->ops->bank(cart, 0, 0);
   cheats_set(&cheats, 5, NULL);
   check(peek(1, 0xf123) == 0x22 && peek(1, 0xf124) == 0x22 && peek(0, 0xf123) == 0x11
         && cart->ops->get_bank(cart, 0xf000) == 0, "which gets back what it had");
   set_ram(0x80, 0);
   set_ram(0x81, 0);
   cheats_update(&cheats);
   check(ram(0x80) == 0x33 && !ram(0x81), "the other one is still there");

   /* Without a bank it is the first one of the program, whatever is there now */
   cart->ops->bank(cart, 1 - cart->start_bank, 0);
   cheats_set(&cheats, 0, "123440");
   check(peek(cart->start_bank, 0xf123) == 0x44
         && peek(1 - cart->start_bank, 0xf123) != 0x44, "ROM without a bank");
   cart->ops->bank(cart, cart->start_bank, 0);
   cheats_set(&cheats, 0, NULL);
   check(peek(0, 0xf123) == 0x11 && peek(1, 0xf123) == 0x22, "and back");

   /* Two for the same address, of which the older one goes first */
   cheats_set(&cheats, 0, "0123660");
   cheats_set(&cheats, 1, "0123770");
   check(peek(0, 0xf123) == 0x77, "the last one wins");
   cheats_set(&cheats, 0, NULL);
   check(peek(0, 0xf123) == 0x77, "and stays");
   cheats_set(&cheats, 1, NULL);
   check(peek(0, 0xf123) == 0x11, "then nothing is left");

   check(!cheats_set(&cheats, 1, "2123770"), "there is no such bank");
   check(cheats_set(&cheats, 1, "0fff771") && peek(0, 0xffff) == 0x77 && peek(0, 0xf000) == 0x77,
         "from the end of a bank to its start");
   cheats_clear(&cheats);
   set_ram(0x80, 0);
   cheats_update(&cheats);
   check(!cheats.count && !ram(0x80) && peek(0, 0xffff) == 0x11, "they are gone");

   cheats_set(&cheats, 0, "0123660");
   free_console();
   cheats_set_console(&cheats, NULL);
   check(make_console("F8", 8192), "another console");
   cheats_set_console(&cheats, &console);
   check(peek(0, 0xf123) == 0x66, "has the same cheats");
   free_console();
   cheats_free(&cheats);
}

/* A code changes the one byte it names, and nothing else, in all schemes */
static void check_schemes(void)
{
   static const struct { const char *type; size_t size; unsigned bank_size; } schemes[] = {
      { "4K",   4096,  4096 }, { "2K",   2048,  2048 }, { "F6",   16384, 4096 },
      { "F4SC", 32768, 4096 }, { "E0",   8192,  1024 }, { "E7",   16384, 2048 },
      { "3F",   8192,  2048 }, { "3E",   8192,  2048 }, { "3E+",  16384, 1024 },
      { "TVBOY", 524288, 4096 }, { "UA",  8192,  4096 }, { "FE",   8192,  4096 },
      { "MDM",  65536, 4096 }, { "CM",   16384, 4096 }, { "CTY",  32768, 4096 },
      { "0840", 8192,  4096 }, { "SB",   131072, 4096 }, { "X07",  65536, 4096 },
      { "FA",   12288, 4096 }, { "CV",   2048,  4096 }, { "DPC",  10240, 4096 }
   };
   size_t i;

   for (i = 0; i < sizeof(image); i++)
      image[i] = (uint8_t)(i * 7 + (i >> 8) * 13);

   for (i = 0; i < sizeof(schemes) / sizeof(schemes[0]); i++)
   {
      unsigned bank;
      cheats_t cheats;
      cartridge_t *cart;
      unsigned wrong = 0;

      if (!make_console(schemes[i].type, schemes[i].size))
      {
         check(false, schemes[i].type);
         continue;
      }
      cart = console.config.cart;
      memset(&cheats, 0, sizeof(cheats));
      cheats_set_console(&cheats, &console);

      for (bank = 0; bank < cart->ops->bank_count(cart); bank++)
      {
         int k;
         char code[16];
         size_t size;
         size_t at;
         uint16_t banks[4];
         const uint8_t *rom = cart->ops->image(cart, &size);
         const size_t place = (size_t)bank * schemes[i].bank_size
            + 0xb45 % schemes[i].bank_size;

         memcpy(before, rom, size);
         for (k = 0; k < 4; k++)
            banks[k] = cart->ops->get_bank(cart, (uint16_t)(0xf000 + k * 1024));
         sprintf(code, "%02xb45%02x0", bank, before[place] ^ 0xff);
         wrong += !cheats_set(&cheats, 0, code);
         for (at = 0; at < size; at++)
            wrong += rom[at] != (at == place ? before[at] ^ 0xff : before[at]);
         for (k = 0; k < 4; k++)
            wrong += banks[k] != cart->ops->get_bank(cart, (uint16_t)(0xf000 + k * 1024));
         cheats_set(&cheats, 0, NULL);
         wrong += memcmp(rom, before, size) != 0;
         for (k = 0; k < 4; k++)
            wrong += banks[k] != cart->ops->get_bank(cart, (uint16_t)(0xf000 + k * 1024));
      }
      if (wrong)
         printf("  %u wrong\n", wrong);
      check(!wrong, schemes[i].type);
      cheats_free(&cheats);
      free_console();
   }
}

int main(void)
{
   check(settings_init(&settings), "settings");
   properties_init(&properties);
   settings_set(&settings, "plr.ramrandom", "0");
   settings_set(&settings, "plr.bankrandom", "0");
   check_codes();
   check_cheats();
   check_schemes();
   properties_free(&properties);
   settings_free(&settings);
   printf("%d failures\n", failures);
   return failures != 0;
}
