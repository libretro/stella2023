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

    cc -std=c89 -D_GNU_SOURCE -DSOUND_SUPPORT -Isrc/emucore \
       -Isrc/emucore/tia -Isrc/common \
       -Ilibretro-common/include test/libretro/console_test.c \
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
       libretro-common/queues/retro_spsc.c libretro-common/utils/md5.c \
       libretro-common/string/stdstring.c libretro-common/string/rstrtod.c \
       libretro-common/compat/compat_strl.c \
       libretro-common/encodings/encoding_utf.c -lm -o console_test \
       && ./console_test
*/
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cart_create.h"
#include "console.h"
#include "tia.h"

static int failures;
static rng_t rng;
static events_t events;
static settings_t settings;
static audio_settings_t audio;
static properties_t properties;
static uint8_t image[8192];

/* What the console has told */
static char said[200];
static int gauge_value, gauge_min, gauge_max;
static int videos_opened, controllers_changed, modes_changed;
static bool has_phosphor;
static audio_queue_t *playing;

static void check(bool ok, const char *what)
{
   if (ok)
      return;
   printf("FAILED: %s (\"%s\")\n", what, said);
   failures++;
}

static void on_message(void *data, const char *text) { strcpy(said, text); }

static void on_gauge(void *data, const char *what, const char *text, int value, int min, int max)
{
   sprintf(said, "%.80s|%.80s", what, text);
   gauge_value = value;
   gauge_min   = min;
   gauge_max   = max;
}

static void on_video(void *data)               { videos_opened++; }
static bool on_format(void *data)              { videos_opened++; return true; }
static void on_filter(void *data)              { }
static void on_phosphor(void *data, bool enable, int blend) { has_phosphor = enable; }
static bool on_ask_phosphor(void *data)        { return has_phosphor; }
static void on_detected(void *data, bool enable) { has_phosphor = enable; }
static void on_audio(void *data, audio_queue_t *queue, const emulation_timing_t *timing)
{
   playing = queue;
}
static void on_map(void *data, enum controller_type type, enum controller_jack jack,
                   enum controller_type first, enum controller_type second) { }
static void on_controllers(void *data)         { controllers_changed++; }
static void on_mode(void *data)                { modes_changed++; }
static bool on_ask_recording(void *data)       { return false; }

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
   config.host.message             = on_message;
   config.host.gauge               = on_gauge;
   config.host.open_video          = on_video;
   config.host.format_changed      = on_format;
   config.host.filter_changed      = on_filter;
   config.host.set_phosphor        = on_phosphor;
   config.host.has_phosphor        = on_ask_phosphor;
   config.host.phosphor_detected   = on_detected;
   config.host.open_audio          = on_audio;
   config.host.map_controller      = on_map;
   config.host.controllers_changed = on_controllers;
   config.host.mode_changed        = on_mode;
   config.host.is_recording        = on_ask_recording;

   config.settings       = &settings;
   config.audio_settings = &audio;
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
   strcpy(said, console_format_text(console));
   check(!strcmp(said, format), name);
   check(settings_get_bool(&settings, "fastscbios"), "the setting is as it was before");
   console_delete(console);
   cartridge_delete(cart);
}

