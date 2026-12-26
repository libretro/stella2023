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

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <string/rstrtod.h>

#include "audio_settings.h"
#include "controller.h"
#include "logger.h"
#include "settings.h"
#include "tia/frame-manager/frame_manager.h"

#define TEXT_OF_(number) #number
#define TEXT_OF(number)  TEXT_OF_(number)

#ifdef GUI_SUPPORT
#define JITTER_ENABLED           "true"
#define JITTER_PLR_SENSE         TEXT_OF(JITTER_PLR_SENSITIVITY)
#define JITTER_DEV_SENSE         TEXT_OF(JITTER_DEV_SENSITIVITY)
#define JITTER_PLR_RECOVERY_TIME TEXT_OF(JITTER_PLR_RECOVERY)
#define JITTER_DEV_RECOVERY_TIME TEXT_OF(JITTER_DEV_RECOVERY)
#else
#define JITTER_ENABLED           "false"
#define JITTER_PLR_SENSE         "1"
#define JITTER_DEV_SENSE         "1"
#define JITTER_PLR_RECOVERY_TIME "1"
#define JITTER_DEV_RECOVERY_TIME "1"
#endif

typedef struct default_setting
{
   const char *key;
   const char *value;
   bool permanent;
} default_setting_t;

/* Sorted by key, as strcmp() does. */
static const default_setting_t defaults[] = {
   { "_favoriteroms", "", true },
   { "_popularroms", "", true },
   { "_recentroms", "", true },
   { "adeadzone", "0", true },
   { "altsorting", "false", true },
   { "altuipalette", "false", true },
   { "audio.buffer_size", "3", true },
   { "audio.device", "0", true },
   { "audio.dpc_pitch", "20000", true },
   { "audio.enabled", "1", true },
   { "audio.fragment_size", "512", true },
   { "audio.headroom", "2", true },
   { "audio.preset", "3", true },
   { "audio.resampling_quality", "2", true },
   { "audio.sample_rate", "44100", true },
   { "audio.stereo", "0", true },
   { "audio.volume", "80", true },
   { "autofire", "0", true },
   { "autofirerate", "0", true },
   { "autopause", "0", true },
   { "autoslot", "false", true },
   { "avoxport", "", true },
   { "basic_settings", "0", true },
   { "bezel.dir", "", true },
   { "bezel.show", "true", true },
   { "bezel.win.auto", "true", true },
   { "bezel.win.bottom", "0", true },
   { "bezel.win.left", "12", true },
   { "bezel.win.right", "12", true },
   { "bezel.win.top", "0", true },
   { "bezel.windowed", "false", true },
   { "center", "true", true },
   { "combomap", "", true },
   { "confirmexit", "0", true },
   { "ctrldelay", "400", true },
   { "ctrlrate", "20", true },
   { "cursor", "2", true },
#ifdef DEBUGGER_SUPPORT
   { "dbg.autosave", "false", true },
   { "dbg.display", "0", true },
   { "dbg.fontsize", "medium", true },
   { "dbg.fontstyle", "0", true },
   { "dbg.ghostreadstrap", "true", true },
   { "dbg.logbreaks", "false", true },
   { "dbg.logtrace", "false", true },
   { "dbg.pos", "50x50", true },
   { "dbg.res", "1160x770", true },
   { "dbg.uhex", "false", true },
#endif
   { "dcsense", "10", true },
   { "dejitter.base", "0", true },
   { "dejitter.diff", "0", true },
   { "detectntsc50", "false", true },
   { "detectpal60", "false", true },
   { "dev.bankrandom", "true", true },
   { "dev.colorloss", "true", true },
   { "dev.console", "2600", true },
   { "dev.cpurandom", "SAXYP", true },
   { "dev.debugcolors", "false", true },
   { "dev.detectedinfo", "true", true },
   { "dev.extaccess", "true", true },
   { "dev.hsrandom", "true", true },
   { "dev.ramrandom", "true", true },
#ifdef DEBUGGER_SUPPORT
   { "dev.rwportbreak", "true", true },
#endif
   { "dev.settings", "false", true },
   { "dev.stats", "true", true },
#ifdef DEBUGGER_SUPPORT
   { "dev.thumb.chiptype", "0", true },
   { "dev.thumb.cyclefactor", "1.05", true },
   { "dev.thumb.inccycles", "true", true },
   { "dev.thumb.mammode", "2", true },
#endif
   { "dev.thumb.trapfatal", "true", true },
   { "dev.tia.blinvphase", "true", true },
   { "dev.tia.delaybkcolor", "true", true },
   { "dev.tia.delayblswap", "true", true },
   { "dev.tia.delaypfbits", "true", true },
   { "dev.tia.delaypfcolor", "true", true },
   { "dev.tia.delayplswap", "true", true },
   { "dev.tia.msinvphase", "true", true },
   { "dev.tia.pfscoreglitch", "true", true },
   { "dev.tia.plinvphase", "true", true },
   { "dev.tia.type", "standard", true },
   { "dev.tiadriven", "true", true },
   { "dev.tiarandom", "true", true },
   { "dev.timemachine", "1", true },
   { "dev.tm.horizon", "30s", true },
   { "dev.tm.interval", "1f", true },
   { "dev.tm.size", "1000", true },
   { "dev.tm.uncompressed", "600", true },
   { "dev.tv.jitter", JITTER_ENABLED, true },
   { "dev.tv.jitter_recovery", JITTER_DEV_RECOVERY_TIME, true },
   { "dev.tv.jitter_sense", JITTER_DEV_SENSE, true },
#ifdef DEBUGGER_SUPPORT
   { "dev.wrportbreak", "true", true },
#endif
   { "dialogfont", "medium", true },
   { "dialogpos", "0", true },
#ifdef DEBUGGER_SUPPORT
   { "dis.gfxformat", "2", true },
   { "dis.relocate", "false", true },
   { "dis.resolve", "true", true },
   { "dis.showaddr", "true", true },
#endif
   { "display", "0", true },
   { "dsense", "10", true },
   { "event_ver", "1", true },
   { "exitlauncher", "false", true },
   { "fastscbios", "true", true },
   { "favorites", "true", true },
   { "filterbstypes", "true", true },
   { "followlauncher", "false", true },
   { "fullscreen", "false", true },
   { "grabmouse", "true", true },
   { "hidpi", "false", true },
   { "initials", "", true },
   { "joyallow4", "false", true },
   { "joydeadzone", "13", true },
   { "joymap", "", true },
   { "keymap_drv", "", true },
   { "keymap_emu", "", true },
   { "keymap_joy", "", true },
   { "keymap_key", "", true },
   { "keymap_pad", "", true },
   { "keymap_ui", "", true },
   { "lastrom", "", true },
   { "launcherbuttons", "false", true },
   { "launcherdisplay", "0", true },
   { "launcherextensions", "false", true },
   { "launcherfont", "medium", true },
   { "launcherpos", "50x50", true },
   { "launcherres", "900x600", true },
   { "launchersubdirs", "false", true },
   { "listdelay", "300", true },
   { "loglevel", "1", true },
   { "logtoconsole", "0", true },
   { "maxrecentroms", "20", true },
   { "maxres", "", false },
   { "mdouble", "500", true },
   { "modcombo", "true", true },
   { "msense", "10", true },
   { "mwheel", "4", true },
   { "pal.blue_scale", "0.0", true },
   { "pal.blue_shift", "0.0", true },
   { "pal.brightness", "0.0", true },
   { "pal.contrast", "0.0", true },
   { "pal.gamma", "0.0", true },
   { "pal.green_scale", "0.0", true },
   { "pal.green_shift", "0.0", true },
   { "pal.hue", "0.0", true },
   { "pal.phase_ntsc", "26.2", true },
   { "pal.phase_pal", "31.3", true },
   { "pal.red_scale", "0.0", true },
   { "pal.red_shift", "0.0", true },
   { "pal.saturation", "0.0", true },
   { "palette", "standard", true },
   { "pausedim", "true", true },
   { "plinear", "100", true },
   { "plr.bankrandom", "false", true },
   { "plr.colorloss", "false", true },
   { "plr.console", "2600", true },
   { "plr.cpurandom", "AXYP", true },
   { "plr.debugcolors", "false", true },
   { "plr.detectedinfo", "false", true },
   { "plr.extaccess", "false", true },
   { "plr.ramrandom", "true", true },
   { "plr.stats", "false", true },
   { "plr.tiarandom", "false", true },
   { "plr.timemachine", "1", true },
   { "plr.tm.horizon", "10m", true },
   { "plr.tm.interval", "30f", true },
   { "plr.tm.size", "200", true },
   { "plr.tm.uncompressed", "60", true },
   { "plr.tv.jitter", JITTER_ENABLED, true },
   { "plr.tv.jitter_recovery", JITTER_PLR_RECOVERY_TIME, true },
   { "plr.tv.jitter_sense", JITTER_PLR_SENSE, true },
   { "plusroms.fixedid", "", true },
   { "plusroms.id", "", false },
   { "plusroms.nick", "", true },
   { "psense", "20", true },
   { "romdir", "", true },
   { "romloadcount", "0", false },
   { "romviewer", "1", true },
   { "saport", "lr", true },
   { "saveonexit", "none", true },
   { "saveuserdir", "false", true },
   { "settings.version", "0", true },
   { "snaploaddir", "", true },
   { "snapname", "int", true },
   { "snapsavedir", "", true },
   { "speed", "1.0", true },
   { "ss1x", "false", true },
   { "ssinterval", "2", true },
   { "sssingle", "false", true },
   { "stella.version", "6.2.1", true },
   { "threads", "false", true },
   { "tia.correct_aspect", "true", true },
   { "tia.dbgcolors", "roygpb", true },
   { "tia.fs_overscan", "0", true },
   { "tia.fs_refresh", "false", true },
   { "tia.fs_stretch", "false", true },
   { "tia.inter", "false", true },
   { "tia.vsizeadjust", "0", true },
   { "tia.zoom", "3", true },
   { "tsense", "10", true },
   { "turbo", "0", false },
   { "tv.artifacts", "0.0", true },
   { "tv.bleed", "0.0", true },
   { "tv.filter", "0", true },
   { "tv.fringing", "0.0", true },
   { "tv.phosblend", "50", true },
   { "tv.phosphor", "byrom", true },
   { "tv.resolution", "0.0", true },
   { "tv.scanlines", "0", true },
   { "tv.scanmask", "standard", true },
   { "tv.sharpness", "0.0", true },
   { "uimessages", "true", true },
   { "uipalette", "standard", true },
   { "uipalette2", "dark", true },
   { "usemouse", "analog", true },
   { "userdir", "", true },
   { "video", "", true },
   { "vsync", "true", true },
   { "windowedpos", "50x50", true }
};

