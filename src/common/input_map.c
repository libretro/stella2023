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
#include <stdlib.h>
#include <string.h>

#include "events.h"
#include "input_map.h"
#include "stella_keys.h"

/* ---------------------------------------------------------------------- */
/* The list                                                               */
/* ---------------------------------------------------------------------- */

void input_map_free(input_map_t *map)
{
   free(map->list);
   memset(map, 0, sizeof(*map));
}

/* The first one that doesn't come before 'id'. Which half it is in can't be
   predicted, so that this doesn't branch. */
static int lower_bound(const input_map_t *map, uint32_t id)
{
   const input_mapping_t *first = map->list;
   int count                    = map->count;

   if (!count)
      return 0;
   while (count > 1)
   {
      const int half = count >> 1;

      first += first[half - 1].id < id ? half : 0;
      count -= half;
   }
   return (int)(first - map->list) + (first->id < id);
}

int input_map_start(const input_map_t *map, int mode)
{
   return lower_bound(map, (uint32_t)mode << 28);
}

/* Each one that is needed has to be there on a common side, and there may be
   no others. */
#define ANY_SIDE(modifiers) \
   (((modifiers) | (modifiers) >> 1) & (KBDM_LSHIFT | KBDM_LCTRL | KBDM_LALT | KBDM_LGUI))
#define same_modifiers(a, b) (ANY_SIDE((a) | (b)) == ANY_SIDE((a) & (b)))

const input_mapping_t *input_map_find(const input_map_t *map, uint32_t id, int modifiers)
{
   int i;

   for (i = lower_bound(map, id); i < map->count && map->list[i].id == id; i++)
      if (same_modifiers(map->list[i].modifiers, modifiers))
         return map->list + i;
   return NULL;
}

const input_mapping_t *input_map_find_best(const input_map_t *map, uint32_t id, int modifiers)
{
   int i;
   const int start             = lower_bound(map, id);
   const input_mapping_t *list = map->list;

   for (i = start; i < map->count && list[i].id == id; i++)
      if (same_modifiers(list[i].modifiers, modifiers))
         return list + i;
   /* That without any is the first one */
   return start < map->count && list[start].id == id && !list[start].modifiers ? list + start : NULL;
}

void input_map_add(input_map_t *map, uint32_t id, int modifiers, int event)
{
   int i;
   input_mapping_t *mapping = (input_mapping_t*)input_map_find(map, id, modifiers);

   if (mapping)
   {
      mapping->event = (uint16_t)event;
      return;
   }

   if (map->count == map->capacity)
   {
      const int capacity    = map->capacity ? map->capacity * 2 : 64;
      input_mapping_t *list = (input_mapping_t*)realloc(map->list,
            (size_t)capacity * sizeof(*list));

      if (!list)
         return;
      map->list     = list;
      map->capacity = capacity;
   }

   for (i = lower_bound(map, id); i < map->count && map->list[i].id == id &&
         map->list[i].modifiers < modifiers; i++) { }
   mapping = map->list + i;
   memmove(mapping + 1, mapping, (size_t)(map->count - i) * sizeof(*mapping));
   mapping->id        = id;
   mapping->modifiers = (uint16_t)modifiers;
   mapping->event     = (uint16_t)event;
   map->count++;
}

static void remove_range(input_map_t *map, int first, int last)
{
   memmove(map->list + first, map->list + last,
         (size_t)(map->count - last) * sizeof(*map->list));
   map->count -= last - first;
}

void input_map_erase(input_map_t *map, uint32_t id, int modifiers)
{
   const input_mapping_t *mapping = input_map_find(map, id, modifiers);

   if (mapping)
      remove_range(map, (int)(mapping - map->list), (int)(mapping - map->list) + 1);
}

void input_map_erase_mode(input_map_t *map, int mode)
{
   const int first = input_map_start(map, mode);
   const int last  = input_map_start(map, mode + 1);

   if (first != last)
      remove_range(map, first, last);
}

