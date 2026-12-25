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

#ifndef CART_DPCP_H
#define CART_DPCP_H

#include <boolean.h>
#include <retro_common_api.h>

#include "cart_arm.h"
#include "md5_text.h"

/*
  DPC+, by Darrell Spice Jr and Fred Quimby, after the chip of Pitfall II: six
  banks of 4K, 4K of display data and a table of 256 notes. Eight fetchers read
  the display data, in $1000 to $1027, and are set in $1028 to $107F.
*/

RETRO_BEGIN_DECLS

#define CART_DPCP_RAM_SIZE     (8 * 1024)
#define CART_DPCP_DISPLAY_SIZE (4 * 1024)

typedef struct cart_dpcp
{
   cart_arm_t arm;

   uint32_t random;                      /* never 0 */
   uint32_t fractional_counters[8];      /* 12 bits and 8 of a fraction */
   uint32_t fractional_low_mask;         /* what a write to the low byte leaves */
   uint16_t counters[8];
   uint16_t music_waveforms[3];
   uint8_t fractional_increments[8];
   uint8_t tops[8];                      /* the window of a fetcher */
   uint8_t bottoms[8];
   uint8_t parameters[8];                /* of functions */
   uint8_t parameter_pointer;
   bool fast_fetch;                      /* LDA # can read registers */
   bool lda_immediate;                   /* and was just read */
   char driver_md5[MD5_TEXT_SIZE];
} cart_dpcp_t;

extern const cartridge_ops_t cart_dpcp_ops;

RETRO_END_DECLS

#endif
