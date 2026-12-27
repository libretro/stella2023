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
  Checks a whole console: which format, controllers and cartridge it finds,
  what the player can change, and how the sound gets out of it.

  Build and run, from the top of the tree:

    cc -std=c89 -D_GNU_SOURCE -Isrc/emucore -Isrc/emucore/tia -Isrc/common \
       -Ilibretro-common/include test/libretro/console_test.c \
       src/emucore/console.c src/emucore/cart*.c \
       src/emucore/plus_rom.c \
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
       libretro-common/utils/md5.c libretro-common/string/stdstring.c \
       libretro-common/string/rstrtod.c libretro-common/compat/compat_strl.c \
       libretro-common/encodings/encoding_utf.c -lm -o console_test && \
       ./console_test
*/
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cart_create.h"
#include "console.h"
#include "logger.h"
#include "tia.h"

static int failures;
static rng_t rng;
static events_t events;
static settings_t settings;
static properties_t properties;
static uint8_t image[8192];

static int controllers_mapped;
static bool phosphor;
static int phosphor_blend;

/* What the core would write into the log */
void logger_log(const char *message, enum logger_level level) { (void)message; (void)level; }

static void check(bool ok, const char *what)
{
   if (ok)
      return;
   printf("FAILED: %s\n", what);
   failures++;
}

static void on_message(void *data, const char *text) { }
static void on_phosphor(void *data, bool enable, int blend)
{
   phosphor       = enable;
   phosphor_blend = blend;
}
static void on_detected(void *data, bool enable) { }
static void on_map(void *data, enum controller_type type, enum controller_jack jack,
                   enum controller_type first, enum controller_type second)
{
   controllers_mapped++;
}

/* A picture with this many lines, but for four. Both numbers are up to 255. */
static void write_program(uint8_t *rom, size_t size, uint8_t lines1, uint8_t lines2)
{
   static const uint8_t program[] = {
      0x78, 0xd8, 0xa2, 0xff, 0x9a,             /* sei; cld; ldx #$ff; txs */
      0xa9, 0x02, 0x85, 0x02, 0x85, 0x00,       /* lda #2; sta WSYNC; sta VSYNC */
      0x85, 0x02, 0x85, 0x02, 0x85, 0x02,       /* sta WSYNC (3 times) */
      0xa9, 0x00, 0x85, 0x00,                   /* lda #0; sta VSYNC */
      0xa2, 0x00, 0x85, 0x02, 0xca, 0xd0, 0xfb, /* ldx #lines1; sta WSYNC; dex; bne */
      0xa2, 0x00, 0x85, 0x02, 0xca, 0xd0, 0xfb, /* ldx #lines2; sta WSYNC; dex; bne */
      0x4c, 0x05, 0xf0                          /* jmp */
   };

   memset(rom, 0xea, size);
   memcpy(rom, program, sizeof(program));
   rom[22]       = lines1;
   rom[29]       = lines2;
   rom[size - 4] = 0x00;
   rom[size - 3] = 0xf0;
}

static cartridge_t *make_cart(size_t size, const char *type)
{
   cart_source_t source;

   memset(&source, 0, sizeof(source));
   source.image    = image;
   source.size     = size;
   source.path     = "game.bin";
   source.type     = type;
   source.settings = &settings;
   source.message  = on_message;
   strcpy(source.md5, "0123456789abcdef0123456789abcdef");
   return cart_create(&source);
}

static console_t *make_console(cartridge_t *cart, const char *rom_name)
{
   console_config_t config;

   memset(&config, 0, sizeof(config));
   config.host.set_phosphor        = on_phosphor;
   config.host.phosphor_detected   = on_detected;
   config.host.map_controller      = on_map;

   config.settings       = &settings;
   config.properties     = &properties;
   config.cart           = cart;
   config.events         = &events;
   config.rng            = &rng;
   config.seed           = 1;
   config.rom_name       = rom_name;
   return console_new(&config);
}

/* The format for the lines of the picture and the name of the file */
static void check_format(uint8_t lines1, uint8_t lines2, const char *name, const char *format)
{
   cartridge_t *cart;
   console_t *console;

   write_program(image, 4096, lines1, lines2);
   cart    = make_cart(4096, "AUTO");
   console = make_console(cart, name);
   check(!strcmp(console_format_text(console), format), name);
   check(settings_get_bool(&settings, "fastscbios"), "the setting is as it was before");
   console_delete(console);
   cartridge_delete(cart);
}

