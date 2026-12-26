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

#include <compat/strcasestr.h>
#include <compat/strl.h>
#include <string/stdstring.h>

#include "input_names.h"
#include "joystick_input.h"
#include "json_text.h"
#include "logger.h"

#define ARRAY_LENGTH(a) ((int)(sizeof(a) / sizeof((a)[0])))

enum { JOY_X, JOY_Y, JOY_Z, JOY_A3 };

typedef struct joy_default
{
   uint16_t event;
   int8_t button;
   int8_t axis;
   int8_t dir;
   int8_t hat;
   int8_t hat_dir;
} joy_default_t;

/* ---------------------------------------------------------------------- */
/* The defaults                                                           */
/* ---------------------------------------------------------------------- */

/* There is only one event on an axis: either an analog one or digital ones. */

static const joy_default_t common_controls[] = {
   /* valid for all joysticks */
   /* Note: buttons 0..2 are used by controllers! */
#if defined(RETRON77)
   { EVENT_CmdMenuMode,               3, JOY_NONE, JOY_DIR_NONE, JOY_NONE, JOY_HAT_CENTER },   /* Button "Y" / "4" */
   { EVENT_ExitMode,                  4, JOY_NONE, JOY_DIR_NONE, JOY_NONE, JOY_HAT_CENTER },   /* Left Shoulder Button */
   { EVENT_OptionsMenuMode,           5, JOY_NONE, JOY_DIR_NONE, JOY_NONE, JOY_HAT_CENTER },   /* Right Shoulder Button */
   { EVENT_RewindPause,               7, JOY_NONE, JOY_DIR_NONE, JOY_NONE, JOY_HAT_CENTER },   /* Right Trigger Button */
   { EVENT_ConsoleSelect,             8, JOY_NONE, JOY_DIR_NONE, JOY_NONE, JOY_HAT_CENTER },   /* Button "Select" */
   { EVENT_ConsoleReset,              9, JOY_NONE, JOY_DIR_NONE, JOY_NONE, JOY_HAT_CENTER },   /* Button "Start" */
#else
   { EVENT_ConsoleSelect,             8, JOY_NONE, JOY_DIR_NONE, JOY_NONE, JOY_HAT_CENTER },   /* Button "Select" */
   { EVENT_ConsoleReset,              9, JOY_NONE, JOY_DIR_NONE, JOY_NONE, JOY_HAT_CENTER },   /* Button "Start" */
   { EVENT_ConsoleColorToggle,        3, JOY_NONE, JOY_DIR_NONE, JOY_NONE, JOY_HAT_CENTER },   /* Button "Y" / "4" */
   { EVENT_ConsoleLeftDiffToggle,     4, JOY_NONE, JOY_DIR_NONE, JOY_NONE, JOY_HAT_CENTER },   /* Left Shoulder Button */
   { EVENT_ConsoleRightDiffToggle,    5, JOY_NONE, JOY_DIR_NONE, JOY_NONE, JOY_HAT_CENTER },   /* Right Shoulder Button */
   { EVENT_CmdMenuMode,               6, JOY_NONE, JOY_DIR_NONE, JOY_NONE, JOY_HAT_CENTER },   /* Left Trigger Button */
   { EVENT_OptionsMenuMode,           7, JOY_NONE, JOY_DIR_NONE, JOY_NONE, JOY_HAT_CENTER },   /* Right Trigger Button */
#endif
};

static const joy_default_t menu_controls[] = {
   /* valid for all joysticks */
   { EVENT_UISelect,                  0, JOY_NONE, JOY_DIR_NONE, JOY_NONE, JOY_HAT_CENTER },
   { EVENT_UIOK,                      1, JOY_NONE, JOY_DIR_NONE, JOY_NONE, JOY_HAT_CENTER },
   { EVENT_UITabNext,                 2, JOY_NONE, JOY_DIR_NONE, JOY_NONE, JOY_HAT_CENTER },
   { EVENT_UITabPrev,                 3, JOY_NONE, JOY_DIR_NONE, JOY_NONE, JOY_HAT_CENTER },
   { EVENT_UICancel,                  5, JOY_NONE, JOY_DIR_NONE, JOY_NONE, JOY_HAT_CENTER },

   { EVENT_UINavPrev,                 JOY_NONE, JOY_X, JOY_DIR_NEG, JOY_NONE, JOY_HAT_CENTER },
   { EVENT_UITabPrev,                 0, JOY_X, JOY_DIR_NEG, JOY_NONE, JOY_HAT_CENTER },
   { EVENT_UINavNext,                 JOY_NONE, JOY_X, JOY_DIR_POS, JOY_NONE, JOY_HAT_CENTER },
   { EVENT_UITabNext,                 0, JOY_X, JOY_DIR_POS, JOY_NONE, JOY_HAT_CENTER },
   { EVENT_UIUp,                      JOY_NONE, JOY_Y, JOY_DIR_NEG, JOY_NONE, JOY_HAT_CENTER },
   { EVENT_UIOK,                      0, JOY_Y, JOY_DIR_NEG, JOY_NONE, JOY_HAT_CENTER },
   { EVENT_UIDown,                    JOY_NONE, JOY_Y, JOY_DIR_POS, JOY_NONE, JOY_HAT_CENTER },
   { EVENT_UICancel,                  0, JOY_Y, JOY_DIR_POS, JOY_NONE, JOY_HAT_CENTER },

   { EVENT_UINavPrev,                 JOY_NONE, JOY_NONE, JOY_DIR_NONE, 0, JOY_HAT_LEFT },
   { EVENT_UINavNext,                 JOY_NONE, JOY_NONE, JOY_DIR_NONE, 0, JOY_HAT_RIGHT },
   { EVENT_UIUp,                      JOY_NONE, JOY_NONE, JOY_DIR_NONE, 0, JOY_HAT_UP },
   { EVENT_UIDown,                    JOY_NONE, JOY_NONE, JOY_DIR_NONE, 0, JOY_HAT_DOWN },
};

