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

#ifndef CART_4A50_H
#define CART_4A50_H

#include <stddef.h>
#include <stdint.h>

#include <boolean.h>
#include <retro_common_api.h>

#include "cartridge.h"

/*
  4A50 by John Payson: 128K of ROM and 32K of RAM, in segments of 2K, 1.5K and
  256 bytes. The last 256 bytes always show the end of the ROM. There are
  hotspots all over the lower 4K, so that every access there passes through
  here.
*/

RETRO_BEGIN_DECLS

#define CART_4A50_IMAGE_SIZE (128 * 1024)
#define CART_4A50_RAM_SIZE   (32 * 1024)

enum cart_4a50_segment
{
   CART_4A50_LOW = 0,    /* $1000 - $17FF */
   CART_4A50_MIDDLE,     /* $1800 - $1DFF */
   CART_4A50_HIGH,       /* $1E00 - $1EFF */
   CART_4A50_NUM_SEGMENTS
};

typedef struct cart_4a50
{
   cartridge_t base;

   uint8_t *image;
   uint8_t *ram;
   size_t size;           /* of the ROM as it was given */

   /* What each segment shows, and whether that is ROM */
   uint16_t slice[CART_4A50_NUM_SEGMENTS];
   bool is_rom[CART_4A50_NUM_SEGMENTS];

   /* Of the previous access */
   uint8_t last_data;
   uint16_t last_address;
} cart_4a50_t;

extern const cartridge_ops_t cart_4a50_ops;

/* Shows a slice of ROM or RAM in a segment, 2K ones or 256 bytes */
void cart_4a50_map(cart_4a50_t *cart, enum cart_4a50_segment segment, bool rom,
                   uint16_t value);

RETRO_END_DECLS

#endif
