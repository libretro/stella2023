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

#ifndef TIA_DRAW_COUNTER_DECODES_H
#define TIA_DRAW_COUNTER_DECODES_H

#include <stdint.h>

#include <retro_common_api.h>

RETRO_BEGIN_DECLS

/**
  For each of the eight values of the number/size bits of NUSIZ, and each
  position of the counter of a player or a missile: the copy that starts to be
  drawn there, or zero. The first copy starts at 156 for all of them.
*/
extern const uint8_t draw_counter_decodes[8][160];

RETRO_END_DECLS

#endif
