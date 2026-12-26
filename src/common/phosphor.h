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

#ifndef PHOSPHOR_H
#define PHOSPHOR_H

#include <stdint.h>

#include <retro_common_api.h>

RETRO_BEGIN_DECLS

/**
  A TV goes on to glow for a moment, which hides that many games show some of
  their objects in every other frame only.

  'glow' says how much of the light is left after a frame.
*/
#define phosphor_glow(percent) ((uint16_t)(((uint32_t)(percent) * 32768 + 99) / 100))

/* Show 'row' in 'out', together with what still glows of 'previous', which is
   replaced by the result. Each byte of a pixel is a color, in any order. */
void phosphor_blend_row(uint16_t glow, const uint32_t *row, uint32_t *previous,
      uint32_t *out, uint32_t width);

RETRO_END_DECLS

#endif /* PHOSPHOR_H */