static const joy_default_t left_joystick[] = {
   /* Left joystick (assume buttons zero..two) */
   { EVENT_LeftJoystickFire,          0, JOY_NONE, JOY_DIR_NONE, JOY_NONE, JOY_HAT_CENTER },
   { EVENT_LeftJoystickFire5,         1, JOY_NONE, JOY_DIR_NONE, JOY_NONE, JOY_HAT_CENTER },
   { EVENT_LeftJoystickFire9,         2, JOY_NONE, JOY_DIR_NONE, JOY_NONE, JOY_HAT_CENTER },
   /* Left joystick left/right directions */
   { EVENT_LeftJoystickLeft,          JOY_NONE, JOY_X, JOY_DIR_NEG, JOY_NONE, JOY_HAT_CENTER },
   { EVENT_LeftJoystickRight,         JOY_NONE, JOY_X, JOY_DIR_POS, JOY_NONE, JOY_HAT_CENTER },
   /* Left joystick up/down directions */
   { EVENT_LeftJoystickUp,            JOY_NONE, JOY_Y, JOY_DIR_NEG, JOY_NONE, JOY_HAT_CENTER },
   { EVENT_LeftJoystickDown,          JOY_NONE, JOY_Y, JOY_DIR_POS, JOY_NONE, JOY_HAT_CENTER },
   /* Left joystick left/right directions (assume hat 0) */
   { EVENT_LeftJoystickLeft,          JOY_NONE, JOY_NONE, JOY_DIR_NONE, 0, JOY_HAT_LEFT },
   { EVENT_LeftJoystickRight,         JOY_NONE, JOY_NONE, JOY_DIR_NONE, 0, JOY_HAT_RIGHT },
   /* Left joystick up/down directions (assume hat 0) */
   { EVENT_LeftJoystickUp,            JOY_NONE, JOY_NONE, JOY_DIR_NONE, 0, JOY_HAT_UP },
   { EVENT_LeftJoystickDown,          JOY_NONE, JOY_NONE, JOY_DIR_NONE, 0, JOY_HAT_DOWN },
};

static const joy_default_t right_joystick[] = {
   /* Right joystick (assume buttons zero..two) */
   { EVENT_RightJoystickFire,         0, JOY_NONE, JOY_DIR_NONE, JOY_NONE, JOY_HAT_CENTER },
   { EVENT_RightJoystickFire5,        1, JOY_NONE, JOY_DIR_NONE, JOY_NONE, JOY_HAT_CENTER },
   { EVENT_RightJoystickFire9,        2, JOY_NONE, JOY_DIR_NONE, JOY_NONE, JOY_HAT_CENTER },
   /* Right joystick left/right directions */
   { EVENT_RightJoystickLeft,         JOY_NONE, JOY_X, JOY_DIR_NEG, JOY_NONE, JOY_HAT_CENTER },
   { EVENT_RightJoystickRight,        JOY_NONE, JOY_X, JOY_DIR_POS, JOY_NONE, JOY_HAT_CENTER },
   /* Right joystick up/down directions */
   { EVENT_RightJoystickUp,           JOY_NONE, JOY_Y, JOY_DIR_NEG, JOY_NONE, JOY_HAT_CENTER },
   { EVENT_RightJoystickDown,         JOY_NONE, JOY_Y, JOY_DIR_POS, JOY_NONE, JOY_HAT_CENTER },
   /* Right joystick left/right directions (assume hat 0) */
   { EVENT_RightJoystickLeft,         JOY_NONE, JOY_NONE, JOY_DIR_NONE, 0, JOY_HAT_LEFT },
   { EVENT_RightJoystickRight,        JOY_NONE, JOY_NONE, JOY_DIR_NONE, 0, JOY_HAT_RIGHT },
   /* Right joystick up/down directions (assume hat 0) */
   { EVENT_RightJoystickUp,           JOY_NONE, JOY_NONE, JOY_DIR_NONE, 0, JOY_HAT_UP },
   { EVENT_RightJoystickDown,         JOY_NONE, JOY_NONE, JOY_DIR_NONE, 0, JOY_HAT_DOWN },
};

static const joy_default_t left_paddles[] = {
   { EVENT_LeftPaddleAAnalog,         JOY_NONE, JOY_X, JOY_DIR_ANALOG, JOY_NONE, JOY_HAT_CENTER },
#if defined(RETRON77)
   { EVENT_LeftPaddleAAnalog,         JOY_NONE, JOY_Z, JOY_DIR_ANALOG, JOY_NONE, JOY_HAT_CENTER },
#endif
   { EVENT_LeftPaddleAFire,           0, JOY_NONE, JOY_DIR_NONE, JOY_NONE, JOY_HAT_CENTER },
   { EVENT_LeftPaddleBAnalog,         JOY_NONE, JOY_Y, JOY_DIR_ANALOG, JOY_NONE, JOY_HAT_CENTER },
#if defined(RETRON77)
   { EVENT_LeftPaddleBAnalog,         JOY_NONE, JOY_A3, JOY_DIR_ANALOG, JOY_NONE, JOY_HAT_CENTER },
#endif
   { EVENT_LeftPaddleBFire,           1, JOY_NONE, JOY_DIR_NONE, JOY_NONE, JOY_HAT_CENTER },
};

static const joy_default_t right_paddles[] = {
   { EVENT_RightPaddleAAnalog,        JOY_NONE, JOY_X, JOY_DIR_ANALOG, JOY_NONE, JOY_HAT_CENTER },
#if defined(RETRON77)
   { EVENT_RightPaddleAAnalog,        JOY_NONE, JOY_Z, JOY_DIR_ANALOG, JOY_NONE, JOY_HAT_CENTER },
#endif
   { EVENT_RightPaddleAFire,          0, JOY_NONE, JOY_DIR_NONE, JOY_NONE, JOY_HAT_CENTER },
   { EVENT_RightPaddleBAnalog,        JOY_NONE, JOY_Y, JOY_DIR_ANALOG, JOY_NONE, JOY_HAT_CENTER },
#if defined(RETRON77)
   { EVENT_RightPaddleBAnalog,        JOY_NONE, JOY_A3, JOY_DIR_ANALOG, JOY_NONE, JOY_HAT_CENTER },
#endif
   { EVENT_RightPaddleBFire,          1, JOY_NONE, JOY_DIR_NONE, JOY_NONE, JOY_HAT_CENTER },
};

static const joy_default_t left_paddle_a[] = {
   { EVENT_LeftPaddleAAnalog,         JOY_NONE, JOY_X, JOY_DIR_ANALOG, JOY_NONE, JOY_HAT_CENTER },
   { EVENT_LeftPaddleAFire,           0, JOY_NONE, JOY_DIR_NONE, JOY_NONE, JOY_HAT_CENTER },
};

static const joy_default_t left_paddle_b[] = {
   { EVENT_LeftPaddleBAnalog,         JOY_NONE, JOY_X, JOY_DIR_ANALOG, JOY_NONE, JOY_HAT_CENTER },
   { EVENT_LeftPaddleBFire,           0, JOY_NONE, JOY_DIR_NONE, JOY_NONE, JOY_HAT_CENTER },
};

