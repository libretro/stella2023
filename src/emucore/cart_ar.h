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

#ifndef CART_AR_H
#define CART_AR_H

#include <stddef.h>
#include <stdint.h>

#include <boolean.h>
#include <retro_common_api.h>

#include "cartridge.h"

/*
  The Supercharger by Arcadia: 6K of RAM that is loaded from tape, and 2K of
  ROM, in two segments of 2K. A small program stands in for its BIOS.
*/

RETRO_BEGIN_DECLS

#define CART_AR_BANK_SIZE 2048
#define CART_AR_RAM_SIZE  (3 * CART_AR_BANK_SIZE)

typedef struct cart_ar
{
   cartridge_t base;

   uint8_t *loads;               /* all of the tape, 8448 bytes each */
   size_t size;                  /* of them */

   uint32_t offset[2];           /* of what each segment shows in the memory */
   uint32_t distinct_accesses;   /* when the hold register was set */
   uint16_t current_bank;
   uint8_t num_loads;
   uint8_t data_hold;            /* what will be written */
   bool write_enabled;
   bool write_pending;
   bool power;

   uint8_t memory[4 * CART_AR_BANK_SIZE];  /* the RAM, and then the ROM */
   uint8_t header[256];          /* of the current load */
} cart_ar_t;

extern const cartridge_ops_t cart_ar_ops;

RETRO_END_DECLS

#endif
