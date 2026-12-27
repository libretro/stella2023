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

#ifndef SETTINGS_H
#define SETTINGS_H

#include <stddef.h>
#include <string.h>
#include <boolean.h>

#include <retro_common_api.h>

RETRO_BEGIN_DECLS

/**
  All options. Those with a default are always there, any other one comes into
  being when it is set.

  Every value is a text. What settings_get() gives is lent until the same
  setting is set again.
*/
typedef struct setting
{
   const char *key;
   const char *value;
   bool owns_key;
   bool owns_value;
} setting_t;

typedef struct settings
{
   setting_t *entries;     /* sorted by key */
   size_t count;
   size_t capacity;
} settings_t;

/* Enough for any number, with its terminator */
#define SETTINGS_NUMBER_SIZE    32

/* All settings at their defaults; false when out of memory. */
bool settings_init(settings_t *settings);
void settings_free(settings_t *settings);

/* Empty if there is no such setting. */
const char *settings_get(const settings_t *settings, const char *key);
int settings_get_int(const settings_t *settings, const char *key);
double settings_get_double(const settings_t *settings, const char *key);
bool settings_get_bool(const settings_t *settings, const char *key);

/* 'value' is copied. */
void settings_set(settings_t *settings, const char *key, const char *value);
void settings_set_int(settings_t *settings, const char *key, int value);

/* The developer has his own set of some settings, the player has another. These
   use 'name' in the one that is active, as "dev.<name>" or "plr.<name>". */
const char *settings_mode_get(const settings_t *settings, const char *name);
int settings_mode_get_int(const settings_t *settings, const char *name);
bool settings_mode_get_bool(const settings_t *settings, const char *name);

#define settings_developer(settings) settings_get_bool(settings, "dev.settings")
#define settings_is_7800(settings) \
   (!strcmp(settings_mode_get(settings, "console"), "7800"))

RETRO_END_DECLS

#endif /* SETTINGS_H */