static void run_frames(console_t *console, int frames)
{
   while (frames-- > 0)
      machine_run(console->machine, NULL, MACHINE_FRAME_CYCLES);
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

static void test_changes(void)
{
   cartridge_t *cart;
   console_t *console;
   int changed;
   int i;

   write_program(image, 4096, 129, 129);
   cart    = make_cart(4096, "AUTO");
   changed = controllers_changed;
   console = make_console(cart, "game.bin");
   check(console && controllers_changed == changed + 1, "the controllers are told about");
   check(!strcmp(cart->about, "4K* (4K) "), "about the cartridge");
   check(console_refresh_rate(console) == 60, "60 Hz");
   run_frames(console, 5);
   sprintf(said, "%f", console_frame_rate(console));
   check(console_frame_rate(console) == 60.0f, "its frame rate");

   /* Just told, and nothing is changed by that */
   console_change_format(console, 0);
   check(!strcmp(said, "NTSC* mode"), "the format is told");
   check(!strcmp(properties_get(&properties, PROP_DISPLAY_FORMAT), "AUTO"), "and still automatic");
   console_change_format(console, 1);
   check(!strcmp(said, "PAL mode") && console_refresh_rate(console) == 50, "PAL");
   check(console->machine->system.timing == CONSOLE_PAL, "the system knows it");
   check(!strcmp(properties_get(&properties, PROP_DISPLAY_FORMAT), "PAL"), "and the properties");
   for (i = 0; i < 5; i++)
      console_change_format(console, 1);
   check(!strcmp(said, "Auto-detect mode: NTSC"), "back to automatic");
   console_change_format(console, -1);
   check(!strcmp(said, "SECAM60 mode"), "backwards");
   console_set_format(console, DISPLAY_FORMAT_AUTO, false);

   /* The next one of a controller that was detected */
   check(console->controllers[0]->type == CONTROLLER_JOYSTICK, "a joystick");
   console_change_left_controller(console, 0);
   check(!strcmp(said, "Left controller Joystick"), "which is told");
   check(!strcmp(properties_get(&properties, PROP_CONTROLLER_LEFT), "AUTO"), "and still automatic");
   console_change_left_controller(console, 1);
   check(console->controllers[0]->type == CONTROLLER_JOYSTICK + 1, "the next one");
   console_change_swap_ports(console, 1);
   check(!strcmp(said, "Swap ports enabled"), "swap ports");
   check(console->controllers[1]->type == CONTROLLER_JOYSTICK + 1, "on the other side");
   console_change_right_controller(console, 0);
   check(!strcmp(said, "Right controller Joystick"), "the one that belongs to the right");
   for (i = 1; i < CONTROLLER_LAST; i++)
   {
      console_change_left_controller(console, 1);
      run_frames(console, 1);
   }
   check(console->controllers[1]->type == CONTROLLER_JOYSTICK + 1, "all of them once");
   console_change_swap_ports(console, 1);

   /* Limits */
   for (i = 0; i < 30; i++)
      console_change_vcenter(console, 1);
   check(gauge_value == gauge_max && gauge_min < 0, "the highest position");
   for (i = 0; i < 60; i++)
      console_change_vcenter(console, -1);
   check(gauge_value == gauge_min, "the lowest position");
   for (i = 0; i < 40; i++)
      console_change_auto_fire_rate(console, 1);
   check(!strcmp(said, "Autofire rate|30 Hz"), "autofire");
   check(settings_get_bool(&settings, "autofire"), "which is on then");
   for (i = 0; i < 40; i++)
      console_change_auto_fire_rate(console, -1);
   check(!strcmp(said, "Autofire rate|Off"), "and off");

   has_phosphor = false;
   console_change_phosphor(console, 1);
   check(has_phosphor && !strcmp(said, "Phosphor effect enabled"), "phosphor");

   console_change_object(console, 0, 1);
   check(!strcmp(said, "TIA bits disabled"), "the objects");
   console_change_object(console, 0, 1);
   check(!strcmp(said, "TIA bits enabled"), "and again");
   console_change_collision(console, P0Bit, 1);
   check(!strcmp(said, "P0 collision disabled"), "one collision");

   changed = modes_changed;
   console_change_developer(console, 0);
   check(modes_changed == changed, "the mode is told");
   console_change_developer(console, 1);
   check(modes_changed == changed + 1 && settings_developer(&settings), "developer settings");
   console_change_developer(console, 1);
   check(!settings_developer(&settings), "player settings");

   console_fry(console);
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

static void test_sound(void)
{
   cartridge_t *cart;
   console_t *console;
   const audio_queue_t *first;
   int16_t *fragment = NULL;
   int16_t *next;
   int count         = 0;

   write_program(image, 4096, 129, 129);
   cart    = make_cart(4096, "AUTO");
   console = make_console(cart, "game.bin");
   console_open_audio(console);
   first = playing;
   check(first && first->fragment_size == console->timing.audio_fragment_size, "a queue");
   run_frames(console, 40);
   /* One more as long as none of them is played */
   sprintf(said, "%u of %u", (unsigned)audio_queue_size(playing),
         (unsigned)console->timing.audio_queue_capacity);
   check(audio_queue_size(playing) == console->timing.audio_queue_capacity + 1, "it is full");
   while ((next = audio_queue_dequeue(playing, fragment)))
   {
      fragment = next;
      count++;
   }
   check((uint32_t)count == console->timing.audio_queue_capacity + 1, "all of it is played");

   console_change_speed(console, 1);
   check(!strcmp(said, "Emulation speed|110%"), "faster");
   check(playing == console->audio_queue, "from another queue");
   console_change_turbo(console, 1);
   check(console->timing.cycles_per_second > 40 * 1190000, "turbo");
   check(console->timing.audio_queue_capacity < 100, "which needs no longer queue");
   run_frames(console, 5);

   console_delete(console);
   cartridge_delete(cart);
   check(!playing, "silence at the end");
}

static void test_queue(void)
{
   /* Until one is played there is room for one more */
   audio_queue_t *queue = audio_queue_new(100, 2, true);
   int16_t *in          = audio_queue_enqueue(queue, NULL);
   int16_t *out         = NULL;
   int i;

   check(!audio_queue_dequeue(queue, NULL), "nothing yet");
   for (i = 1; i <= 5; i++)
   {
      in[0] = in[199] = (int16_t)i;
      in = audio_queue_enqueue(queue, in);
   }
   check(audio_queue_size(queue) == 3, "no more than its capacity");
   for (i = 1; i <= 3; i++)
   {
      out = audio_queue_dequeue(queue, out);
      check(out && out[0] == i && out[199] == i, "in order");
   }
   check(!audio_queue_dequeue(queue, out) && out[0] == 3, "the last one stays");
   audio_queue_free(queue);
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
   audio_settings_init(&audio, &settings);
   properties_init(&properties);

   test_formats();
   test_changes();
   reset_properties();
   test_sound();
   test_queue();
   reset_properties();
   test_carts();
   test_options();

   properties_free(&properties);
   settings_free(&settings);
   printf("%d failures\n", failures);
   return failures != 0;
}