static const joy_default_t right_paddle_a[] = {
   { EVENT_RightPaddleAAnalog,        JOY_NONE, JOY_X, JOY_DIR_ANALOG, JOY_NONE, JOY_HAT_CENTER },
   { EVENT_RightPaddleAFire,          0, JOY_NONE, JOY_DIR_NONE, JOY_NONE, JOY_HAT_CENTER },
};

static const joy_default_t right_paddle_b[] = {
   { EVENT_RightPaddleBAnalog,        JOY_NONE, JOY_X, JOY_DIR_ANALOG, JOY_NONE, JOY_HAT_CENTER },
   { EVENT_RightPaddleBFire,          0, JOY_NONE, JOY_DIR_NONE, JOY_NONE, JOY_HAT_CENTER },
};

static const joy_default_t left_keyboard[] = {
   { EVENT_LeftKeyboard1,             0, JOY_NONE, JOY_DIR_NONE, JOY_NONE, JOY_HAT_CENTER },
   { EVENT_LeftKeyboard2,             1, JOY_NONE, JOY_DIR_NONE, JOY_NONE, JOY_HAT_CENTER },
   { EVENT_LeftKeyboard3,             2, JOY_NONE, JOY_DIR_NONE, JOY_NONE, JOY_HAT_CENTER },
   { EVENT_LeftKeyboard4,             3, JOY_NONE, JOY_DIR_NONE, JOY_NONE, JOY_HAT_CENTER },
   { EVENT_LeftKeyboard5,             4, JOY_NONE, JOY_DIR_NONE, JOY_NONE, JOY_HAT_CENTER },
   { EVENT_LeftKeyboard6,             5, JOY_NONE, JOY_DIR_NONE, JOY_NONE, JOY_HAT_CENTER },
   { EVENT_LeftKeyboard7,             6, JOY_NONE, JOY_DIR_NONE, JOY_NONE, JOY_HAT_CENTER },
   { EVENT_LeftKeyboard8,             7, JOY_NONE, JOY_DIR_NONE, JOY_NONE, JOY_HAT_CENTER },
   { EVENT_LeftKeyboard9,             8, JOY_NONE, JOY_DIR_NONE, JOY_NONE, JOY_HAT_CENTER },
   { EVENT_LeftKeyboardStar,          9, JOY_NONE, JOY_DIR_NONE, JOY_NONE, JOY_HAT_CENTER },
   { EVENT_LeftKeyboard0,             10, JOY_NONE, JOY_DIR_NONE, JOY_NONE, JOY_HAT_CENTER },
   { EVENT_LeftKeyboardPound,         11, JOY_NONE, JOY_DIR_NONE, JOY_NONE, JOY_HAT_CENTER },
};

static const joy_default_t right_keyboard[] = {
   { EVENT_RightKeyboard1,            0, JOY_NONE, JOY_DIR_NONE, JOY_NONE, JOY_HAT_CENTER },
   { EVENT_RightKeyboard2,            1, JOY_NONE, JOY_DIR_NONE, JOY_NONE, JOY_HAT_CENTER },
   { EVENT_RightKeyboard3,            2, JOY_NONE, JOY_DIR_NONE, JOY_NONE, JOY_HAT_CENTER },
   { EVENT_RightKeyboard4,            3, JOY_NONE, JOY_DIR_NONE, JOY_NONE, JOY_HAT_CENTER },
   { EVENT_RightKeyboard5,            4, JOY_NONE, JOY_DIR_NONE, JOY_NONE, JOY_HAT_CENTER },
   { EVENT_RightKeyboard6,            5, JOY_NONE, JOY_DIR_NONE, JOY_NONE, JOY_HAT_CENTER },
   { EVENT_RightKeyboard7,            6, JOY_NONE, JOY_DIR_NONE, JOY_NONE, JOY_HAT_CENTER },
   { EVENT_RightKeyboard8,            7, JOY_NONE, JOY_DIR_NONE, JOY_NONE, JOY_HAT_CENTER },
   { EVENT_RightKeyboard9,            8, JOY_NONE, JOY_DIR_NONE, JOY_NONE, JOY_HAT_CENTER },
   { EVENT_RightKeyboardStar,         9, JOY_NONE, JOY_DIR_NONE, JOY_NONE, JOY_HAT_CENTER },
   { EVENT_RightKeyboard0,            10, JOY_NONE, JOY_DIR_NONE, JOY_NONE, JOY_HAT_CENTER },
   { EVENT_RightKeyboardPound,        11, JOY_NONE, JOY_DIR_NONE, JOY_NONE, JOY_HAT_CENTER },
};

static const joy_default_t left_driving[] = {
   /* Left joystick (assume buttons zero..two) */
   { EVENT_LeftDrivingFire,           0, JOY_NONE, JOY_DIR_NONE, JOY_NONE, JOY_HAT_CENTER },
   /* Left joystick left/right directions */
   { EVENT_LeftDrivingAnalog,         JOY_NONE, JOY_X, JOY_DIR_ANALOG, JOY_NONE, JOY_HAT_CENTER },
   /* Left joystick left/right directions (assume hat 0) */
   { EVENT_LeftDrivingCCW,            JOY_NONE, JOY_NONE, JOY_DIR_NONE, 0, JOY_HAT_LEFT },
   { EVENT_LeftDrivingCW,             JOY_NONE, JOY_NONE, JOY_DIR_NONE, 0, JOY_HAT_RIGHT },
};

static const joy_default_t right_driving[] = {
   /* Right joystick (assume buttons zero..two) */
   { EVENT_RightDrivingFire,          0, JOY_NONE, JOY_DIR_NONE, JOY_NONE, JOY_HAT_CENTER },
   /* Right joystick left/right directions */
   { EVENT_RightDrivingAnalog,        JOY_NONE, JOY_X, JOY_DIR_ANALOG, JOY_NONE, JOY_HAT_CENTER },
   /* Right joystick left/right directions (assume hat 0) */
   { EVENT_RightDrivingCCW,           JOY_NONE, JOY_NONE, JOY_DIR_NONE, 0, JOY_HAT_LEFT },
   { EVENT_RightDrivingCW,            JOY_NONE, JOY_NONE, JOY_DIR_NONE, 0, JOY_HAT_RIGHT },
};

/* What an adaptor sends as it is */
static const uint16_t adaptor_events[2][2] = {
   { EVENT_SALeftAxis0Value,  EVENT_SALeftAxis1Value },
   { EVENT_SARightAxis0Value, EVENT_SARightAxis1Value }
};

static const char *const adaptor_suffixes[2] = {
   " (emulates left joystick port)", " (emulates right joystick port)"
};