#define NUM_DEFAULTS (sizeof(defaults) / sizeof(defaults[0]))

/* An integer that has to be in a range, or else is replaced. */
typedef struct setting_range
{
   const char *key;
   int min;
   int max;
   const char *otherwise;
} setting_range_t;

static const setting_range_t ranges[] = {
   { "tia.vsizeadjust", -5, 5, "0" },
   { "tv.phosblend", 0, 100, "50" },
   { "tv.filter", 0, 5, "0" },
#ifdef GUI_SUPPORT
   { "dev.tv.jitter_sense", JITTER_MIN_SENSITIVITY, JITTER_MAX_SENSITIVITY, JITTER_DEV_SENSE },
   { "dev.tv.jitter_recovery", JITTER_MIN_RECOVERY, JITTER_MAX_RECOVERY, JITTER_DEV_RECOVERY_TIME },
   { "plr.tv.jitter_sense", JITTER_MIN_SENSITIVITY, JITTER_MAX_SENSITIVITY, JITTER_PLR_SENSE },
   { "plr.tv.jitter_recovery", JITTER_MIN_RECOVERY, JITTER_MAX_RECOVERY, JITTER_PLR_RECOVERY_TIME },
#endif
   { "dev.tm.size", 20, 1000, "20" },
   { "plr.tm.size", 20, 1000, "20" },
   { "cursor", 0, 3, "2" },
   { "tsense", 1, 20, "10" },
   { "dcsense", 1, 20, "10" },
   { "ssinterval", 1, INT_MAX, "2" },
   { "ssinterval", 1, 10, "10" },
   { "romviewer", 0, INT_MAX, "0" },
   { "loglevel", LOGGER_MIN, LOGGER_MAX, "1" }
};

