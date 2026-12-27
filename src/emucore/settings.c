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

#include "settings.h"

#define JITTER_ENABLED           "false"
#define JITTER_PLR_SENSE         "1"
#define JITTER_DEV_SENSE         "1"
#define JITTER_PLR_RECOVERY_TIME "1"
#define JITTER_DEV_RECOVERY_TIME "1"

typedef struct default_setting
{
   const char *key;
   const char *value;
} default_setting_t;

/* Sorted by key, as strcmp() does. */
static const default_setting_t defaults[] = {
   { "adeadzone", "0" },
   { "audio.buffer_size", "3" },
   { "audio.dpc_pitch", "20000" },
   { "audio.fragment_size", "512" },
   { "audio.headroom", "2" },
   { "audio.preset", "3" },
   { "audio.sample_rate", "44100" },
   { "audio.stereo", "0" },
   { "autofire", "0" },
   { "autofirerate", "0" },
   { "avoxport", "" },
   { "dcsense", "10" },
   { "dejitter.base", "0" },
   { "dejitter.diff", "0" },
   { "detectntsc50", "false" },
   { "detectpal60", "false" },
   { "dev.bankrandom", "true" },
   { "dev.colorloss", "true" },
   { "dev.console", "2600" },
   { "dev.cpurandom", "SAXYP" },
   { "dev.debugcolors", "false" },
   { "dev.hsrandom", "true" },
   { "dev.ramrandom", "true" },
   { "dev.settings", "false" },
   { "dev.thumb.trapfatal", "true" },
   { "dev.tia.blinvphase", "true" },
   { "dev.tia.delaybkcolor", "true" },
   { "dev.tia.delayblswap", "true" },
   { "dev.tia.delaypfbits", "true" },
   { "dev.tia.delaypfcolor", "true" },
   { "dev.tia.delayplswap", "true" },
   { "dev.tia.msinvphase", "true" },
   { "dev.tia.pfscoreglitch", "true" },
   { "dev.tia.plinvphase", "true" },
   { "dev.tia.type", "standard" },
   { "dev.tiadriven", "true" },
   { "dev.tiarandom", "true" },
   { "dev.tv.jitter", JITTER_ENABLED },
   { "dev.tv.jitter_recovery", JITTER_DEV_RECOVERY_TIME },
   { "dev.tv.jitter_sense", JITTER_DEV_SENSE },
   { "dsense", "10" },
   { "fastscbios", "true" },
   { "joydeadzone", "13" },
   { "msense", "10" },
   { "pal.blue_scale", "0.0" },
   { "pal.blue_shift", "0.0" },
   { "pal.brightness", "0.0" },
   { "pal.contrast", "0.0" },
   { "pal.gamma", "0.0" },
   { "pal.green_scale", "0.0" },
   { "pal.green_shift", "0.0" },
   { "pal.hue", "0.0" },
   { "pal.phase_ntsc", "26.2" },
   { "pal.phase_pal", "31.3" },
   { "pal.red_scale", "0.0" },
   { "pal.red_shift", "0.0" },
   { "pal.saturation", "0.0" },
   { "plinear", "100" },
   { "plr.bankrandom", "false" },
   { "plr.colorloss", "false" },
   { "plr.console", "2600" },
   { "plr.cpurandom", "AXYP" },
   { "plr.debugcolors", "false" },
   { "plr.ramrandom", "true" },
   { "plr.tiarandom", "false" },
   { "plr.tv.jitter", JITTER_ENABLED },
   { "plr.tv.jitter_recovery", JITTER_PLR_RECOVERY_TIME },
   { "plr.tv.jitter_sense", JITTER_PLR_SENSE },
   { "plusroms.fixedid", "" },
   { "plusroms.id", "" },
   { "plusroms.nick", "" },
   { "psense", "20" },
   { "romloadcount", "0" },
   { "speed", "1.0" },
   { "tia.dbgcolors", "roygpb" },
   { "tia.vsizeadjust", "0" },
   { "tsense", "10" },
   { "turbo", "0" },
   { "tv.phosblend", "50" },
   { "tv.phosphor", "byrom" },
   { "usemouse", "analog" }
};

#define NUM_DEFAULTS (sizeof(defaults) / sizeof(defaults[0]))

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
      settings->entries[i].key   = defaults[i].key;
      settings->entries[i].value = defaults[i].value;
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
   entry->owns_key   = true;
   entry->owns_value = false;
   return entry;
}

void settings_set(settings_t *settings, const char *key, const char *value)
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

void settings_set_int(settings_t *settings, const char *key, int value)
{
   char text[SETTINGS_NUMBER_SIZE];

   sprintf(text, "%d", value);
   settings_set(settings, key, text);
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

int settings_mode_get_int(const settings_t *settings, const char *name)
{
   return int_of(settings_mode_get(settings, name));
}

bool settings_mode_get_bool(const settings_t *settings, const char *name)
{
   const char *text = settings_mode_get(settings, name);

   return bool_of(text);
}