void input_map_erase_event(input_map_t *map, int event, int mode)
{
   int i;
   int kept       = input_map_start(map, mode);
   const int last = input_map_start(map, mode + 1);

   for (i = kept; i < last; i++)
      if (map->list[i].event != event)
         map->list[kept++] = map->list[i];
   if (kept != last)
      remove_range(map, kept, last);
}

bool input_map_has_event(const input_map_t *map, int event, int mode)
{
   int i;
   const int last = input_map_start(map, mode + 1);

   for (i = input_map_start(map, mode); i < last; i++)
      if (map->list[i].event == event)
         return true;
   return false;
}

/* ---------------------------------------------------------------------- */
/* The controllers                                                        */
/* ---------------------------------------------------------------------- */

/* Which of them an event is for: those of a QuadTari are the second ones. */
enum { LEFT, RIGHT, SECOND_LEFT, SECOND_RIGHT };

static const struct
{
   uint16_t first;
   uint16_t last;
   uint8_t mode;
   uint8_t controller;
} controller_events[] = {
   { EVENT_LeftJoystickUp,      EVENT_LeftJoystickFire9,    EVENT_MODE_JOYSTICK, LEFT },
   { EVENT_RightJoystickUp,     EVENT_RightJoystickFire9,   EVENT_MODE_JOYSTICK, RIGHT },
   { EVENT_LeftPaddleADecrease, EVENT_LeftPaddleBFire,      EVENT_MODE_PADDLES,  LEFT },
   { EVENT_RightPaddleADecrease, EVENT_RightPaddleBFire,    EVENT_MODE_PADDLES,  RIGHT },
   { EVENT_LeftKeyboard1,       EVENT_LeftKeyboardPound,    EVENT_MODE_KEYBOARD, LEFT },
   { EVENT_RightKeyboard1,      EVENT_RightKeyboardPound,   EVENT_MODE_KEYBOARD, RIGHT },
   { EVENT_LeftDrivingCCW,      EVENT_LeftDrivingAnalog,    EVENT_MODE_DRIVING,  LEFT },
   { EVENT_RightDrivingCCW,     EVENT_RightDrivingAnalog,   EVENT_MODE_DRIVING,  RIGHT },
   { EVENT_QTJoystickThreeUp,   EVENT_QTJoystickThreeFire,  EVENT_MODE_JOYSTICK, SECOND_LEFT },
   { EVENT_QTJoystickFourUp,    EVENT_QTJoystickFourFire,   EVENT_MODE_JOYSTICK, SECOND_RIGHT },
   { EVENT_QTPaddle3AFire,      EVENT_QTPaddle3BFire,       EVENT_MODE_PADDLES,  SECOND_LEFT },
   { EVENT_QTPaddle4AFire,      EVENT_QTPaddle4BFire,       EVENT_MODE_PADDLES,  SECOND_RIGHT }
};

#define NUM_CONTROLLER_EVENTS (int)(sizeof(controller_events) / sizeof(controller_events[0]))

bool event_is_analog(int event)
{
   switch (event)
   {
      case EVENT_LeftPaddleAAnalog:
      case EVENT_LeftPaddleBAnalog:
      case EVENT_RightPaddleAAnalog:
      case EVENT_RightPaddleBAnalog:
      case EVENT_LeftDrivingAnalog:
      case EVENT_RightDrivingAnalog:
         return true;
   }
   return false;
}

static int find_controller(int event)
{
   int i;

   for (i = 0; i < NUM_CONTROLLER_EVENTS; i++)
      if (event >= controller_events[i].first && event <= controller_events[i].last)
         return i;
   return -1;
}

int event_get_mode(int event, int mode)
{
   int i;

   if (mode != EVENT_MODE_EMULATION)
      return mode;
   i = find_controller(event);
   return i < 0 ? EVENT_MODE_COMMON : controller_events[i].mode;
}