/* These are moved to the nearer end of their range instead. */
static const setting_range_t clamped[] = {
   { "joydeadzone", CONTROLLER_MIN_DIGITAL_DEADZONE, CONTROLLER_MAX_DIGITAL_DEADZONE, NULL },
   { "adeadzone", CONTROLLER_MIN_ANALOG_DEADZONE, CONTROLLER_MAX_ANALOG_DEADZONE, NULL },
   { "psense", PADDLES_MIN_ANALOG_SENSE, PADDLES_MAX_ANALOG_SENSE, NULL },
   { "plinear", PADDLES_MIN_ANALOG_LINEARITY, PADDLES_MAX_ANALOG_LINEARITY, NULL },
   { "dejitter.base", PADDLES_MIN_DEJITTER, PADDLES_MAX_DEJITTER, NULL },
   { "dejitter.diff", PADDLES_MIN_DEJITTER, PADDLES_MAX_DEJITTER, NULL },
   { "dsense", PADDLES_MIN_DIGITAL_SENSE, PADDLES_MAX_DIGITAL_SENSE, NULL },
   { "msense", CONTROLLER_MIN_MOUSE_SENSE, CONTROLLER_MAX_MOUSE_SENSE, NULL }
};

/* One of a few words, with a space after each. */
typedef struct setting_choice
{
   const char *key;
   const char *words;
   const char *otherwise;
} setting_choice_t;

