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

#ifndef INPUT_MAP_H
#define INPUT_MAP_H

#include <stddef.h>
#include <stdint.h>

#include <boolean.h>
#include <retro_common_api.h>

#include "controller.h"
#include "json_text.h"

RETRO_BEGIN_DECLS

/* What keys and joystick controls mean depends on what is going on. */
enum event_mode
{
   EVENT_MODE_EMULATION,   /* what is active during the emulation: a copy */
   EVENT_MODE_MENU,        /* dialogs */
   EVENT_MODE_JOYSTICK,    /* the controllers, of which the emulation uses some */
   EVENT_MODE_PADDLES,
   EVENT_MODE_KEYBOARD,
   EVENT_MODE_DRIVING,
   EVENT_MODE_COMPUMATE,   /* can't be changed */
   EVENT_MODE_COMMON,      /* for all controllers */
   EVENT_MODE_EDIT,        /* where text is edited */
   EVENT_MODE_PROMPT,      /* the prompt of the debugger */
   EVENT_MODE_COUNT
};

#define JOY_NONE     (-1)  /* no such button, axis or hat */
#define JOY_MAX_AXIS 255

enum joy_dir
{
   JOY_DIR_NEG = -1,
   JOY_DIR_NONE,
   JOY_DIR_POS,
   JOY_DIR_ANALOG
};

enum joy_hat_dir
{
   JOY_HAT_UP,
   JOY_HAT_DOWN,
   JOY_HAT_LEFT,
   JOY_HAT_RIGHT,
   JOY_HAT_CENTER
};

/**
  Which events belong to which keys, or to which controls of a joystick.

  They are sorted by their 'id', which has the mode in its upper bits. So that
  all of a mode are next to each other, and in the order in which they are
  written to the settings.
*/
typedef struct input_mapping
{
   uint32_t id;
   uint16_t modifiers;     /* of a key */
   uint16_t event;
} input_mapping_t;

typedef struct input_map
{
   input_mapping_t *list;
   int count;
   int capacity;
} input_map_t;

#define INPUT_MODE(id) ((int)((id) >> 28))

/* A key */
#define input_key_id(mode, key) ((uint32_t)(mode) << 28 | (uint32_t)(key))
#define INPUT_KEY(id)           ((int)((id) & 0xffff))

/* A button, an axis or a hat, or one of the latter together with a button */
#define input_joy_id(mode, button, axis, dir, hat, hat_dir) \
   ((uint32_t)(mode) << 28 | (uint32_t)((button) + 1) << 19 | (uint32_t)((axis) + 1) << 10 | \
    (uint32_t)((dir) + 1) << 8 | (uint32_t)((hat) + 1) << 3 | (uint32_t)(hat_dir))
#define INPUT_BUTTON(id)  ((int)((id) >> 19 & 0x1ff) - 1)
#define INPUT_AXIS(id)    ((int)((id) >> 10 & 0x1ff) - 1)
#define INPUT_DIR(id)     ((int)((id) >> 8 & 3) - 1)
#define INPUT_HAT(id)     ((int)((id) >> 3 & 0x1f) - 1)
#define INPUT_HAT_DIR(id) ((int)((id) & 7))

/* What fits in there */
#define JOY_MAX_BUTTON 255
#define JOY_MAX_HAT    30

void input_map_free(input_map_t *map);

/* What was there for the same is replaced. */
void input_map_add(input_map_t *map, uint32_t id, int modifiers, int event);
void input_map_erase(input_map_t *map, uint32_t id, int modifiers);
void input_map_erase_mode(input_map_t *map, int mode);
void input_map_erase_event(input_map_t *map, int event, int mode);

/* NULL if there is none. A modifier can be on either side, unless it is
   mapped for one side only. */
const input_mapping_t *input_map_find(const input_map_t *map, uint32_t id, int modifiers);
/* The same, or else the one without modifiers */
const input_mapping_t *input_map_find_best(const input_map_t *map, uint32_t id, int modifiers);
bool input_map_has_event(const input_map_t *map, int event, int mode);
/* The first one of a mode, and with 'mode' + 1 the one after its last one */
int input_map_start(const input_map_t *map, int mode);

/* ---------------------------------------------------------------------- */

bool event_is_analog(int event);
/* The mode of the controller an event is for, or otherwise EVENT_MODE_COMMON.
   Modes other than that of the emulation stay as they are. */
int event_get_mode(int event, int mode);

/* The modes of the controllers in use. The second ones are those that a
   QuadTari has, and EVENT_MODE_EMULATION if there is none. */
typedef struct input_controllers
{
   uint8_t modes[2];
   uint8_t second_modes[2];
} input_controllers_t;

void input_controllers_define(input_controllers_t *controllers, enum controller_type type,
      enum controller_jack jack, enum controller_type first, enum controller_type second);
/* Copies what is common and what is for these controllers to
   EVENT_MODE_EMULATION. */
void input_controllers_enable(const input_controllers_t *controllers, input_map_t *map,
      bool is_keyboard);

/* The next number of an old list, in which any of the 'delimiters' separate
   them. False at its end. */
bool input_read_number(const char **text, const char *end, const char *delimiters, int *number);

RETRO_END_DECLS

#endif /* INPUT_MAP_H */