static uint8_t get_mode(enum controller_type type)
{
   switch (type)
   {
      case CONTROLLER_KEYBOARD:
      case CONTROLLER_KID_VID:
         return EVENT_MODE_KEYBOARD;

      case CONTROLLER_PADDLES:
      case CONTROLLER_PADDLES_IAXDR:
      case CONTROLLER_PADDLES_IAXIS:
         return EVENT_MODE_PADDLES;

      case CONTROLLER_COMPUMATE:
         return EVENT_MODE_COMPUMATE;

      case CONTROLLER_DRIVING:
         return EVENT_MODE_DRIVING;

      default:
         /* let's use joystick then */
         return EVENT_MODE_JOYSTICK;
   }
}

void input_controllers_define(input_controllers_t *controllers, enum controller_type type,
      enum controller_jack jack, enum controller_type first, enum controller_type second)
{
   const int side = jack == CONTROLLER_JACK_LEFT ? 0 : 1;

   if (type == CONTROLLER_QUAD_TARI)
   {
      controllers->modes[side]        = get_mode(first);
      controllers->second_modes[side] = get_mode(second);
   }
   else
   {
      controllers->modes[side]        = get_mode(type);
      controllers->second_modes[side] = EVENT_MODE_EMULATION;
   }
}

/* Copy those with events of a range, or those that are for no controller */
static void copy_events(input_map_t *map, int mode, int first, int last, bool is_common)
{
   int i;

   for (i = input_map_start(map, mode); i < map->count && INPUT_MODE(map->list[i].id) == mode; i++)
   {
      const input_mapping_t mapping = map->list[i];
      const int count               = map->count;

      if (is_common ? find_controller(mapping.event) >= 0 :
            mapping.event < first || mapping.event > last)
         continue;
      input_map_add(map, (mapping.id & 0x0fffffff) | (uint32_t)EVENT_MODE_EMULATION << 28,
            mapping.modifiers, mapping.event);
      /* Those of the emulation come first */
      i += map->count - count;
   }
}

static void copy_controller(input_map_t *map, int mode, int controller)
{
   int i;

   for (i = 0; i < NUM_CONTROLLER_EVENTS; i++)
      if (controller_events[i].mode == mode && controller_events[i].controller == controller)
         copy_events(map, mode, controller_events[i].first, controller_events[i].last, false);
}

void input_controllers_enable(const input_controllers_t *controllers, input_map_t *map,
      bool is_keyboard)
{
   int side;

   input_map_erase_mode(map, EVENT_MODE_EMULATION);
   copy_events(map, EVENT_MODE_COMMON, 0, 0, true);

   /* In increasing priority order, so that in case of mapping clashes the
      higher priority controller has preference: the left one */
   for (side = 1; side >= 0; side--)
   {
      const int mode = controllers->second_modes[side];

      if (mode != EVENT_MODE_EMULATION)
         copy_controller(map, mode == EVENT_MODE_PADDLES ? mode : EVENT_MODE_JOYSTICK,
               side ? SECOND_RIGHT : SECOND_LEFT);
   }
   for (side = 1; side >= 0; side--)
   {
      const int mode = controllers->modes[side];

      if (mode == EVENT_MODE_COMPUMATE && is_keyboard)
      {
         /* It uses both ports */
         if (side == 0)
            copy_events(map, mode, EVENT_CompuMateFunc, EVENT_CompuMateSlash, false);
      }
      else
         copy_controller(map, mode == EVENT_MODE_PADDLES || mode == EVENT_MODE_KEYBOARD ||
               mode == EVENT_MODE_DRIVING ? mode : EVENT_MODE_JOYSTICK, side ? RIGHT : LEFT);
   }
}

/* ---------------------------------------------------------------------- */

bool input_read_number(const char **text, const char *end, const char *delimiters, int *number)
{
   const char *p = *text;
   bool negative = false;
   int n         = 0;

   while (p < end && *p && strchr(delimiters, *p))
      p++;
   if (p < end && (*p == '-' || *p == '+'))
      negative = *p++ == '-';
   if (p >= end || *p < '0' || *p > '9')
      return false;
   for (; p < end && *p >= '0' && *p <= '9'; p++)
      n = n > (INT_MAX - 9) / 10 ? INT_MAX : n * 10 + (*p - '0');

   *text   = p;
   *number = negative ? -n : n;
   return true;
}
