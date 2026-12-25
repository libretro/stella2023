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
  Checks the settings, the ROM properties and what of them stays in the
  database.

  Build and run, from the top of the tree:

    cc -std=c89 -DSOUND_SUPPORT -D_GNU_SOURCE -Isrc/emucore -Isrc/emucore/tia \
       -Isrc/common -Isrc/lib/sqlite -Ilibretro-common/include \
       test/libretro/settings_test.c src/emucore/settings.c \
       src/emucore/properties.c src/emucore/def_props.c \
       src/common/audio_settings.c src/common/stella_db.c \
       src/common/json_text.c src/common/file_lend.c src/common/logger.c \
       libretro-common/formats/json/rjson.c libretro-common/string/rstrtod.c \
       libretro-common/string/stdstring.c libretro-common/compat/compat_strl.c \
       libretro-common/compat/fopen_utf8.c \
       libretro-common/encodings/encoding_utf.c \
       libretro-common/streams/file_stream.c \
       libretro-common/streams/interface_stream.c \
       libretro-common/streams/memory_stream.c \
       libretro-common/vfs/vfs_implementation.c libretro-common/time/rtime.c \
       libretro-common/file/file_path.c libretro-common/file/file_path_io.c \
       libretro-common/encodings/encoding_crc32.c \
       libretro-common/features/features_cpu.c src/lib/sqlite/source/sqlite3.c \
       -lpthread -ldl -lm -o settings_test && ./settings_test DIRECTORY/

  The database is made in that directory, which has to be empty.
*/
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "audio_settings.h"
#include "logger.h"
#include "properties.h"
#include "settings.h"
#include "stella_db.h"

#define KNOWN_MD5 "000509d1ed2b8d30a9d94be1b3b5febb"   /* the first one there is */
#define OTHER_MD5 "00000000000000000000000000000001"

static int failures;

static void check(bool ok, const char *what)
{
   if (ok)
      return;
   printf("FAILED: %s\n", what);
   failures++;
}

#define is(settings, key, text) (!strcmp(settings_get(settings, key), text))
#define has(properties, prop, text) (!strcmp(properties_get(properties, prop), text))

static void test_settings(void)
{
   size_t i;
   settings_t settings;
   settings_option_t options[8];

   check(settings_init(&settings), "there is memory");
   for (i = 1; i < settings.count; i++)
      if (strcmp(settings.entries[i - 1].key, settings.entries[i].key) >= 0)
         check(false, settings.entries[i].key);

   check(is(&settings, "palette", "standard"), "a default");
   check(is(&settings, "nothing", "") && settings_get_int(&settings, "nothing") == 0,
         "a setting that doesn't exist");
   check(settings_get_bool(&settings, "vsync") && !settings_get_bool(&settings, "fullscreen"),
         "true and false");

   settings_set_int(&settings, "a", -12);
   settings_set(&settings, "zz", " 99999999999999999999");
   settings_set(&settings, "m", "1.05x");
   check(settings_get_int(&settings, "a") == -12, "the first one of all");
   check(settings_get_int(&settings, "zz") > 2147483646, "too big a number");
   check(settings_get_double(&settings, "m") == 1.05 && settings_get_int(&settings, "m") == 1,
         "a fraction");
   settings_set(&settings, "zz", settings_get(&settings, "zz") + 2);
   check(is(&settings, "zz", "9999999999999999999"), "a value lent from the setting itself");
   for (i = 0; i < 300; i++)
   {
      char key[16];

      sprintf(key, "key%u", (unsigned)(i * 7919 % 1000));
      settings_set_int(&settings, key, (int)i);
   }
   check(settings_get_int(&settings, "key919") == 1 && is(&settings, "palette", "standard"),
         "many settings");

   check(is(&settings, "plr.console", settings_mode_get(&settings, "console")) &&
         !settings_mode_get_bool(&settings, "stats"), "those of the player");
   settings_set(&settings, "dev.settings", "true");
   settings_set(&settings, "dev.console", "7800");
   check(settings_is_7800(&settings) && settings_mode_get_bool(&settings, "stats"),
         "and of the developer");
   settings_free(&settings);

   settings_init(&settings);
   options[0].key = "speed";          options[0].value = "-1";
   options[1].key = "tia.dbgcolors";  options[1].value = "roygpp";
   options[2].key = "palette";        options[2].value = "stand";
   options[3].key = "psense";         options[3].value = "1000";
   options[4].key = "ssinterval";     options[4].value = "11";
   options[5].key = "plr.tm.size";    options[5].value = "30";
   options[6].key = "tv.phosphor";    options[6].value = "autoon";
   options[7].key = "audio.preset";   options[7].value = "9";
   settings_load(&settings, NULL, options, 8);
   check(is(&settings, "speed", "1.0") && is(&settings, "tia.dbgcolors", "roygpb") &&
         is(&settings, "palette", "standard"), "nonsense is replaced");
   check(is(&settings, "psense", "30") && is(&settings, "ssinterval", "10") &&
         is(&settings, "plr.tm.uncompressed", "30"), "or limited");
   check(is(&settings, "tv.phosphor", "autoon"), "and the rest is kept");
   check(is(&settings, "audio.preset", "3"), "the same goes for the sound");
   check(!settings_save(&settings), "without a store there is nowhere to save");
   settings_free(&settings);
}