/* ---------------------------------------------------------------------- */
/* The list                                                               */
/* ---------------------------------------------------------------------- */

static joystick_t *find_stick(const joystick_input_t *joysticks, int id)
{
   int i;

   if (id >= 0)
      for (i = 0; i < joysticks->count; i++)
         if (joysticks->list[i]->device.id == id)
            return joysticks->list[i];
   return NULL;
}

/* The one with the next higher id; NULL if there are no more */
static joystick_t *next_stick(const joystick_input_t *joysticks, int id)
{
   int i;
   joystick_t *next = NULL;

   for (i = 0; i < joysticks->count; i++)
   {
      joystick_t *stick = joysticks->list[i];

      if (stick->device.id > id && (!next || stick->device.id < next->device.id))
         next = stick;
   }
   return next;
}

#define for_each_stick(joysticks, stick) \
   for (stick = next_stick(joysticks, -1); stick; stick = next_stick(joysticks, stick->device.id))

static int find_name(const joystick_input_t *joysticks, const char *name, bool *found)
{
   int i;

   *found = false;
   for (i = 0; i < joysticks->count; i++)
   {
      const int order = strcmp(joysticks->list[i]->name, name);

      if (order >= 0)
      {
         *found = order == 0;
         break;
      }
   }
   return i;
}

static joystick_t *get_by_name(const joystick_input_t *joysticks, const char *name)
{
   bool found;
   const int i = find_name(joysticks, name, &found);

   return found ? joysticks->list[i] : NULL;
}

static joystick_t *insert(joystick_input_t *joysticks, const char *name)
{
   bool found;
   joystick_t **list;
   joystick_t *stick;
   const int i = find_name(joysticks, name, &found);

   if (found)
      return joysticks->list[i];
   if (!(list = (joystick_t**)realloc(joysticks->list,
               (size_t)(joysticks->count + 1) * sizeof(*list))))
      return NULL;
   joysticks->list = list;
   if (!(stick = (joystick_t*)calloc(1, sizeof(*stick))))
      return NULL;
   if (!(stick->name = (char*)malloc(strlen(name) + 1)))
   {
      free(stick);
      return NULL;
   }
   strcpy(stick->name, name);
   stick->device.id   = -1;
   stick->last_button = JOY_NONE;

   memmove(list + i + 1, list + i, (size_t)(joysticks->count - i) * sizeof(*list));
   list[i] = stick;
   joysticks->count++;
   return stick;
}

static void close_device(const joystick_device_t *device)
{
   if (device->close)
      device->close(device->handle);
}

static void delete_stick(joystick_t *stick)
{
   if (stick->device.id >= 0)
      close_device(&stick->device);
   input_map_free(&stick->map);
   free(stick->last_values);
   free(stick->name);
   free(stick);
}

static void tell(const char *what, const joystick_t *stick)
{
   static const char *const ports[3] = { "auto", "left", "right" };
   char text[512];

   sprintf(text, "%s joystick %d:\n  '%.300s' in %s port with: %d axes, %d buttons, %d hats\n",
         what, stick->device.id, stick->name, ports[stick->port], stick->device.num_axes,
         stick->device.num_buttons, stick->device.num_hats);
   logger_info(text);
}

/* ---------------------------------------------------------------------- */
/* The map                                                                */
/* ---------------------------------------------------------------------- */

static int find_event(const joystick_t *stick, int mode, int button, int axis, int dir, int hat,
      int hat_dir)
{
   const input_mapping_t *found = input_map_find(&stick->map,
         input_joy_id(mode, button, axis, dir, hat, hat_dir), 0);

   /* A button that is held needn't have to do with it */
   if (!found && button != JOY_NONE)
      found = input_map_find(&stick->map, input_joy_id(mode, JOY_NONE, axis, dir, hat, hat_dir), 0);
   return found ? found->event : EVENT_NoType;
}

int joysticks_find_event(const joystick_input_t *joysticks, int mode, int stick, int button,
      int axis, int dir, int hat, int hat_dir)
{
   const joystick_t *found = find_stick(joysticks, stick);

   return found ? find_event(found, mode, button, axis, dir, hat, hat_dir) : EVENT_NoType;
}

static bool map_control(joystick_t *stick, int event, int mode, int button, int axis, int dir,
      int hat, int hat_dir)
{
   const int event_mode = event_get_mode(event, mode);
   input_map_t *map     = &stick->map;

   if (button < JOY_NONE || button >= stick->device.num_buttons ||
         (button == JOY_NONE && axis == JOY_NONE && hat == JOY_NONE))
      return false;
   if (hat == JOY_NONE ? axis < JOY_NONE || axis >= stick->device.num_axes :
         hat < 0 || hat >= stick->device.num_hats || hat_dir == JOY_HAT_CENTER)
      return false;

   /* These need both directions of an axis */
   if (hat == JOY_NONE && event_is_analog(event))
   {
      if (axis == JOY_NONE)
         return false;
      dir = JOY_DIR_ANALOG;
   }

   /* A control is either for all controllers or for some */
   if (event_mode == EVENT_MODE_COMMON)
   {
      input_map_erase(map, input_joy_id(EVENT_MODE_JOYSTICK, button, axis, dir, hat, hat_dir), 0);
      input_map_erase(map, input_joy_id(EVENT_MODE_PADDLES, button, axis, dir, hat, hat_dir), 0);
      /* It has no common buttons */
      if (hat != JOY_NONE)
         input_map_erase(map, input_joy_id(EVENT_MODE_KEYBOARD, button, axis, dir, hat, hat_dir),
               0);
      input_map_erase(map, input_joy_id(EVENT_MODE_COMPUMATE, button, axis, dir, hat, hat_dir), 0);
      input_map_erase(map, input_joy_id(EVENT_MODE_DRIVING, button, axis, dir, hat, hat_dir), 0);
   }
   else if (event_mode != EVENT_MODE_MENU)
      input_map_erase(map, input_joy_id(EVENT_MODE_COMMON, button, axis, dir, hat, hat_dir), 0);

   input_map_add(map, input_joy_id(event_mode, button, axis, dir, hat, hat_dir), 0, event);
   return true;
}

bool joysticks_map(joystick_input_t *joysticks, int event, int mode, int stick, int button,
      int axis, int dir, int hat, int hat_dir)
{
   joystick_t *found = find_stick(joysticks, stick);

   if (!found || !map_control(found, event, mode, button, axis, dir, hat, hat_dir))
      return false;
   input_controllers_enable(&joysticks->controllers, &found->map, false);
   return true;
}

