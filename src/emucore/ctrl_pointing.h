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

#ifndef CTRL_POINTING_H
#define CTRL_POINTING_H

#include <boolean.h>
#include <retro_common_api.h>

#include "controller.h"

/*
  The mice of the Atari ST and the Amiga, and the Trak-Ball. All of them send
  changes of two gray codes while the picture is drawn, so that games read them
  many times per frame. This was heavily borrowed from z26.
*/

RETRO_BEGIN_DECLS

typedef struct pointing_axis
{
   float remainder;     /* of the movement, not sent yet */
   int lines;           /* between two changes */
   int next_line;       /* of a change */
   int first_offset;    /* where in 'lines' the first one is, of 1 << 12 */
   uint8_t count;       /* the gray code */
   bool forward;        /* left, or down */
} pointing_axis_t;

typedef struct pointing
{
   controller_t base;
   pointing_axis_t h;
   pointing_axis_t v;
   bool use_mouse;
} pointing_t;

RETRO_END_DECLS

#endif
