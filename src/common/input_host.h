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

#ifndef INPUT_HOST_H
#define INPUT_HOST_H

#include <boolean.h>
#include <retro_common_api.h>

#include "console.h"

RETRO_BEGIN_DECLS

/* What the program is doing, which decides where the input goes to */
enum event_state
{
   EVENT_STATE_EMULATION,
   EVENT_STATE_TIME_MACHINE,
   EVENT_STATE_PLAYBACK,
   EVENT_STATE_PAUSE,
   EVENT_STATE_LAUNCHER,
   EVENT_STATE_OPTIONS_MENU,
   EVENT_STATE_COMMAND_MENU,
   EVENT_STATE_HIGH_SCORES_MENU,
   EVENT_STATE_MESSAGE_MENU,
   EVENT_STATE_PLUS_ROMS_MENU,
   EVENT_STATE_DEBUGGER,
   EVENT_STATE_NONE
};

/**
  What the keyboard and the joysticks need of the rest of the program. 'data' is
  handed to each function.
*/
typedef struct input_host
{
   void *data;

   enum event_state (*state)(void *data);
   /* NULL if there is none */
   console_t *(*console)(void *data);

   /* True if this was an event for another state */
   bool (*change_state)(void *data, int event);
   void (*event)(void *data, int event, int value, bool is_repeated);

   void (*message)(void *data, const char *text);
   void (*gauge)(void *data, const char *what, const char *value_text, int value, int min,
         int max);
   /* How the player knows a key */
   const char *(*key_name)(int key);

   /* Dialogs get what is pressed as it is. */
   bool (*has_dialog)(void *data);
   void (*dialog_key)(void *data, int key, int modifiers, bool is_pressed, bool is_repeated);
   void (*dialog_button)(void *data, int stick, int button, bool is_pressed);
   void (*dialog_axis)(void *data, int stick, int axis, int dir, int button);
   void (*dialog_hat)(void *data, int stick, int hat, int hat_dir, int button);
} input_host_t;

RETRO_END_DECLS

#endif /* INPUT_HOST_H */
