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

#ifndef EVENT_HANDLER_H
#define EVENT_HANDLER_H

#include <stddef.h>
#include <stdint.h>

#include <boolean.h>
#include <retro_common_api.h>

#include "combo_map.h"
#include "events.h"
#include "input_host.h"
#include "joystick_input.h"
#include "keyboard_input.h"
#include "mouse_control.h"
#include "settings.h"
#include "state_manager.h"

RETRO_BEGIN_DECLS

/* What the player can adjust while playing */
enum adjustment
{
#define ADJUSTMENT(name, repeats, kind, value, change) ADJUST_##name,
#include "adjustment_list.h"
#undef ADJUSTMENT
   ADJUST_COUNT,
   ADJUST_NONE = ADJUST_COUNT
};

enum mouse_button
{
   MOUSE_BUTTON_LEFT,
   MOUSE_BUTTON_RIGHT,
   MOUSE_BUTTON_MIDDLE,
   MOUSE_WHEEL_DOWN,
   MOUSE_WHEEL_UP,
   MOUSE_BUTTON_NONE
};

enum event_question
{
   ASK_IS_FULLSCREEN,
   ASK_CAN_GRAB_MOUSE,
   ASK_IS_MESSAGE_SHOWN,
   ASK_HAS_HIGH_SCORES,
   ASK_CAN_LEAVE_DEBUGGER,
   ASK_IS_CONFIRMED,          /* what the player was asked with REQUEST_ASK_EXIT */
   ASK_HAS_LAUNCHER,          /* the ROM was chosen there */
   ASK_HAS_LOST_FOCUS         /* not only because the launcher was closed */
};

/* For the rest of the program. What the 'value' is, if there is one */
enum event_request
{
   REQUEST_PAUSE_SOUND,       /* or go on */
   REQUEST_SHOW_DIALOG,
   REQUEST_CLOSE_DIALOG,
   REQUEST_RELOAD_DIALOG,     /* the joysticks have changed */
   REQUEST_ASK_EXIT,          /* whether the progress will be lost */
   REQUEST_TIME_MACHINE,      /* the states to wind before it is shown */
   REQUEST_UPDATE_PICTURE,
   REQUEST_UPDATE_PALETTE,    /* of the dialogs */
   REQUEST_UPDATE_CURSOR,
   REQUEST_SNAPSHOT,
   REQUEST_SNAPSHOTS,         /* toggle them; one per frame, or as in the settings */
   REQUEST_STOP_SNAPSHOTS,
   REQUEST_LOAD_ROM,          /* the next one, or the previous one */
   REQUEST_LEAVE_DEBUGGER,
   REQUEST_SAVE_DEBUGGER,
   REQUEST_CLOSE_LAUNCHER,
   REQUEST_OPEN_LAUNCHER,
   REQUEST_QUIT
};

struct event_handler;

/* What the event handler needs of the rest of the program. The 'data' of all
   functions is the event handler itself. */
typedef struct event_host
{
   /* 'data', 'state', 'change_state' and 'event' are filled in. */
   input_host_t input;

   void (*dialog_text)(void *data, char text);
   void (*dialog_mouse_move)(void *data, int x, int y);
   void (*dialog_mouse_button)(void *data, enum mouse_button button, bool is_pressed, int x,
         int y);
   void (*dialog_update)(void *data, uint64_t time);

   /* A frame of the emulation begins. */
   void (*frame)(void *data, uint64_t time);
   void (*state_changed)(void *data, enum event_state state);
   bool (*enter_debugger)(void *data);
   /* Those of the picture and the sound. A 'direction' of 0 only shows how it
      is; for ADJUST_NTSC_SELECT it is the preset. */
   void (*adjust)(void *data, enum adjustment what, int direction);
   bool (*ask)(void *data, enum event_question question);
   void (*request)(void *data, enum event_request request, int value);
} event_host_t;

/**
  Takes what happens to the keyboard, the mouse and the joysticks, does what the
  player wants with it, and knows what the program is doing.
*/
typedef struct event_handler
{
   event_host_t host;
   void *owner;               /* for the host */
   settings_t *settings;      /* lent */
   state_manager_t *states;   /* lent */

   events_t events;           /* for the console */
   keyboard_input_t keyboard;
   joystick_input_t joysticks;
   mouse_control_t mouse;
   combo_map_t combos;

   enum event_state state;
   /* Until what is held at the start is let go */
   int frames_to_clear;

   /* What the hotkeys for any setting are for: the one last adjusted, as long as
      its message is shown. 'direct' is one that isn't among those which can be
      selected, or ADJUST_NONE. */
   enum adjustment adjustment;
   enum adjustment direct;
   bool is_adjusting;

   uint16_t active_combos;    /* a bit for each that is being sent */
   bool allow_all_directions; /* up and down at once */
   bool is_frying;
   bool is_7800;
   /* There can be a wrong motion of the mouse when the state has changed. */
   bool skip_mouse_motion;

   uint8_t hotkeys[EVENT_LAST_TYPE];   /* index of its hotkey + 1 */
} event_handler_t;

/* 'host' is copied, and what is 'lent' has to stay. It may not be moved. */
void event_handler_init(event_handler_t *handler, const event_host_t *host, void *owner,
      settings_t *settings, state_manager_t *states, bool is_qwertz);
void event_handler_free(event_handler_t *handler);
void event_handler_save(event_handler_t *handler);

/* The program does something else now. */
void event_handler_set_state(event_handler_t *handler, enum event_state state);
/* Another ROM as well, or none */
void event_handler_reset(event_handler_t *handler, enum event_state state);
/* True if this was an event for another state */
bool event_handler_change_state(event_handler_t *handler, int event);
void event_handler_enter_menu(event_handler_t *handler, enum event_state state);
void event_handler_leave_menu(event_handler_t *handler);
/* The console is there. */
void event_handler_check_7800(event_handler_t *handler);
void event_handler_use_mouse(event_handler_t *handler, const char *use_mouse);
void event_handler_send_startup(event_handler_t *handler);

#define event_handler_has_picture(handler) \
   ((handler)->state != EVENT_STATE_DEBUGGER && (handler)->state != EVENT_STATE_LAUNCHER && \
    (handler)->state != EVENT_STATE_NONE)

/* Once per frame, after all of what happened. 'time' is in microseconds. */
void event_handler_update(event_handler_t *handler, uint64_t time);
void event_handler_send(event_handler_t *handler, int event, int value, bool is_repeated);

/* What happened */
void event_handler_text(event_handler_t *handler, char text);
void event_handler_mouse_move(event_handler_t *handler, int x, int y, int x_step, int y_step);
void event_handler_mouse_button(event_handler_t *handler, enum mouse_button button,
      bool is_pressed, int x, int y);
void event_handler_focus(event_handler_t *handler, bool has_focus);
void event_handler_add_joystick(event_handler_t *handler, const char *name,
      const joystick_device_t *device);
void event_handler_remove_joystick(event_handler_t *handler, int id);

/* Mappings: EVENT_NoType is for all of the mode. */
void event_handler_erase(event_handler_t *handler, int event, int mode);
void event_handler_set_default(event_handler_t *handler, int event, int mode);
/* The keys and joystick controls of an event, "None" if there are none */
void event_handler_describe(const event_handler_t *handler, int event, int mode, char *text,
      size_t size);

/* In adjustments.c: all hotkeys that adjust something. True if this was one. */
bool event_handler_hotkey(event_handler_t *handler, int event, bool is_pressed,
      bool is_repeated);
void event_handler_init_hotkeys(event_handler_t *handler);

RETRO_END_DECLS

#endif /* EVENT_HANDLER_H */