static void test_audio(void)
{
   settings_t settings;
   audio_settings_t audio, copy;

   settings_init(&settings);
   audio_settings_init(&audio, &settings);
   check(audio_settings_preset(&audio) == AUDIO_DEFAULT_PRESET &&
         audio_settings_fragment_size(&audio) == 1024, "the values of the preset count");
   copy            = audio;
   copy.persistent = false;
   audio_settings_set_preset(&copy, AUDIO_PRESET_ULTRA_QUALITY_MINIMAL_LAG);
   audio_settings_set(&copy, SETTING_AUDIO_VOLUME, 5);
   check(audio_settings_sample_rate(&copy) == 96000 &&
         audio_settings_sample_rate(&audio) == 44100 && audio_settings_volume(&audio) == 80,
         "a copy can be tried out");
   audio_settings_set_preset(&audio, AUDIO_PRESET_CUSTOM);
   check(audio_settings_fragment_size(&audio) == 512 && is(&settings, "audio.preset", "1"),
         "now it is the single ones");
   audio_settings_set(&audio, SETTING_AUDIO_FRAGMENT_SIZE, 500);
   check(audio_settings_fragment_size(&audio) == 512, "which have to make sense");
   settings_set(&settings, "audio.preset", "4");
   check(audio_settings_sample_rate(&audio) == 48000, "a change of the settings is seen");
   settings_free(&settings);
}

static void test_properties(void)
{
   static const char file[] =
      "\"Cart.MD5\" \"" OTHER_MD5 "\"\r\n\"Cart.Name\" \"A \\\"b\\\" \\\\ c\\d\"\n"
      "\"Unknown\" \"x\"\n\"Controller.Left\" \"auto-detect\"\n"
      "\"Controller.Right\" \"Paddles\"\n\"Display.PPBlend\" \"101\"\n\"\"\n\n"
      "\"Cart.Name\" \"second\"\n\"\"\n\"Cart.Name\" \"no end";
   const char *text = file;
   const char *end  = file + sizeof(file) - 1;
   char *written;
   properties_t a, b;

   properties_init(&a);
   properties_init(&b);
   check(has(&a, PROP_CART_TYPE, "AUTO") && properties_equal(&a, &b) &&
         !properties_write(&a), "the defaults");

   check(properties_read(&a, &text, end), "an entry is read");
   check(has(&a, PROP_CART_NAME, "A \"b\" \\ c\\d"), "with quotes and backslashes");
   check(has(&a, PROP_CONTROLLER_LEFT, "AUTO") && has(&a, PROP_CONTROLLER_RIGHT, "PADDLES") &&
         has(&a, PROP_DISPLAY_PP_BLEND, "0"), "in their normal form");
   properties_copy(&b, &a);
   check(properties_equal(&a, &b), "a copy");
   check(properties_read(&a, &text, end) && has(&a, PROP_CART_NAME, "second") &&
         has(&a, PROP_CART_MD5, ""), "the next entry");
   check(!properties_read(&a, &text, end) && text == end, "and half a one");

   written = properties_write(&b);
   text    = written;
   check(properties_read(&a, &text, written + strlen(written)) && properties_equal(&a, &b),
         "what is written can be read");
   free(written);

   properties_set(&a, PROP_CART_NAME, properties_get(&a, PROP_CART_NAME) + 2);
   check(has(&a, PROP_CART_NAME, "\"b\" \\ c\\d"), "a value lent from the property itself");
   properties_reset(&a, PROP_CART_NAME);
   check(has(&a, PROP_CART_NAME, ""), "back at the default");
   check(property_from_name("Bezel.Name") == PROP_BEZEL_NAME &&
         property_from_name("Bezel") == PROP_COUNT, "names");
   properties_free(&a);
   properties_free(&b);
}

