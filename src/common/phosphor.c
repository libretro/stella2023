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

#include "phosphor.h"

/* As bytes, so that the compiler does many of them at once */
void phosphor_blend_row(uint16_t glow, const uint32_t *row, uint32_t *previous,
      uint32_t *out, uint32_t width)
{
   uint32_t i;
   const uint8_t *now = (const uint8_t*)row;
   uint8_t *last      = (uint8_t*)previous;
   uint8_t *both      = (uint8_t*)out;

   for (i = 0; i < width * 4; i++)
   {
      const uint16_t twice = (uint16_t)(last[i] * 2);
      const uint8_t left   = (uint8_t)(((uint32_t)twice * glow) >> 16);
      const uint8_t light  = now[i] > left ? now[i] : left;

      last[i] = light;
      both[i] = light;
   }
}