static const setting_choice_t choices[] = {
#ifdef DEBUGGER_SUPPORT
   { "dbg.fontsize", "small medium large ", "medium" },
#endif
   { "tv.phosphor", "byrom always autoon auto ", "byrom" },
   { "tv.scanmask", "standard thin pixels aperture mame ", "standard" },
   { "palette", "standard z26 user custom ", "standard" },
   { "launcherfont", "small low_medium medium large large12 large14 large16 ", "medium" }
};

static char *copy_text(const char *text)
{
   const size_t size = strlen(text) + 1;
   char *copy        = (char*)malloc(size);

   if (copy)
      memcpy(copy, text, size);
   return copy;
}

/* Where the setting is, or where it would have to be. */
static size_t find(const settings_t *settings, const char *key, bool *found)
{
   size_t low  = 0;
   size_t high = settings->count;

   while (low < high)
   {
      const size_t middle = (low + high) / 2;
      const int order     = strcmp(key, settings->entries[middle].key);

      if (order == 0)
      {
         *found = true;
         return middle;
      }
      if (order < 0)
         high = middle;
      else
         low = middle + 1;
   }
   *found = false;
   return low;
}

bool settings_init(settings_t *settings)
{
   size_t i;

   memset(settings, 0, sizeof(*settings));
   settings->capacity = NUM_DEFAULTS + 32;
   settings->entries  = (setting_t*)calloc(settings->capacity, sizeof(setting_t));
   if (!settings->entries)
      return false;

   for (i = 0; i < NUM_DEFAULTS; i++)
   {
      settings->entries[i].key       = defaults[i].key;
      settings->entries[i].value     = defaults[i].value;
      settings->entries[i].permanent = defaults[i].permanent;
   }
   settings->count = NUM_DEFAULTS;
   return true;
}

