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

#ifndef PROPERTIES_H
#define PROPERTIES_H

#include <stddef.h>
#include <stdint.h>
#include <boolean.h>

#include <retro_common_api.h>

#include "store.h"

RETRO_BEGIN_DECLS

/* In the order of def_props.c, which refers to them by number. */
enum property
{
   PROP_CART_MD5 = 0,
   PROP_CART_MANUFACTURER,
   PROP_CART_MODEL_NO,
   PROP_CART_NAME,
   PROP_CART_NOTE,
   PROP_CART_RARITY,
   PROP_CART_SOUND,
   PROP_CART_START_BANK,
   PROP_CART_TYPE,
   PROP_CART_HIGHSCORE,
   PROP_CART_URL,
   PROP_CONSOLE_LEFT_DIFF,
   PROP_CONSOLE_RIGHT_DIFF,
   PROP_CONSOLE_TV_TYPE,
   PROP_CONSOLE_SWAP_PORTS,
   PROP_CONTROLLER_LEFT,
   PROP_CONTROLLER_LEFT1,
   PROP_CONTROLLER_LEFT2,
   PROP_CONTROLLER_RIGHT,
   PROP_CONTROLLER_RIGHT1,
   PROP_CONTROLLER_RIGHT2,
   PROP_CONTROLLER_SWAP_PADDLES,
   PROP_CONTROLLER_PADDLES_X_CENTER,
   PROP_CONTROLLER_PADDLES_Y_CENTER,
   PROP_CONTROLLER_MOUSE_AXIS,
   PROP_DISPLAY_FORMAT,
   PROP_DISPLAY_VCENTER,
   PROP_DISPLAY_PHOSPHOR,
   PROP_DISPLAY_PP_BLEND,
   PROP_BEZEL_NAME,
   PROP_COUNT
};

/**
  What is known about a ROM. The values are texts, and most of them are lent
  by the built-in table or the list of defaults.
*/
typedef struct properties
{
   const char *value[PROP_COUNT];
   uint32_t owned;                  /* a bit for each value of our own */
} properties_t;

/* Everything at its default. There is nothing to free yet. */
void properties_init(properties_t *properties);
void properties_free(properties_t *properties);
/* Free the values, and be at the defaults again. */
void properties_clear(properties_t *properties);
void properties_copy(properties_t *to, const properties_t *from);
bool properties_equal(const properties_t *a, const properties_t *b);

#define properties_get(properties, prop) ((properties)->value[prop])
/* 'value' is copied. */
void properties_set(properties_t *properties, enum property prop, const char *value);
void properties_reset(properties_t *properties, enum property prop);

const char *property_name(enum property prop);
const char *property_default(enum property prop);
/* PROP_COUNT if there is no such property. */
enum property property_from_name(const char *name);

/* What a ROM without a phosphor blend of its own gets. Has to be set before
   any properties are in use. */
void properties_set_default_blend(const char *blend);

/**
  Read the first entry of a properties file, up to the empty name behind it,
  and move 'text' there. False if there wasn't anything.
*/
bool properties_read(properties_t *properties, const char **text, const char *end);
/* The entry for such a file, to be freed; NULL if all is at the defaults. */
char *properties_write(const properties_t *properties);

/**
  All ROMs: those of the store, those only known for the moment, and the
  built-in ones, in this order.
*/
typedef struct properties_set
{
   const store_t *store;
   properties_t *temporary;
   size_t count;
   size_t capacity;
} properties_set_t;

void properties_set_init(properties_set_t *set);
void properties_set_free(properties_set_t *set);

/* The defaults if the ROM isn't known, which returns false. */
bool properties_set_find(const properties_set_t *set, const char *md5,
                         properties_t *properties, bool only_built_in);
/* Replaces what there was for this ROM; 'save' is for the store. */
void properties_set_insert(properties_set_t *set, const properties_t *properties, bool save);
#ifndef __LIB_RETRO__
/* List the built-in ROMs on the standard output. */
void properties_set_print(void);
#endif

/* An entry is the MD5, and then for each property that isn't at its default
   a letter ('a' for the first one) with the value behind it. Each of these
   ends with a zero, and there is another one at the end. */
extern const char *const def_props[];
extern const unsigned def_props_count;

RETRO_END_DECLS

#endif /* PROPERTIES_H */