static void test_set(void)
{
   unsigned i;
   properties_t a, b;
   properties_set_t set;

   properties_init(&a);
   properties_init(&b);
   properties_set_init(&set);

   for (i = 0; i < def_props_count; i++)
      if (!properties_set_find(&set, def_props[i], &a, true) ||
          !has(&a, PROP_CART_MD5, def_props[i]) || a.owned)
      {
         check(false, def_props[i]);
         break;
      }
   check(def_props_count > 3600, "all of the built-in ones are found, and lent");
   check(!properties_set_find(&set, OTHER_MD5, &a, false) && has(&a, PROP_CART_MD5, ""),
         "nobody knows this one");
   check(properties_set_find(&set, "000509D1ED2B8D30A9D94BE1B3B5FEBB", &a, false) &&
         has(&a, PROP_CART_RARITY, "Hack"), "an MD5 in capitals");

   properties_set_insert(&set, &a, false);
   check(!set.count, "there is no need to have it twice");
   properties_set(&a, PROP_CART_NOTE, "mine");
   properties_set_insert(&set, &a, false);
   check(properties_set_find(&set, KNOWN_MD5, &b, false) && has(&b, PROP_CART_NOTE, "mine"),
         "one's own wins");
   check(properties_set_find(&set, KNOWN_MD5, &b, true) && !has(&b, PROP_CART_NOTE, "mine"),
         "unless it isn't wanted");
   properties_set_insert(&set, &b, false);
   check(!set.count, "and goes away when it is like the built-in one again");

   for (i = 0; i < 20; i++)
   {
      char md5[33];

      sprintf(md5, "%032u", i);
      properties_set(&a, PROP_CART_MD5, md5);
      properties_set_insert(&set, &a, false);
   }
   check(set.count == 20 && properties_set_find(&set, OTHER_MD5, &b, false), "many of them");
   properties_free(&a);
   properties_free(&b);
   properties_set_free(&set);
}

static void write_file(const char *directory, const char *name, const char *text)
{
   char path[1024];
   FILE *file;

   sprintf(path, "%.900s%s", directory, name);
   if ((file = fopen(path, "wb")))
   {
      fputs(text, file);
      fclose(file);
   }
}