static void run_frames(console_t *console, int frames)
{
   while (frames-- > 0)
      machine_run(console->machine, MACHINE_FRAME_CYCLES);
   tia_render_to_frame_buffer(&console->machine->tia);
}

static void test_formats(void)
{
   check_format(129, 129, "game.bin", "NTSC*");
   check_format(154, 154, "game.bin", "PAL*");

   check_format(129, 129, "Game (PAL).bin", "PAL");
   check_format(129, 129, "Game (pal60).bin", "PAL60");
   check_format(129, 129, "Game_PAL 60.bin", "PAL60");
   check_format(129, 129, "Game [NTSC-50].bin", "NTSC50");
   check_format(129, 129, "Game (SECAM).bin", "SECAM");
   check_format(129, 129, "Game (SECAM60).bin", "SECAM60");
   check_format(129, 129, "Game (PAL-M).bin", "NTSC");
   check_format(129, 129, "Game (PAL-N).bin", "NTSC50");
   check_format(154, 154, "Game (NTSC).bin", "NTSC");
   /* These are other words */
   check_format(129, 129, "Palace.bin", "NTSC*");
   check_format(129, 129, "My Palace.bin", "NTSC*");
   check_format(129, 129, "Opal.bin", "NTSC*");
}

static void test_console(void)
{
   cartridge_t *cart;
   console_t *console;

   write_program(image, 4096, 129, 129);
   cart               = make_cart(4096, "AUTO");
   controllers_mapped = 0;
   console            = make_console(cart, "game.bin");
   check(console && controllers_mapped == 2, "the controllers are told about");
   check(!strcmp(cart->about, "4K* (4K) "), "about the cartridge");
   check(console_refresh_rate(console) == 60, "60 Hz");
   check(console->controllers[0]->type == CONTROLLER_JOYSTICK, "a joystick");

   properties_set(&properties, PROP_CONTROLLER_LEFT, "DRIVING");
   properties_set(&properties, PROP_CONSOLE_SWAP_PORTS, "YES");
   console_set_controllers(console);
   check(console->controllers[0]->type == CONTROLLER_JOYSTICK
         && console->controllers[1]->type == CONTROLLER_DRIVING, "others, on the other side");
   run_frames(console, 5);
   console_delete(console);
   cartridge_delete(cart);
}

static void test_options(void)
{
   settings_set(&settings, "bs", "F8");
   settings_set(&settings, "lc", "DRIVING");
   settings_set(&settings, "format", "PAL");
   console_apply_options(&properties, &settings, true);
   check(!strcmp(properties_get(&properties, PROP_CART_TYPE), "F8"), "the cartridge first");
   check(strcmp(properties_get(&properties, PROP_CONTROLLER_LEFT), "DRIVING") != 0, "and only that");
   console_apply_options(&properties, &settings, false);
   check(!strcmp(properties_get(&properties, PROP_CONTROLLER_LEFT), "DRIVING"), "then the others");
   check(!strcmp(properties_get(&properties, PROP_DISPLAY_FORMAT), "PAL"), "as the format");
}

static void test_phosphor(void)
{
   static const struct
   {
      const char *mode, *rom, *blend;
      bool enabled;
      int expected;
   } cases[] = {
      { "byrom",  "NO",  "-1", false, 70 },
      { "byrom",  "YES", "-1", true,  70 },
      { "byrom",  "YES", "55", true,  55 },     /* that of the ROM */
      { "always", "YES", "55", true,  70 },
      { "always", "NO",  "-1", true,  70 },
      { "never",  "YES", "55", false, 70 },
      { "auto",   "YES", "55", false, 70 }      /* until it flickers */
   };
   unsigned i;
   cartridge_t *cart;
   console_t *console;

   write_program(image, 4096, 200, 58);
   cart    = make_cart(4096, "AUTO");
   console = make_console(cart, "game.bin");
   for (i = 0; i < sizeof(cases) / sizeof(cases[0]); i++)
   {
      settings_set(&settings, "tv.phosphor", cases[i].mode);
      settings_set_int(&settings, "tv.phosblend", 70);
      properties_set(&properties, PROP_DISPLAY_PHOSPHOR, cases[i].rom);
      properties_set(&properties, PROP_DISPLAY_PP_BLEND, cases[i].blend);
      console_set_phosphor(console);
      check(phosphor == cases[i].enabled, "whether there is phosphor");
      check(phosphor_blend == cases[i].expected, "and how much");
   }
   settings_set(&settings, "tv.phosphor", "byrom");
   properties_set(&properties, PROP_DISPLAY_PHOSPHOR, "NO");
   properties_set(&properties, PROP_DISPLAY_PP_BLEND, "-1");
   console_delete(console);
   cartridge_delete(cart);
}