void joysticks_enable_controllers(joystick_input_t *joysticks)
{
   joystick_t *stick;

   for_each_stick(joysticks, stick)
      input_controllers_enable(&joysticks->controllers, &stick->map, false);
}

static void set_list(joystick_t *stick, int event, int mode, const joy_default_t *list, int count)
{
   int i;

   for (i = 0; i < count; i++)
      if (event == EVENT_NoType || event == list[i].event)
         map_control(stick, list[i].event, mode, list[i].button, list[i].axis, list[i].dir,
               list[i].hat, list[i].hat_dir);
}

#define SET(mode, list) set_list(stick, event, mode, list, ARRAY_LENGTH(list))

static void set_stick_default(joystick_input_t *joysticks, joystick_t *stick, int event, int mode)
{
   const int id = stick->device.id;
   bool is_left;

   if (mode == EVENT_MODE_MENU)
   {
      SET(EVENT_MODE_MENU, menu_controls);
      return;
   }
   if (mode != EVENT_MODE_EMULATION)
      return;

   /* A regular joystick is for the port that was chosen, or for either in turn;
      an adaptor for that which it is for */
   if (stick->type != JOYSTICK_REGULAR)
      is_left = stick->type == JOYSTICK_LEFT_ADAPTOR;
   else if (stick->port != JOYSTICK_PORT_AUTO)
      is_left = stick->port == JOYSTICK_PORT_LEFT;
   else
      is_left = id % 2 == 0;

   if (is_left)
   {
      SET(EVENT_MODE_JOYSTICK, left_joystick);
      SET(EVENT_MODE_KEYBOARD, left_keyboard);
      SET(EVENT_MODE_DRIVING, left_driving);
   }
   else
   {
      SET(EVENT_MODE_JOYSTICK, right_joystick);
      SET(EVENT_MODE_KEYBOARD, right_keyboard);
      SET(EVENT_MODE_DRIVING, right_driving);
   }

   /* A regular joystick can only be used by one player at a time, so that the
      two paddles of a port are on different ones. There are two on an adaptor
      and on those of the RetroN 77. */
#ifndef RETRON77
   if (stick->type == JOYSTICK_REGULAR)
      switch (id % 4)
      {
         case 0: SET(EVENT_MODE_PADDLES, left_paddle_a);  break;
         case 1: SET(EVENT_MODE_PADDLES, left_paddle_b);  break;
         case 2: SET(EVENT_MODE_PADDLES, right_paddle_a); break;
         case 3: SET(EVENT_MODE_PADDLES, right_paddle_b); break;
      }
   else
#endif
   if (is_left)
      SET(EVENT_MODE_PADDLES, left_paddles);
   else
      SET(EVENT_MODE_PADDLES, right_paddles);

   SET(EVENT_MODE_COMMON, common_controls);
   input_controllers_enable(&joysticks->controllers, &stick->map, false);
}

void joysticks_erase(joystick_input_t *joysticks, int event, int mode)
{
   joystick_t *stick;

   for_each_stick(joysticks, stick)
      if (event != EVENT_NoType)
      {
         input_map_erase_event(&stick->map, event, mode);
         input_map_erase_event(&stick->map, event, event_get_mode(event, mode));
      }
      else
      {
         input_map_erase_mode(&stick->map, mode);
         if (mode == EVENT_MODE_EMULATION)
         {
            input_map_erase_mode(&stick->map, EVENT_MODE_COMMON);
            input_map_erase_mode(&stick->map, EVENT_MODE_JOYSTICK);
            input_map_erase_mode(&stick->map, EVENT_MODE_PADDLES);
            input_map_erase_mode(&stick->map, EVENT_MODE_DRIVING);
            input_map_erase_mode(&stick->map, EVENT_MODE_KEYBOARD);
         }
      }
}

void joysticks_set_default(joystick_input_t *joysticks, int event, int mode)
{
   joystick_t *stick;

   joysticks_erase(joysticks, event, mode);
   for_each_stick(joysticks, stick)
      set_stick_default(joysticks, stick, event, mode);
}

/* ---------------------------------------------------------------------- */
/* Settings                                                               */
/* ---------------------------------------------------------------------- */

/* In the order in which they are written */
static const uint8_t saved_modes[] = {
   EVENT_MODE_COMMON, EVENT_MODE_DRIVING, EVENT_MODE_JOYSTICK, EVENT_MODE_KEYBOARD,
   EVENT_MODE_MENU, EVENT_MODE_PADDLES
};

static const char *const port_names[] = { "Auto", "Left", "Right" };

static void load_control(joystick_t *stick, int event, int mode, int button, int axis, int dir,
      int hat, int hat_dir)
{
   if (button < JOY_NONE || button > JOY_MAX_BUTTON || axis < JOY_NONE || axis > JOY_MAX_AXIS ||
         dir < JOY_DIR_NEG || dir > JOY_DIR_ANALOG || hat < JOY_NONE || hat > JOY_MAX_HAT ||
         hat_dir < JOY_HAT_UP || hat_dir > JOY_HAT_CENTER)
      logger_error("ignoring invalid joystick event");
   else if (button != JOY_NONE || axis != JOY_NONE || hat != JOY_NONE)
      input_map_add(&stick->map, input_joy_id(mode, button, axis, dir, hat, hat_dir), 0, event);
}

static void load_mode(joystick_t *stick, int mode, const rjson_span_t *mappings)
{
   struct json_walk list;
   rjson_span_t entry, value;

   json_walk_start(&list, mappings);
   while (json_walk_next(&list, NULL, &entry))
   {
      int event    = EVENT_NoType;
      int32_t button = JOY_NONE;
      int axis     = JOY_NONE;
      int dir      = JOY_DIR_NONE;
      int32_t hat  = JOY_NONE;
      int hat_dir  = JOY_HAT_CENTER;
      bool valid   = json_find(&entry, "event", &value) != 0;

      /* NoType would only block the control */
      if (valid && (event = event_from_name(&value)) == EVENT_NoType)
         continue;
      if (json_find(&entry, "button", &value))
         valid = valid && json_get_int(&value, &button);
      if (json_find(&entry, "axis", &value))
      {
         axis = joy_axis_read(&value);
         if (json_find(&entry, "axisDirection", &value))
            dir = joy_dir_read(&value);
         else
            valid = false;
         /* The fifth axis and those after it once were saved like that */
         if (axis == JOY_NONE)
            continue;
      }
      if (json_find(&entry, "hat", &value))
      {
         valid = valid && json_get_int(&value, &hat);
         if (json_find(&entry, "hatDirection", &value))
            hat_dir = joy_hat_dir_read(&value);
         else
            valid = false;
      }

      if (valid)
         load_control(stick, event, mode, button, axis, dir, hat, hat_dir);
      else
         logger_error("ignoring invalid joystick event");
   }
}

