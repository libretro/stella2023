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

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <string/stdstring.h>

#include "properties.h"

/* Anything else is said in capitals */
#define KEEPS_CASE \
   ((1UL << PROP_CART_MD5)  | (1UL << PROP_CART_MANUFACTURER) | \
    (1UL << PROP_CART_MODEL_NO) | (1UL << PROP_CART_NAME) | \
    (1UL << PROP_CART_NOTE) | (1UL << PROP_CART_RARITY) | \
    (1UL << PROP_CART_START_BANK) | (1UL << PROP_CART_HIGHSCORE) | \
    (1UL << PROP_CART_URL) | (1UL << PROP_CONTROLLER_PADDLES_X_CENTER) | \
    (1UL << PROP_CONTROLLER_PADDLES_Y_CENTER) | (1UL << PROP_DISPLAY_VCENTER) | \
    (1UL << PROP_DISPLAY_PP_BLEND) | (1UL << PROP_BEZEL_NAME))

#define is_owned(properties, prop) (((properties)->owned >> (prop)) & 1)

static char default_blend[8] = "0";

static const char *const defaults[PROP_COUNT] = {
   "",            /* Cart.MD5 */
   "",            /* Cart.Manufacturer */
   "",            /* Cart.ModelNo */
   "",            /* Cart.Name */
   "",            /* Cart.Note */
   "",            /* Cart.Rarity */
   "MONO",        /* Cart.Sound */
   "AUTO",        /* Cart.StartBank */
   "AUTO",        /* Cart.Type */
   "",            /* Cart.Highscore */
   "",            /* Cart.Url */
   "B",           /* Console.LeftDiff */
   "B",           /* Console.RightDiff */
   "COLOR",       /* Console.TVType */
   "NO",          /* Console.SwapPorts */
   "AUTO",        /* Controller.Left */
   "AUTO",        /* Controller.Left1 */
   "AUTO",        /* Controller.Left2 */
   "AUTO",        /* Controller.Right */
   "AUTO",        /* Controller.Right1 */
   "AUTO",        /* Controller.Right2 */
   "NO",          /* Controller.SwapPaddles */
   "12",          /* Controller.PaddlesXCenter */
   "12",          /* Controller.PaddlesYCenter */
   "AUTO",        /* Controller.MouseAxis */
   "AUTO",        /* Display.Format */
   "0",           /* Display.VCenter */
   "NO",          /* Display.Phosphor */
   default_blend, /* Display.PPBlend */
   ""             /* Bezel.Name */
};

void properties_set_default_blend(const char *blend)
{
   if (strlen(blend) < sizeof(default_blend))
      strcpy(default_blend, blend);
}

void properties_init(properties_t *properties)
{
   memcpy(properties->value, defaults, sizeof(defaults));
   properties->owned = 0;
}

void properties_free(properties_t *properties)
{
   int i;

   if (!properties->owned)
      return;
   for (i = 0; i < PROP_COUNT; i++)
      if (is_owned(properties, i))
         free((void*)properties->value[i]);
   properties->owned = 0;
}

void properties_clear(properties_t *properties)
{
   properties_free(properties);
   properties_init(properties);
}

/* Takes 'value' over if it is 'owned', and frees the old one. */
static void put(properties_t *properties, enum property prop, const char *value, bool owned)
{
   if (is_owned(properties, prop))
      free((void*)properties->value[prop]);

   properties->value[prop] = value;
   if (owned)
      properties->owned |= (uint32_t)1 << prop;
   else
      properties->owned &= ~((uint32_t)1 << prop);
}

/* A default if there is no memory */
static void put_copy(properties_t *properties, enum property prop, const char *value,
                     size_t length)
{
   char *copy = (char*)malloc(length + 1);

   if (copy)
   {
      memcpy(copy, value, length);
      copy[length] = '\0';
   }
   put(properties, prop, copy ? copy : defaults[prop], copy != NULL);
}

void properties_copy(properties_t *to, const properties_t *from)
{
   int i;

   if (to == from)
      return;
   for (i = 0; i < PROP_COUNT; i++)
   {
      const char *value = from->value[i];

      if (is_owned(from, i))
         put_copy(to, (enum property)i, value, strlen(value));
      else
         put(to, (enum property)i, value, false);
   }
}

bool properties_equal(const properties_t *a, const properties_t *b)
{
   int i;

   for (i = 0; i < PROP_COUNT; i++)
      if (a->value[i] != b->value[i] && strcmp(a->value[i], b->value[i]))
         return false;
   return true;
}

/* What the property becomes when it is set to 'value': that text, one that
   can be lent, or NULL if it needs a copy in capitals. */
