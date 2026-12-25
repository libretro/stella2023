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

#ifndef CONTROLLER_TYPE_H
#define CONTROLLER_TYPE_H

#include <retro_common_api.h>

RETRO_BEGIN_DECLS

enum controller_type
{
   CONTROLLER_UNKNOWN,
   CONTROLLER_AMIGA_MOUSE,
   CONTROLLER_ATARI_MOUSE,
   CONTROLLER_ATARIVOX,
   CONTROLLER_BOOSTER_GRIP,
   CONTROLLER_COMPUMATE,
   CONTROLLER_DRIVING,
   CONTROLLER_GENESIS,
   CONTROLLER_JOYSTICK,
   CONTROLLER_KEYBOARD,
   CONTROLLER_KID_VID,
   CONTROLLER_MINDLINK,
   CONTROLLER_PADDLES,
   CONTROLLER_PADDLES_IAXIS,
   CONTROLLER_PADDLES_IAXDR,
   CONTROLLER_SAVE_KEY,
   CONTROLLER_TRAK_BALL,
   CONTROLLER_LIGHTGUN,
   CONTROLLER_QUAD_TARI,
   CONTROLLER_JOY_2B_PLUS,
   CONTROLLER_LAST
};

/* The ports, and those of a QuadTari in them */
enum controller_jack
{
   CONTROLLER_JACK_LEFT = 0,
   CONTROLLER_JACK_RIGHT,
   CONTROLLER_JACK_LEFT2,
   CONTROLLER_JACK_RIGHT2
};

typedef struct controller_info
{
   const char *name;
   const char *prop_name;  /* in the ROM properties */
} controller_info_t;

extern const controller_info_t controller_list[CONTROLLER_LAST];

/* The controller with this name in the ROM properties, in any case, or
   CONTROLLER_UNKNOWN */
enum controller_type controller_type_from_prop(const char *name);

RETRO_END_DECLS

#endif