static void load_stick(joystick_t *stick, const rjson_span_t *settings)
{
   struct json_walk members;
   rjson_span_t name, value;
   int count = 0;

   json_walk_start(&members, settings);
   while (json_walk_next(&members, &name, &value))
   {
      int mode;

      if (json_equal(&name, "port"))
      {
         int i;

         for (i = 0; i < ARRAY_LENGTH(port_names); i++)
            if (json_equal(&value, port_names[i]))
               stick->port = (uint8_t)i;
      }
      else if ((mode = event_mode_from_name(&name)) >= 0)
      {
         load_mode(stick, mode, &value);
         count++;
      }
   }

   if (count < ARRAY_LENGTH(saved_modes))
   {
      char text[400];

      sprintf(text, "invalid controller mappings found for stick %.300s", stick->name);
      logger_error(text);
   }
}

/* "<number>^<name>><mode>|<event>:<button>,<axis>,<dir>,<hat>,<hat dir>|...>...^..." */
static void load_old(joystick_input_t *joysticks, const char *text)
{
   text = strchr(text, '^');
   while (text)
   {
      const char *start = text + 1;
      const char *end   = strchr(start, '^');
      const char *stop  = end ? end : start + strlen(start);
      const char *p     = start;
      joystick_t *stick = NULL;
      char *name;

      while (p < stop && *p != '>')
         p++;
      if (p > start && (name = (char*)malloc((size_t)(p - start) + 1)))
      {
         memcpy(name, start, (size_t)(p - start));
         name[p - start] = '\0';
         stick           = insert(joysticks, name);
         free(name);
      }

      while (stick && p < stop)
      {
         int mode;
         int values[6];
         const char *last = ++p;

         while (last < stop && *last != '>')
            last++;
         if (input_read_number(&p, last, " |", &mode) && mode >= 0 && mode < EVENT_MODE_COUNT)
            for (;;)
            {
               int i;

               for (i = 0; i < 6; i++)
                  if (!input_read_number(&p, last, " |:,", values + i))
                     break;
               if (i < 6)
                  break;
               if (values[0] > EVENT_NoType && values[0] < EVENT_LAST_TYPE)
                  load_control(stick, values[0], mode, values[1], values[2], values[3],
                        values[4], values[5]);
            }
         p = last;
      }
      text = end;
   }
}

void joysticks_init(joystick_input_t *joysticks, const input_host_t *host, settings_t *settings,
      events_t *events)
{
   struct json_walk sticks;
   rjson_span_t mappings, mapping, value;
   const char *text = settings_get(settings, "joymap");

   memset(joysticks, 0, sizeof(*joysticks));
   joysticks->host     = host;
   joysticks->settings = settings;
   joysticks->events   = events;

   if (settings_get_int(settings, "event_ver") != EVENT_LIST_VERSION)
   {
      logger_info("event version mismatch; dropping previous joystick mappings");
      return;
   }
   if (!json_read(text, strlen(text), &mappings))
   {
      logger_info("converting legacy joystick mappings");
      load_old(joysticks, text);
      return;
   }

   json_walk_start(&sticks, &mappings);
   while (json_walk_next(&sticks, NULL, &mapping))
   {
      size_t length;
      char *name;

      if (!json_find(&mapping, "name", &value) || value.type != RJSON_STRING)
      {
         logger_error("ignoring bad joystick mapping");
         continue;
      }
      if (!(name = (char*)malloc(value.length + 1)))
         continue;
      if (json_get_string(&value, name, &length) && !get_by_name(joysticks, name))
      {
         joystick_t *stick = insert(joysticks, name);

         if (stick)
            load_stick(stick, &mapping);
      }
      free(name);
   }
}

void joysticks_free(joystick_input_t *joysticks)
{
   int i;

   for (i = 0; i < joysticks->count; i++)
      delete_stick(joysticks->list[i]);
   free(joysticks->list);
   joysticks->list  = NULL;
   joysticks->count = 0;
}

static void write_mode(struct json_writer *out, const input_map_t *map, int mode)
{
   int i;
   const char *name = event_mode_name(mode);
   const int last   = input_map_start(map, mode + 1);

   json_write_name(out, name, strlen(name));
   json_write_open(out, '[');
   for (i = input_map_start(map, mode); i < last; i++)
   {
      const uint32_t id = map->list[i].id;

      if (map->list[i].event == EVENT_NoType)
         continue;
      json_write_open(out, '{');
      if (INPUT_AXIS(id) != JOY_NONE)
      {
         json_write_name(out, "axis", 4);
         joy_axis_write(out, INPUT_AXIS(id));
         json_write_name(out, "axisDirection", 13);
         joy_dir_write(out, INPUT_DIR(id));
      }
      if (INPUT_BUTTON(id) != JOY_NONE)
      {
         json_write_name(out, "button", 6);
         json_write_int(out, INPUT_BUTTON(id));
      }
      name = event_name(map->list[i].event);
      json_write_name(out, "event", 5);
      json_write_string(out, name, strlen(name));
      if (INPUT_HAT(id) != JOY_NONE)
      {
         json_write_name(out, "hat", 3);
         json_write_int(out, INPUT_HAT(id));
         name = joy_hat_dir_name(INPUT_HAT_DIR(id));
         json_write_name(out, "hatDirection", 12);
         json_write_string(out, name, strlen(name));
      }
      json_write_close(out, '}');
   }
   json_write_close(out, ']');
}

void joysticks_save(const joystick_input_t *joysticks)
{
   int i, j;
   struct json_writer out;
   json_buffer_t buffer;

   memset(&buffer, 0, sizeof(buffer));
   if (!json_write_start(&out, json_buffer_write, &buffer, 2))
      return;

   json_write_open(&out, '[');
   for (i = 0; i < joysticks->count; i++)
   {
      const joystick_t *stick = joysticks->list[i];
      const char *port        = port_names[stick->port];

      json_write_open(&out, '{');
      for (j = 0; j < ARRAY_LENGTH(saved_modes); j++)
         write_mode(&out, &stick->map, saved_modes[j]);
      json_write_name(&out, "name", 4);
      json_write_string(&out, stick->name, strlen(stick->name));
      json_write_name(&out, "port", 4);
      json_write_string(&out, port, strlen(port));
      json_write_close(&out, '}');
   }
   json_write_close(&out, ']');

   if (json_write_finish(&out) && buffer.text)
      settings_set(joysticks->settings, "joymap", buffer.text);
   free(buffer.text);
}