static const char *normal_form(enum property prop, const char *value)
{
   if (string_is_equal_noncase(value, "AUTO-DETECT"))
      return "AUTO";

   if (prop == PROP_DISPLAY_PP_BLEND)
   {
      char *end;
      const long blend = strtol(value, &end, 10);

      return end != value && (blend < 0 || blend > 100) ? defaults[prop] : value;
   }

   if (!((KEEPS_CASE >> prop) & 1))
   {
      const char *c;

      if (!strcmp(value, defaults[prop]))
         return defaults[prop];
      for (c = value; *c; c++)
         if (*c >= 'a' && *c <= 'z')
            return NULL;
   }
   return value;
}

void properties_set(properties_t *properties, enum property prop, const char *value)
{
   const char *normal = normal_form(prop, value);

   if (normal && normal != value)
      put(properties, prop, normal, false);
   else
   {
      put_copy(properties, prop, value, strlen(value));
      if (!normal && is_owned(properties, prop))
      {
         char *c;

         for (c = (char*)properties->value[prop]; *c; c++)
            if (*c >= 'a' && *c <= 'z')
               *c -= 'a' - 'A';
      }
   }
}

/* The built-in values outlive everything, so they are lent. */
static void set_built_in(properties_t *properties, const char *entry)
{
   const char *field = entry + strlen(entry) + 1;

   properties_clear(properties);
   properties->value[PROP_CART_MD5] = entry;

   while (*field)
   {
      const enum property prop = (enum property)(*field - 'a');
      const char *value        = field + 1;
      const char *normal       = normal_form(prop, value);

      if (normal)
         put(properties, prop, normal, false);
      else
         properties_set(properties, prop, value);
      field = value + strlen(value) + 1;
   }
}

void properties_set_init(properties_set_t *set)
{
   memset(set, 0, sizeof(*set));
}

void properties_set_free(properties_set_t *set)
{
   size_t i;

   for (i = 0; i < set->count; i++)
      properties_free(&set->temporary[i]);
   free(set->temporary);
   memset(set, 0, sizeof(*set));
}

static properties_t *find_temporary(const properties_set_t *set, const char *md5)
{
   size_t i;

   for (i = 0; i < set->count; i++)
      if (!strcmp(properties_get(&set->temporary[i], PROP_CART_MD5), md5))
         return &set->temporary[i];
   return NULL;
}

/* As strcmp(), with an MD5 in capitals the same as in small letters */
static int compare_md5(const char *md5, const char *entry)
{
   for (;; md5++, entry++)
   {
      const char c = *md5 >= 'A' && *md5 <= 'Z' ? *md5 + ('a' - 'A') : *md5;

      if (c != *entry)
         return (unsigned char)c < (unsigned char)*entry ? -1 : 1;
      if (!c)
         return 0;
   }
}

bool properties_set_find(const properties_set_t *set, const char *md5,
                         properties_t *properties, bool only_built_in)
{
   unsigned low  = 0;
   unsigned high = def_props_count;

   properties_clear(properties);

   if (!only_built_in)
   {
      const properties_t *temporary = find_temporary(set, md5);

      if (temporary)
      {
         properties_copy(properties, temporary);
         return true;
      }
   }

   while (low < high)
   {
      const unsigned middle = (low + high) / 2;
      const int order       = compare_md5(md5, def_props[middle]);

      if (order == 0)
      {
         set_built_in(properties, def_props[middle]);
         return true;
      }
      if (order < 0)
         high = middle;
      else
         low = middle + 1;
   }
   return false;
}

void properties_set_insert(properties_set_t *set, const properties_t *properties)
{
   bool known;
   properties_t old;
   properties_t *temporary;
   const char *md5 = properties_get(properties, PROP_CART_MD5);

   if (!md5[0])
      return;

   /* There is no need to have it twice */
   properties_init(&old);
   known = properties_set_find(set, md5, &old, false) && properties_equal(&old, properties);
   if (!known && properties_set_find(set, md5, &old, true) && properties_equal(&old, properties))
   {
      if ((temporary = find_temporary(set, md5)))
      {
         properties_free(temporary);
         *temporary = set->temporary[--set->count];
      }
      known = true;
   }
   properties_free(&old);
   if (known)
      return;

   temporary = find_temporary(set, md5);
   if (!temporary)
   {
      if (set->count == set->capacity)
      {
         const size_t capacity = set->capacity ? set->capacity * 2 : 4;
         properties_t *list    = (properties_t*)realloc(set->temporary,
               capacity * sizeof(properties_t));

         if (!list)
            return;
         set->temporary = list;
         set->capacity  = capacity;
      }
      temporary = &set->temporary[set->count++];
      properties_init(temporary);
   }
   properties_copy(temporary, properties);
}