static void test_db(const char *directory)
{
   char *text;
   settings_t settings;
   properties_t a, b;
   properties_set_t set;
   store_t *store;

   write_file(directory, "stellarc", "; a comment\nspeed = 2.0\n\t ; =\n palette\t=  z26 \r\n"
         "own = a = b\nnothing\n= x\n");
   write_file(directory, "stella.pro", "\"Cart.MD5\" \"" OTHER_MD5 "\"\n\"Cart.Name\" \"old\"\n"
         "\"\"\n\n\"Cart.Name\" \"without an MD5\"\n\"\"\n\n\"Cart.MD5\" \"" KNOWN_MD5 "\"\n"
         "\"Cart.Name\" \"changed\"\n\"\"\n");

   if (!(store = stella_db_open(directory)))
   {
      check(false, "the database can be opened");
      return;
   }
   settings_init(&settings);
   settings_load(&settings, store, NULL, 0);
   check(is(&settings, "speed", "2.0") && is(&settings, "palette", "z26") &&
         is(&settings, "own", "a = b"), "old settings are imported");

   properties_init(&a);
   properties_init(&b);
   properties_set_init(&set);
   set.store = store;
   check(properties_set_find(&set, OTHER_MD5, &a, false) && has(&a, PROP_CART_NAME, "old") &&
         properties_set_find(&set, KNOWN_MD5, &a, false) && has(&a, PROP_CART_NAME, "changed"),
         "and old properties");

   settings_set(&settings, "palette", "user");
   settings_put(&settings, "cursor", "1");
   settings_set(&settings, "own", "gone");
   properties_set(&a, PROP_CART_HIGHSCORE, "{\"score_addresses\":[\"0xd5\"],\"score_digits\":6}");
   properties_set(&a, PROP_CART_NAME, "\"M\303\274ll\" \\ \001");
   properties_set(&a, PROP_CONTROLLER_PADDLES_X_CENTER, "-3");
   properties_set_insert(&set, &a, true);
   check(store->save_scores(store->data, KNOWN_MD5, 3, "{}") &&
         store->save_scores(store->data, KNOWN_MD5, 3, "{ \"a\": 1 }"), "scores are saved");
   settings_free(&settings);
   store->close(store->data);

   write_file(directory, "stellarc", "speed = 3.0\n");
   store = stella_db_open(directory);
   if (!store)
   {
      check(false, "the database can be opened again");
      return;
   }
   set.store = store;
   settings_init(&settings);
   settings_load(&settings, store, NULL, 0);
   check(is(&settings, "speed", "2.0"), "nothing is imported twice");
   check(is(&settings, "palette", "user") && is(&settings, "cursor", "2") &&
         is(&settings, "own", "a = b"), "what was set is there, and nothing else");
   settings_put(&settings, "cursor", "3");
   check(settings_save(&settings), "all of it is saved");
   settings_free(&settings);
   settings_init(&settings);
   settings_load(&settings, store, NULL, 0);
   check(is(&settings, "cursor", "3"), "and loaded");
   settings_free(&settings);

   check(properties_set_find(&set, KNOWN_MD5, &b, false) && properties_equal(&a, &b),
         "properties come back as they were");
   properties_set_find(&set, KNOWN_MD5, &a, true);
   properties_set_insert(&set, &a, true);
   check(properties_set_find(&set, KNOWN_MD5, &b, false) && properties_equal(&a, &b) &&
         !store->load_properties(store->data, KNOWN_MD5, &b), "and are removed");

   text = store->load_scores(store->data, KNOWN_MD5, 3);
   check(text && !strcmp(text, "{ \"a\": 1 }"), "the last scores");
   free(text);
   check(!store->load_scores(store->data, KNOWN_MD5, 4), "none for another variation");
   properties_free(&a);
   properties_free(&b);
   properties_set_free(&set);
   store->close(store->data);
}

/* Something else is in the way of the database */
static void test_broken(const char *directory)
{
   store_t *store;

   write_file(directory, "stella.sqlite3-wal", "");
   write_file(directory, "stella.sqlite3", "this is not a database, and long enough to tell");
   store = stella_db_open(directory);
   check(store != NULL, "a broken database is replaced");
   if (store)
      store->close(store->data);
   check(!stella_db_open("/there/is/no/such/directory/"), "without a directory there is none");
}

int main(int argc, char **argv)
{
   logger_set_parameters(LOGGER_ERROR, false);
   test_settings();
   test_audio();
   test_properties();
   test_set();
   if (argc > 1)
   {
      test_db(argv[1]);
      test_broken(argv[1]);
   }

   if (!failures)
      printf("all passed\n");
   return failures != 0;
}