void settings_free(settings_t *settings)
{
   size_t i;

   for (i = 0; i < settings->count; i++)
   {
      if (settings->entries[i].owns_key)
         free((void*)settings->entries[i].key);
      if (settings->entries[i].owns_value)
         free((void*)settings->entries[i].value);
   }
   free(settings->entries);
   memset(settings, 0, sizeof(*settings));
}

/* Make room at 'pos' for a setting that isn't known yet. */
static setting_t *insert(settings_t *settings, size_t pos, const char *key)
{
   setting_t *entry;
   char *name = copy_text(key);

   if (!name)
      return NULL;
   if (settings->count == settings->capacity)
   {
      const size_t capacity = settings->capacity * 2 + 32;
      setting_t *entries    = (setting_t*)realloc(settings->entries,
            capacity * sizeof(setting_t));

      if (!entries)
      {
         free(name);
         return NULL;
      }
      settings->entries  = entries;
      settings->capacity = capacity;
   }

   entry = settings->entries + pos;
   memmove(entry + 1, entry, (settings->count - pos) * sizeof(setting_t));
   settings->count++;

   entry->key        = name;
   entry->value      = "";
   entry->permanent  = false;
   entry->owns_key   = true;
   entry->owns_value = false;
   return entry;
}

static void change(settings_t *settings, const char *key, const char *value, bool store)
{
   bool found;
   char *copy;
   const char *old;
   setting_t *entry;
   const size_t pos = find(settings, key, &found);

   if (found && !strcmp(settings->entries[pos].value, value))
      return;
   if (!(copy = copy_text(value)))
      return;
   if (!(entry = found ? settings->entries + pos : insert(settings, pos, key)))
   {
      free(copy);
      return;
   }

   if (store && entry->permanent && settings->store)
      settings->store->save_setting(settings->store->data, key, copy);

   /* Last, because 'value' may be lent from it */
   old               = entry->owns_value ? entry->value : NULL;
   entry->value      = copy;
   entry->owns_value = true;
   free((void*)old);
}

const char *settings_get(const settings_t *settings, const char *key)
{
   bool found;
   const size_t pos = find(settings, key, &found);

   return found ? settings->entries[pos].value : "";
}

static int int_of(const char *text)
{
   const long value = strtol(text, NULL, 10);

   if (value > INT_MAX)
      return INT_MAX;
   if (value < INT_MIN)
      return INT_MIN;
   return (int)value;
}

#define bool_of(text) (!strcmp(text, "1") || !strcmp(text, "true"))

int settings_get_int(const settings_t *settings, const char *key)
{
   return int_of(settings_get(settings, key));
}

double settings_get_double(const settings_t *settings, const char *key)
{
   return rstrtod(settings_get(settings, key), NULL);
}

bool settings_get_bool(const settings_t *settings, const char *key)
{
   const char *text = settings_get(settings, key);

   return bool_of(text);
}

void settings_set(settings_t *settings, const char *key, const char *value)
{
   change(settings, key, value, true);
}

void settings_set_int(settings_t *settings, const char *key, int value)
{
   char text[SETTINGS_NUMBER_SIZE];

   sprintf(text, "%d", value);
   change(settings, key, text, true);
}

void settings_set_double(settings_t *settings, const char *key, double value)
{
   char text[SETTINGS_NUMBER_SIZE];
   char *comma;

   sprintf(text, "%g", value);
   /* As the C library may write it in some countries */
   if ((comma = strchr(text, ',')))
      *comma = '.';
   change(settings, key, text, true);
}

void settings_put(settings_t *settings, const char *key, const char *value)
{
   change(settings, key, value, false);
}

#define MODE_KEY_SIZE 40