/* ---------------------------------------------------------------------- */
/* Plugging in and out                                                    */
/* ---------------------------------------------------------------------- */

/* Known by that name from now on, and used as it was the last time */
static bool connect(joystick_input_t *joysticks, const char *name, enum joystick_type type,
      const joystick_device_t *device)
{
   const bool is_known = get_by_name(joysticks, name) != NULL;
   joystick_t *stick   = insert(joysticks, name);
   int *values         = stick ? (int*)calloc((size_t)device->num_axes + 1, sizeof(*values)) : NULL;

   if (!values)
   {
      close_device(device);
      return false;
   }

   free(stick->last_values);
   stick->last_values = values;
   stick->last_button = JOY_NONE;
   stick->type        = (uint8_t)type;
   stick->device      = *device;
   if (is_known)
      input_controllers_enable(&joysticks->controllers, &stick->map, false);
   else
   {
      set_stick_default(joysticks, stick, EVENT_NoType, EVENT_MODE_MENU);
      set_stick_default(joysticks, stick, EVENT_NoType, EVENT_MODE_EMULATION);
   }
   tell("Added", stick);
   return true;
}

static bool is_adaptor(const char *name)
{
   return compat_strcasestr(name, "Stelladaptor") || compat_strcasestr(name, "2600-daptor");
}

/* The name of an adaptor for a port, whatever port it was for before */
static char *make_adaptor_name(const char *name, int side)
{
   const char *suffix  = strstr(name, " (emulates ");
   const size_t length = suffix ? (size_t)(suffix - name) : strlen(name);
   char *text          = (char*)malloc(length + strlen(adaptor_suffixes[side]) + 1);

   if (text)
   {
      memcpy(text, name, length);
      strcpy(text + length, adaptor_suffixes[side]);
   }
   return text;
}

/* Give each of the two adaptors its port, in the order of their ids. 'device'
   is a new one, or NULL. */
static bool place_adaptors(joystick_input_t *joysticks, const char *name,
      const joystick_device_t *device)
{
   int i;
   joystick_t *stick;
   char *names[2];
   joystick_device_t devices[2];
   int count      = 0;
   bool connected = device == NULL;
   int first      = string_is_equal_noncase(settings_get(joysticks->settings, "saport"), "rl");

   for_each_stick(joysticks, stick)
      if (stick->type != JOYSTICK_REGULAR && count < 2)
      {
         names[count]     = stick->name;
         devices[count++] = stick->device;
      }
   if (device)
   {
      if (count == 1 && device->id < devices[0].id)
      {
         names[1]   = names[0];
         devices[1] = devices[0];
         i          = 0;
      }
      else
         i = count;
      names[i]   = (char*)name;
      devices[i] = *device;
      count++;
   }

   for (i = 0; i < count; i++)
      names[i] = make_adaptor_name(names[i], i ^ first);
   for (i = 0; i < count; i++)
      if ((stick = find_stick(joysticks, devices[i].id)))
      {
         /* It is still open. */
         stick->device.id     = -1;
         stick->device.close  = NULL;
         stick->device.handle = NULL;
      }
   for (i = 0; i < count; i++)
   {
      bool ok = false;

      if (names[i])
         ok = connect(joysticks, names[i], i ^ first ? JOYSTICK_RIGHT_ADAPTOR :
               JOYSTICK_LEFT_ADAPTOR, devices + i);
      else
         close_device(devices + i);
      if (device && devices[i].id == device->id)
         connected = ok;
      free(names[i]);
   }
   return connected;
}

int joysticks_count_adaptors(const joystick_input_t *joysticks)
{
   joystick_t *stick;
   int count = 0;

   for_each_stick(joysticks, stick)
      count += stick->type != JOYSTICK_REGULAR;
   return count;
}

bool joysticks_add(joystick_input_t *joysticks, const char *name, const joystick_device_t *device)
{
   int i, j;
   bool added;

   if (device->id < 0 || find_stick(joysticks, device->id))
   {
      close_device(device);
      return false;
   }

   if (is_adaptor(name) && joysticks_count_adaptors(joysticks) < 2)
      added = place_adaptors(joysticks, name, device);
   else
   {
      /* Another one of the same name needs a name of its own */
      int number   = 1;
      char *unique = (char*)malloc(strlen(name) + 20);
      const joystick_t *other;

      if (!unique)
      {
         close_device(device);
         return false;
      }
      strcpy(unique, name);
      while ((other = get_by_name(joysticks, unique)) && other->device.id >= 0)
         sprintf(unique, "%s #%d", name, ++number);
      added = connect(joysticks, unique, JOYSTICK_REGULAR, device);
      free(unique);
   }

   /* What an adaptor has sent may not be true any longer */
   for (i = 0; i < 2; i++)
      for (j = 0; j < 2; j++)
         events_set(joysticks->events, adaptor_events[i][j], 0);
   return added;
}

void joysticks_remove(joystick_input_t *joysticks, int id)
{
   joystick_t *stick = find_stick(joysticks, id);

   if (!stick)
      return;
   tell("Removed", stick);
   close_device(&stick->device);
   stick->device.id     = -1;
   stick->device.close  = NULL;
   stick->device.handle = NULL;
}

void joysticks_forget(joystick_input_t *joysticks, const char *name)
{
   bool found;
   const int i = find_name(joysticks, name, &found);

   if (!found || joysticks->list[i]->device.id >= 0)
      return;
   delete_stick(joysticks->list[i]);
   joysticks->count--;
   memmove(joysticks->list + i, joysticks->list + i + 1,
         (size_t)(joysticks->count - i) * sizeof(*joysticks->list));
}

void joysticks_set_port(joystick_input_t *joysticks, const char *name, enum joystick_port port)
{
   joystick_t *stick = get_by_name(joysticks, name);

   if (stick && stick->device.id >= 0)
      stick->port = (uint8_t)port;
}

void joysticks_order_adaptors(joystick_input_t *joysticks, const char *order)
{
   if (strcmp(settings_get(joysticks->settings, "saport"), order) != 0)
   {
      settings_set(joysticks->settings, "saport", order);
      place_adaptors(joysticks, NULL, NULL);
   }
}

/* ---------------------------------------------------------------------- */
/* Input                                                                  */
/* ---------------------------------------------------------------------- */

#define send(what, value) host->event(host->data, what, value, false)

