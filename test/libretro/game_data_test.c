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
  Checks the cheats, the high scores and the settings of the developer: what
  they do to a console, and what is kept in files.

  Build and run, from the top of the tree:

    cc -std=c89 -D_GNU_SOURCE -DSOUND_SUPPORT -DDEBUGGER_SUPPORT \
       -Isrc/emucore -Isrc/emucore/tia -Isrc/common -Isrc/cheat \
       -Ilibretro-common/include test/libretro/game_data_test.c \
       src/cheat/cheats.c src/common/high_scores.c \
       src/common/dev_settings.c src/common/json_text.c \
       src/common/file_lend.c \
       src/emucore/cart*.c src/emucore/plus_rom.c \
       src/emucore/controller_type.c src/emucore/bankswitch.c \
       src/emucore/rom_detect.c src/emucore/md5_text.c \
       src/emucore/thumbulator.c src/emucore/properties.c \
       src/emucore/def_props.c src/emucore/machine.c \
       src/emucore/system.c src/emucore/switches.c src/emucore/m6502.c \
       src/emucore/m6532.c src/emucore/serializer.c \
       src/emucore/controller.c src/emucore/ctrl_*.c src/emucore/eeprom.c \
       src/emucore/tia/tia.c src/emucore/tia/tia_audio.c \
       src/emucore/tia/tia_input.c src/emucore/tia/delay_queue.c \
       src/emucore/tia/draw_counter_decodes.c \
       src/emucore/tia/frame-manager/frame_manager.c \
       src/emucore/settings.c src/common/audio_settings.c src/common/logger.c \
       libretro-common/encodings/encoding_crc32.c \
       libretro-common/features/features_cpu.c \
       libretro-common/queues/retro_spsc.c libretro-common/utils/md5.c \
       libretro-common/formats/json/rjson.c \
       libretro-common/file/file_path.c libretro-common/file/file_path_io.c \
       libretro-common/streams/file_stream.c \
       libretro-common/streams/interface_stream.c \
       libretro-common/streams/memory_stream.c \
       libretro-common/vfs/vfs_implementation.c \
       libretro-common/time/rtime.c \
       libretro-common/string/stdstring.c libretro-common/string/rstrtod.c \
       libretro-common/compat/compat_strl.c \
       libretro-common/compat/compat_posix_string.c \
       libretro-common/compat/compat_strcasestr.c \
       libretro-common/compat/fopen_utf8.c \
       libretro-common/encodings/encoding_utf.c -lm -o game_data_test \
       && ./game_data_test
*/
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cart_create.h"
#include "cheats.h"
#include "dev_settings.h"
#include "high_scores.h"
#include "machine.h"
#include "tia.h"

#define MD5   "0123456789abcdef0123456789abcdef"
#define PATH  "/tmp/game_data_test.cht"

static int failures;
static settings_t settings;
static properties_t properties;
static rng_t rng;
static events_t events;
static uint8_t image[8192];
static console_t console;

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

static void write_file(const char *text)
{
   FILE *file = fopen(PATH, "wb");

   check(file && fputs(text, file) >= 0 && !fclose(file), "the file can be written");
}

static bool file_is(const char *wanted)
{
   char text[1024];
   FILE *file  = fopen(PATH, "rb");
   size_t size = file ? fread(text, 1, sizeof(text) - 1, file) : 0;

   if (file)
      fclose(file);
   text[size] = '\0';
   if (strcmp(text, wanted) != 0)
      printf("  is \"%s\"\n", text);
   return !strcmp(text, wanted);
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
   write_file("\"ffff\" \"other:8011:1\"\r\n\n\"" MD5
         "\" \"one:8033:1,two:123440:0,1123551\"\n");
   cheats_read_file(&cheats, PATH);
   cheats_open(&cheats, &console, MD5, "8144");
   check(cheats.count == 4 && !strcmp(cheats.cheats[0].name, "one")
         && !strcmp(cheats.cheats[2].name, "1123551") && !strcmp(cheats.cheats[2].code, "01123551")
         && !cheats.cheats[1].is_enabled && cheats.cheats[3].is_enabled, "those of the file");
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
   check(cheats_add(&cheats, "a:b,c\"", "8055", true, 0) && cheats.count == 4
         && !strcmp(cheats.cheats[0].name, "a b c "), "another one in this place");
   cheats_update(&cheats);
   check(ram(0x80) == 0x55, "with its value");
   check(!cheats_add(&cheats, "bad", "1", true, -1) && cheats.count == 4, "a wrong code");
   cheats_remove(&cheats, 3);
   check(cheats.count == 3 && peek(0, 0xf124) == 0x11, "one is removed");
   cheats_use_once(&cheats, "8277");
   set_ram(0x80, 0);
   check(ram(0x82) == 0x77 && cheats.count == 3, "one that is used once");

   cheats_close(&cheats, MD5);
   cheats_update(&cheats);
   check(!cheats.count && !ram(0x80), "they are gone");
   cheats_write_file(&cheats, PATH);
   check(file_is("\"" MD5 "\" \"a b c :8055:1,1123551:01123551:0,8144:8144:1\"\n"
            "\"ffff\" \"other:8011:1\"\n"), "but in the file");
   cheats_open(&cheats, &console, MD5, "");
   while (cheats.count)
      cheats_remove(&cheats, 0);
   cheats_close(&cheats, MD5);
   cheats_write_file(&cheats, PATH);
   check(file_is("\"ffff\" \"other:8011:1\"\n"), "none is left");
   cheats_free(&cheats);

   cheats_read_file(&cheats, PATH);
   write_file("nothing");
   cheats_write_file(&cheats, PATH);
   check(file_is("nothing"), "it isn't written without a change");
   cheats_free(&cheats);
   remove(PATH);
}

