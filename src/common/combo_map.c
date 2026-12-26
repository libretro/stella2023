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

#include <stdlib.h>
#include <string.h>

#include "combo_map.h"
#include "events.h"
#include "input_map.h"
#include "json_text.h"
#include "logger.h"

/* The number of combos, and then all of their events */
static void load_old(combo_map_t *combos, const char *text)
{
   int i, j;
   int number      = 0;
   const char *end = text + strlen(text);

   if (!input_read_number(&text, end, " :,", &number) || number != COMBO_COUNT)
      return;
   for (i = 0; i < COMBO_COUNT; i++)
   {
      int count = 0;

      for (j = 0; j < COMBO_MAX_EVENTS; j++)
         if (!input_read_number(&text, end, " :,", &number))
            return;
         else if (number > EVENT_NoType && number < EVENT_LAST_TYPE)
            combos->events[i][count++] = (uint16_t)number;
   }
}

static bool load(combo_map_t *combos, const rjson_span_t *mapping)
{
   struct json_walk walk, list;
   rjson_span_t combo, value;

   json_walk_start(&walk, mapping);
   while (json_walk_next(&walk, NULL, &combo))
   {
      /* Unlike in the other mappings, events are numbers here */
      int32_t event;
      int index;
      int count = 0;

      if (!json_find(&combo, "combo", &value) || !json_get_int(&value, &event) ||
            event < EVENT_Combo1 || event > EVENT_Combo16 || !json_find(&combo, "events", &value))
         return false;
      index = event - EVENT_Combo1;

      json_walk_start(&list, &value);
      while (count < COMBO_MAX_EVENTS && json_walk_next(&list, NULL, &value))
      {
         if (!json_get_int(&value, &event) || event < EVENT_NoType || event >= EVENT_LAST_TYPE)
            return false;
         combos->events[index][count++] = (uint16_t)event;
      }
   }
   return true;
}

void combo_map_load(combo_map_t *combos, settings_t *settings)
{
   rjson_span_t mapping;
   const char *text = settings_get(settings, "combomap");

   memset(combos, 0, sizeof(*combos));

   /* Otherwise the numbers mean something else */
   if (settings_get_int(settings, "event_ver") == EVENT_LIST_VERSION)
   {
      if (!json_read(text, strlen(text), &mapping))
      {
         logger_info("converting legacy combo mapping");
         load_old(combos, text);
      }
      else if (!load(combos, &mapping))
      {
         logger_error("ignoring bad combo mapping");
         memset(combos, 0, sizeof(*combos));
      }
   }
   combo_map_save(combos, settings);
}

void combo_map_save(const combo_map_t *combos, settings_t *settings)
{
   int i, j;
   struct json_writer out;
   json_buffer_t buffer;

   memset(&buffer, 0, sizeof(buffer));
   if (!json_write_start(&out, json_buffer_write, &buffer, 2))
      return;

   json_write_open(&out, '[');
   for (i = 0; i < COMBO_COUNT; i++)
   {
      bool found = false;

      for (j = 0; j < COMBO_MAX_EVENTS; j++)
      {
         if (combos->events[i][j] == EVENT_NoType)
            continue;
         if (!found)
         {
            json_write_open(&out, '{');
            json_write_name(&out, "combo", 5);
            json_write_int(&out, EVENT_Combo1 + i);
            json_write_name(&out, "events", 6);
            json_write_open(&out, '[');
            found = true;
         }
         json_write_int(&out, combos->events[i][j]);
      }
      if (found)
      {
         json_write_close(&out, ']');
         json_write_close(&out, '}');
      }
   }
   json_write_close(&out, ']');

   if (json_write_finish(&out) && buffer.text)
      settings_set(settings, "combomap", buffer.text);
   free(buffer.text);
}