static void axis_event(const input_host_t *host, joystick_t *stick, int axis, int value)
{
   const int button    = stick->last_button;
   const int last      = stick->last_values[axis];
   const int dead_zone = controller_settings.digital_dead_zone;
   const int step      = last > value ? last - value : value - last;

   if (host->state(host->data) == EVENT_STATE_EMULATION)
   {
      int analog = EVENT_NoType;

      /* A change of less than ~90% is an analog one */
      if (step < 30000)
         analog = find_event(stick, EVENT_MODE_EMULATION, button, axis, JOY_DIR_ANALOG, JOY_NONE,
               JOY_HAT_CENTER);
      if (analog != EVENT_NoType)
         send(analog, value);
      else
      {
         const int negative = find_event(stick, EVENT_MODE_EMULATION, button, axis, JOY_DIR_NEG,
               JOY_NONE, JOY_HAT_CENTER);
         const int positive = find_event(stick, EVENT_MODE_EMULATION, button, axis, JOY_DIR_POS,
               JOY_NONE, JOY_HAT_CENTER);

         if (value > dead_zone)
            send(positive, 1);
         else if (value < -dead_zone)
            send(negative, 1);
         else
         {
            value = 0;
            /* Either may have been on */
            if (last != 0)
            {
               send(negative, 0);
               send(positive, 0);
            }
         }
      }
      stick->last_values[axis] = value;
   }
   else if (host->has_dialog(host->data))
   {
      int dir = JOY_DIR_NONE;

      if (step > dead_zone)
      {
         /* Dialogs only know digital input */
         value = value > dead_zone ? 32000 : value < -dead_zone ? -32000 : 0;
         dir   = value > 0 ? JOY_DIR_POS : value < 0 ? JOY_DIR_NEG : JOY_DIR_NONE;
      }
      if (step <= dead_zone || value != last)
         host->dialog_axis(host->data, stick->device.id, axis, dir, button);
      stick->last_values[axis] = value;
   }
}

void joysticks_axis_event(joystick_input_t *joysticks, int stick, int axis, int value)
{
   joystick_t *found = find_stick(joysticks, stick);

   if (!found || axis < 0 || axis >= found->device.num_axes)
      return;

   /* The controller takes care of the raw values of an adaptor */
   if (found->type != JOYSTICK_REGULAR)
   {
      const int side           = found->type == JOYSTICK_LEFT_ADAPTOR ? 0 : 1;
      const console_t *console = joysticks->host->console(joysticks->host->data);

      if (console && console->controllers[side]->type == CONTROLLER_DRIVING)
      {
         if (axis < 2)
            events_set(joysticks->events, adaptor_events[side][axis], value);
         return;
      }
   }
   axis_event(joysticks->host, found, axis, value);
}

void joysticks_button_event(joystick_input_t *joysticks, int stick, int button, bool is_pressed)
{
   int event;
   const input_host_t *host = joysticks->host;
   joystick_t *found        = find_stick(joysticks, stick);

   if (!found || button < 0 || button > JOY_MAX_BUTTON)
      return;

   found->last_button = is_pressed ? button : JOY_NONE;
   event              = find_event(found, EVENT_MODE_EMULATION, button, JOY_NONE, JOY_DIR_NONE,
         JOY_NONE, JOY_HAT_CENTER);
   if (!is_pressed && host->change_state(host->data, event))
      return;

   if (host->state(host->data) == EVENT_STATE_EMULATION)
      send(event, is_pressed);
   else if (host->has_dialog(host->data))
      host->dialog_button(host->data, stick, button, is_pressed);
}

void joysticks_hat_event(joystick_input_t *joysticks, int stick, int hat, int value)
{
   static const uint8_t dirs[4] = { JOY_HAT_UP, JOY_HAT_RIGHT, JOY_HAT_DOWN, JOY_HAT_LEFT };
   int i, button;
   const input_host_t *host = joysticks->host;
   const joystick_t *found  = find_stick(joysticks, stick);

   if (!found || hat < 0 || hat > JOY_MAX_HAT)
      return;
   button = found->last_button;

   /* There are two of them in a diagonal */
   if (host->state(host->data) == EVENT_STATE_EMULATION)
      for (i = 0; i < 4; i++)
         send(find_event(found, EVENT_MODE_EMULATION, button, JOY_NONE, JOY_DIR_NONE, hat,
                  dirs[i]), value & 1 << dirs[i]);
   else if (host->has_dialog(host->data))
   {
      if (value == 1 << JOY_HAT_CENTER)
         host->dialog_hat(host->data, stick, hat, JOY_HAT_CENTER, button);
      else
         for (i = 0; i < 4; i++)
            if (value & 1 << dirs[i])
               host->dialog_hat(host->data, stick, hat, dirs[i], button);
   }
}

/* ---------------------------------------------------------------------- */
/* Text                                                                   */
/* ---------------------------------------------------------------------- */

static void describe(const input_mapping_t *mapping, int stick, char *text, size_t size)
{
   static const char *const hat_dirs[] = { "Y+", "Y-", "X-", "X+", "", "", "", "" };
   char part[32];
   const uint32_t id = mapping->id;

   sprintf(part, "C%d", stick);
   strlcat(text, part, size);
   if (INPUT_BUTTON(id) != JOY_NONE)
   {
      sprintf(part, "/B%d", INPUT_BUTTON(id));
      strlcat(text, part, size);
   }
   if (INPUT_AXIS(id) != JOY_NONE)
   {
      if (INPUT_AXIS(id) <= JOY_Z)
         sprintf(part, "/A%c", "XYZ"[INPUT_AXIS(id)]);
      else
         sprintf(part, "/A%d", INPUT_AXIS(id));
      strlcat(text, part, size);
      strlcat(text, event_is_analog(mapping->event) ? "+|-" :
            INPUT_DIR(id) == JOY_DIR_NEG ? "-" : "+", size);
   }
   if (INPUT_HAT(id) != JOY_NONE)
   {
      sprintf(part, "/H%d%s", INPUT_HAT(id), hat_dirs[INPUT_HAT_DIR(id)]);
      strlcat(text, part, size);
   }
}

void joysticks_describe(const joystick_input_t *joysticks, int event, int mode, char *text,
      size_t size)
{
   const joystick_t *stick;

   mode    = event_get_mode(event, mode);
   text[0] = '\0';
   for_each_stick(joysticks, stick)
   {
      int i;
      const input_map_t *map = &stick->map;
      const int last         = input_map_start(map, mode + 1);

      for (i = input_map_start(map, mode); i < last; i++)
         if (map->list[i].event == event)
         {
            if (text[0])
               strlcat(text, ", ", size);
            describe(map->list + i, stick->device.id, text, size);
         }
   }
}
