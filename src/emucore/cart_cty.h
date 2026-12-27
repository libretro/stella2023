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

#ifndef CART_CTY_H
#define CART_CTY_H

#include <stddef.h>
#include <stdint.h>

#include <boolean.h>
#include <retro_common_api.h>

#include "cartridge.h"

/*
  CTY by Chris D. Walton, for Chetiry: seven banks of 4K, 64 bytes of RAM, a
  player for the music that comes behind the ROM, and score tables that are
  kept in the EEPROM of a Harmony cartridge.
*/

RETRO_BEGIN_DECLS

#define CART_CTY_IMAGE_SIZE (32 * 1024)
#define CART_CTY_TUNE_SIZE  (28 * 1024)
#define CART_CTY_RAM_SIZE   64

typedef struct cart_cty
{
   cartridge_t base;

   uint8_t *image;             /* the ROM, and then seven tunes of 4K */
   uint8_t *eeprom;   /* four tables of scores, lent to it */

   uint64_t timeout;           /* when the EEPROM is done, 0 if it isn't busy */
   uint64_t audio_cycles;      /* of the last update */
   double fractional_clocks;
   double clock_rate;

   uint32_t tune_offset;
   uint32_t random_number;
   uint32_t counters[3];
   uint32_t frequencies[3];
   uint16_t bank_offset;
   uint16_t tune_position;
   uint8_t operation;          /* what an access to $1FF4 does */
   bool lda_immediate;         /* the last byte was the opcode of LDA # */
   uint8_t ram[CART_CTY_RAM_SIZE];
} cart_cty_t;

extern const cartridge_ops_t cart_cty_ops;

RETRO_END_DECLS

#endif