static void test_sound(void)
{
   cartridge_t *cart;
   console_t *console;
   uint32_t frames;
   uint32_t i;
   bool are_equal = true;
   int16_t *samples;

   write_program(image, 4096, 129, 129);
   cart    = make_cart(4096, "AUTO");
   console = make_console(cart, "game.bin");
   console_set_sound(console);
   run_frames(console, 5);
   tia_take_audio_frame(&console->machine->tia, &frames);
   run_frames(console, 1);
   samples = tia_take_audio_frame(&console->machine->tia, &frames);
   check(frames >= 520 && frames <= 530, "two samples for each line");
   for (i = 0; i < frames; i++)
      are_equal = are_equal && samples[2 * i] == samples[2 * i + 1];
   check(are_equal, "the same on both sides");

   run_frames(console, 20);
   tia_take_audio_frame(&console->machine->tia, &frames);
   check(frames == TIA_AUDIO_FRAME_SAMPLES, "no more than there is room for");
   console_delete(console);
   cartridge_delete(cart);
}

static void reset_properties(void)
{
   properties_free(&properties);
   properties_init(&properties);
}

static void test_carts(void)
{
   properties_set_t known;
   cart_source_t source;
   cartridge_t *cart;

   /* Four games of 2K, one after the other */
   write_program(image,        2048, 129, 129);
   write_program(image + 2048, 2048, 129, 130);
   write_program(image + 4096, 2048, 130, 129);
   write_program(image + 6144, 2048, 130, 130);
   settings_set_int(&settings, "romloadcount", 0);
   memset(&source, 0, sizeof(source));
   source.image    = image;
   source.size     = sizeof(image);
   source.path     = "four games.bin";
   source.type     = "4IN1";
   source.settings = &settings;
   source.message  = on_message;
   strcpy(source.md5, "0123456789abcdef0123456789abcdef");

   cart = cart_create(&source);
   check(cart && !strcmp(cart->game, " [G2]"), "the next game");
   check(cart && strstr(cart->about, "4IN1") && strstr(cart->about, "(2K)"), "about it");
   check(strncmp(source.md5, "0123", 4) != 0, "with an MD5 of its own");
   cartridge_delete(cart);
   cart = cart_create(&source);
   check(cart && !strcmp(cart->game, " [G3]"), "and the one after it");
   cartridge_delete(cart);

   /* The same with its properties: as nobody knows it, by the given name */
   reset_properties();
   properties_set_init(&known);
   settings_set(&settings, "bs", "4IN1");
   cart = console_open_cart(&source, "Four", &known, &properties);
   check(cart && !strcmp(properties_get(&properties, PROP_CART_NAME), "Four [G4]"),
         "the name of a game");
   check(!strcmp(properties_get(&properties, PROP_CART_MD5), source.md5), "and its MD5");
   check(known.count == 1, "it is known now");
   cartridge_delete(cart);
   properties_set_free(&known);

   source.size = 0;
   source.type = "AUTO";
   cart = cart_create(&source);
   check(!cart || cart->ops, "an empty file");
   cartridge_delete(cart);
}

int main(void)
{
   settings_init(&settings);
   properties_init(&properties);

   test_formats();
   test_console();
   reset_properties();
   test_sound();
   test_phosphor();
   reset_properties();
   test_carts();
   test_options();

   properties_free(&properties);
   settings_free(&settings);
   printf("%d failures\n", failures);
   return failures != 0;
}