static const char *mode_key(char key[MODE_KEY_SIZE], const settings_t *settings,
                            const char *name)
{
   sprintf(key, "%s%.32s", settings_developer(settings) ? "dev." : "plr.", name);
   return key;
}

const char *settings_mode_get(const settings_t *settings, const char *name)
{
   char key[MODE_KEY_SIZE];

   return settings_get(settings, mode_key(key, settings, name));
}

void settings_mode_set(settings_t *settings, const char *name, const char *value)
{
   char key[MODE_KEY_SIZE];

   change(settings, mode_key(key, settings, name), value, true);
}

int settings_mode_get_int(const settings_t *settings, const char *name)
{
   return int_of(settings_mode_get(settings, name));
}

bool settings_mode_get_bool(const settings_t *settings, const char *name)
{
   const char *text = settings_mode_get(settings, name);

   return bool_of(text);
}

static bool is_choice(const char *words, const char *word)
{
   const size_t length = strlen(word);

   while (*words)
   {
      const size_t size = (size_t)(strchr(words, ' ') - words);

      if (size == length && !memcmp(words, word, size))
         return true;
      words += size + 1;
   }
   return false;
}

/* A letter for each of the six colours, in any order */
static bool are_colors(const char *letters)
{
   const char *color;

   if (strlen(letters) != 6)
      return false;
   for (color = "roygpb"; *color; color++)
      if (!strchr(letters, *color))
         return false;
   return true;
}

/* The rest of the program can rely on the values after this. */
static void validate(settings_t *settings)
{
   unsigned i;

   if (settings_get_double(settings, "speed") <= 0)
      settings_set(settings, "speed", "1.0");
   if (!are_colors(settings_get(settings, "tia.dbgcolors")))
      settings_set(settings, "tia.dbgcolors", "roygpb");

   for (i = 0; i < sizeof(ranges) / sizeof(ranges[0]); i++)
   {
      const int value = settings_get_int(settings, ranges[i].key);

      if (value < ranges[i].min || value > ranges[i].max)
         settings_set(settings, ranges[i].key, ranges[i].otherwise);
   }

   for (i = 0; i < sizeof(clamped) / sizeof(clamped[0]); i++)
   {
      int value = settings_get_int(settings, clamped[i].key);

      if (value < clamped[i].min)
         value = clamped[i].min;
      if (value > clamped[i].max)
         value = clamped[i].max;
      settings_set_int(settings, clamped[i].key, value);
   }

   for (i = 0; i < sizeof(choices) / sizeof(choices[0]); i++)
      if (!is_choice(choices[i].words, settings_get(settings, choices[i].key)))
         settings_set(settings, choices[i].key, choices[i].otherwise);

   for (i = 0; i < 2; i++)
   {
      const char *key = i == 0 ? "dev.tm.uncompressed" : "plr.tm.uncompressed";
      const int size  = settings_get_int(settings, i == 0 ? "dev.tm.size" : "plr.tm.size");
      const int value = settings_get_int(settings, key);

      if (value < 0 || value > size)
         settings_set_int(settings, key, size);
   }

#ifdef SOUND_SUPPORT
   audio_settings_normalize(settings);
#endif
}

void settings_load(settings_t *settings, const store_t *store,
                   const settings_option_t *options, size_t count)
{
   size_t i;

   settings->store = store;
   if (store)
      store->load_settings(store->data, settings);

#if defined(BSPF_MACOS) || defined(DARWIN)
   if (settings_get_int(settings, "settings.version") < 1)
      settings_put(settings, "video", "");
#endif
   if (settings_get_int(settings, "settings.version") < SETTINGS_VERSION)
      settings_set_int(settings, "settings.version", SETTINGS_VERSION);

   for (i = 0; i < count; i++)
      settings_put(settings, options[i].key, options[i].value);

   validate(settings);
}

bool settings_save(const settings_t *settings)
{
   return settings->store &&
      settings->store->save_settings(settings->store->data, settings);
}