/* ---------------------------------------------------------------------- */

static char *saved_text;
static int saved_variation;

static char *load_scores(void *data, const char *md5, int variation)
{
   char *text = NULL;

   (void)data;
   if (saved_text && variation == saved_variation && !strcmp(md5, MD5)
         && (text = (char*)malloc(strlen(saved_text) + 1)))
      strcpy(text, saved_text);
   return text;
}

static bool save_scores(void *data, const char *md5, int variation, const char *text)
{
   (void)data;
   (void)md5;
   free(saved_text);
   saved_variation = variation;
   if ((saved_text = (char*)malloc(strlen(text) + 1)))
      strcpy(saved_text, text);
   return true;
}

static void check_format(const high_score_props_t *props, int32_t score, int width,
      const char *wanted)
{
   char text[HIGH_SCORE_TEXT_SIZE];

   high_score_format(props, score, width, text);
   check(!strcmp(text, wanted), wanted);
}

static void check_high_scores(void)
{
   static const char full[] = "{\"notes\":\"a \\\"note\\\"\",\"score_addresses\":[\"0x80\","
         "\"0x81\"],\"score_digits\":5,\"score_trailing_zeroes\":1,\"special_address\":\"0x82\","
         "\"special_label\":\"Level\",\"special_zero_based\":true,"
         "\"variations_address\":\"0xf083\",\"variations_bcd\":false,\"variations_count\":12}";
   high_score_props_t props, again;
   high_scores_t scores, loaded;
   char md5[MD5_TEXT_SIZE];
   char other_md5[MD5_TEXT_SIZE];
   store_t store;
   char *text;
   int i;

   check(!high_score_props_read(&props, "") && props.digits == 4 && props.num_variations == 1
         && props.is_bcd && !*props.special, "none is defined");
   high_score_props_free(&props);
   check(!high_score_props_read(&props, "{\"score_digits\":") && !high_score_props_read(&props, "7"),
         "nonsense");
   high_score_props_free(&props);

   check(high_score_props_read(&props, full) && props.digits == 5 && props.trailing_zeroes == 1
         && props.addresses[0] == 0x80 && props.addresses[1] == 0x81 && !props.addresses[2]
         && props.special_address == 0x82 && !strcmp(props.special, "Level")
         && !strcmp(props.notes, "a \"note\"") && props.variation_address == 0xf083
         && props.num_variations == 12 && !props.is_variation_bcd
         && props.is_special_zero_based, "all is defined");
   text = high_score_props_write(&props);
   check(text && !strcmp(text, full), "it is written like that");
   check(text && high_score_props_read(&again, text), "and read again");
   high_score_props_md5(&props, md5);
   high_score_props_md5(&again, other_md5);
   check(!strcmp(md5, other_md5), "it has the same MD5");
   again.digits = 6;
   high_score_props_md5(&again, other_md5);
   check(strcmp(md5, other_md5) != 0, "another one is different");
   high_score_props_free(&again);
   free(text);
   high_score_props_read(&again, "{\"score_addresses\":[\"0xd5\",\"0xd6\",\"0xd7\"],"
         "\"score_digits\":6,\"variations_count\":1}");
   high_score_props_md5(&again, md5);
   check(!strcmp(md5, "89331a28b2f487c000e200a3c875d700"), "which is the one of older versions");
   high_score_props_free(&again);

   props.variation_address = 0x83;
   set_ram(0x80, 0x12);
   set_ram(0x81, 0x34);
   set_ram(0x82, 0x09);
   set_ram(0x83, 0x37);
   check(high_score_now(&console, &props) == 12340 && high_score_special(&console, &props) == 10
         && high_score_variation(&console, &props) == 7, "what the game has");
   set_ram(0x81, 0x3a);
   check(high_score_now(&console, &props) == HIGH_SCORE_NO_VALUE, "this is no number");
   props.is_bcd = false;
   check(high_score_now(&console, &props) == 0x123a * 10, "but this is one");
   check(high_score_now(NULL, &props) == HIGH_SCORE_NO_VALUE
         && high_score_special(NULL, &props) == HIGH_SCORE_NO_VALUE, "nothing without a console");
   props.is_bcd = true;
   check(high_score_convert(0x25, 20, true, false) == 25
         && high_score_convert(0xf5, 9, true, false) == 5
         && high_score_convert(0x13, 16, false, true) == 4
         && high_score_convert(0x0f, 9, true, false) == 0
         && high_score_convert(5, 1, false, true) == 1, "other bits are left out");

   check_format(&props, 0, 8, "");
   check_format(&props, 123, 0, "  123");
   check_format(&props, 123, 8, "     123");
   props.is_bcd = false;
   check_format(&props, 0xabc, 8, "   00abc");
   props.is_bcd = true;

   memset(&scores, 0, sizeof(scores));
   for (i = 1; i <= 11; i++)
   {
      int rank = high_scores_find_rank(&scores, i * 100, 0, false);

      check(rank == 0, "a new best one");
      high_scores_insert(&scores, rank);
      scores.ranks[rank].score = i * 100;
      sprintf(scores.ranks[rank].name, "N%d", i);
      strcpy(scores.ranks[rank].date, "26-12-26 10:00");
   }
   check(scores.ranks[9].score == 200 && high_scores_find_rank(&scores, 200, 0, false) == -1
         && high_scores_find_rank(&scores, 200, 1, false) == 9
         && high_scores_find_rank(&scores, 50, 0, true) == 0
         && high_scores_find_rank(&scores, 2000, 0, true) == -1, "ranks");
   high_scores_remove(&scores, 1);
   check(scores.ranks[1].score == 900 && !scores.ranks[9].score
         && high_scores_find_rank(&scores, 1, 0, false) == 9
         && high_scores_find_rank(&scores, 5000, 0, true) == 9, "one is removed");

   memset(&store, 0, sizeof(store));
   store.load_scores = load_scores;
   store.save_scores = save_scores;
   check(high_scores_load(&loaded, &store, MD5, 3, &props) == HIGH_SCORES_OK
         && !loaded.ranks[0].score, "there are none yet");
   high_scores_save(&scores, &store, MD5, 3, &props);
   check(high_scores_load(&loaded, &store, MD5, 3, &props) == HIGH_SCORES_OK
         && !memcmp(&loaded, &scores, sizeof(scores)), "they are saved");
   props.digits = 6;
   check(high_scores_load(&loaded, &store, MD5, 3, &props) == HIGH_SCORES_INVALID
         && !loaded.ranks[0].score, "for this definition");
   props.digits = 5;
   *strstr(saved_text, "1100") = '9';
   check(high_scores_load(&loaded, &store, MD5, 3, &props) == HIGH_SCORES_INVALID, "a cheater");
   *strstr(saved_text, "06050000") = '1';
   check(high_scores_load(&loaded, &store, MD5, 3, &props) == HIGH_SCORES_INCOMPATIBLE,
         "another version");
   free(saved_text);
   saved_text = NULL;
   high_score_props_free(&props);
}

