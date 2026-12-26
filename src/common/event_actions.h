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

#ifndef EVENT_ACTIONS_H
#define EVENT_ACTIONS_H

#include <stdint.h>

#include <retro_common_api.h>

RETRO_BEGIN_DECLS

/* How the events that the player can map are sorted */
enum event_group
{
   EVENT_GROUP_MENU,          /* those of dialogs */
   EVENT_GROUP_EMULATION,     /* all of the others */
   EVENT_GROUP_MISC,
   EVENT_GROUP_PICTURE,       /* and sound */
   EVENT_GROUP_STATES,
   EVENT_GROUP_CONSOLE,
   EVENT_GROUP_JOYSTICK,
   EVENT_GROUP_PADDLES,
   EVENT_GROUP_DRIVING,
   EVENT_GROUP_KEYBOARD,
   EVENT_GROUP_DEVICES,
   EVENT_GROUP_DEBUG,
   EVENT_GROUP_COMBO
};

typedef struct event_action
{
   uint16_t event;
   uint8_t group;
   const char *text;
} event_action_t;

/* The one at a place within its group; NULL if there are no more */
const event_action_t *event_action_get(enum event_group group, int index);

RETRO_END_DECLS

#endif /* EVENT_ACTIONS_H */
