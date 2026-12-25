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

#ifndef CART_E7_H
#define CART_E7_H

#include <stddef.h>
#include <stdint.h>

#include <boolean.h>
#include <retro_common_api.h>

#include "cartridge.h"

/*
  E7 by M Network: banks of 2K in the first segment, one of which is 1K of RAM,
  and 256 bytes of RAM out of four more banks in the second one, which else
  always shows the last bank.
*/

RETRO_BEGIN_DECLS

#define CART_E7_BANK_SIZE 2048
#define CART_E7_RAM_SIZE  2048

typedef struct cart_e7
{
   cartridge_t base;

   uint8_t *image;
   size_t size;
   uint16_t current_bank[2];
   uint16_t current_ram;       /* the bank of 256 bytes */
   uint16_t ram_bank;          /* the bank that is RAM, the last one */
   uint8_t ram[CART_E7_RAM_SIZE];
} cart_e7_t;

extern const cartridge_ops_t cart_e7_ops;

void cart_e7_bank_ram(cart_e7_t *cart, uint16_t bank);

RETRO_END_DECLS

#endif