/* ---------------------------------------------------------------------- */

static void check_dev_settings(void)
{
   dev_settings_t set, again;

   settings_set(&settings, "dev.tia.type", "custom");
   settings_set(&settings, "dev.tia.plinvphase", "1");
   settings_set(&settings, "dev.rwportbreak", "1");
   settings_set(&settings, "dev.console", "7800");
   dev_settings_load(&set, &settings, true);
   check(set.is_7800 && set.inverted_player_phase && set.break_on_write_port_read
         && !strcmp(set.random_cpu, "SAXYP") && set.num_states == 1000
         && !strcmp(set.interval, "1f"), "the developer");
   set.random_hotspots = true;
   set.debug_colors    = true;
   dev_settings_apply(&set, &console);
   check(console.config.cart->random_hotspots
         && console.machine->system.cpu->read_from_write_port_break
         && tia_using_fixed_colors(&console.machine->tia), "are applied");

   set.num_states = 123;
   strcpy(set.horizon, "3m");
   set.late_ball_swap = true;
   dev_settings_save(&set, &settings, true);
   dev_settings_load(&again, &settings, true);
   check(!memcmp(&set, &again, sizeof(set)) && settings_get_int(&settings, "dev.tm.size") == 123,
         "are saved");
   strcpy(set.tia_type, "standard");
   set.late_ball_swap = false;
   dev_settings_save(&set, &settings, true);
   check(settings_get_bool(&settings, "dev.tia.delayblswap"), "the custom TIA is kept");

   dev_settings_load(&set, &settings, false);
   check(!set.is_7800 && !set.break_on_write_port_read && !strcmp(set.tia_type, "standard")
         && set.num_states == 200 && !set.inverted_player_phase, "the player");
   dev_settings_save(&set, &settings, false);
   check(settings_get_bool(&settings, "dev.rwportbreak"), "doesn't change the developer's");
   dev_settings_apply(&set, &console);
   check(!console.config.cart->random_hotspots
         && !tia_using_fixed_colors(&console.machine->tia), "are applied as well");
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
      check_high_scores();
      check_dev_settings();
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
