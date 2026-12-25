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

#ifndef CART_CM_H
#define CART_CM_H

#include <stddef.h>
#include <stdint.h>

#include <boolean.h>
#include <retro_common_api.h>

#include "cartridge.h"

/*
  The CompuMate by Spectravideo: 16K of ROM, and 2K of RAM that can take the
  place of the upper half of a bank. It is switched by the port that the
  keyboard is read through.
*/

RETRO_BEGIN_DECLS

#define CART_CM_IMAGE_SIZE (16 * 1024)
#define CART_CM_RAM_SIZE   2048

typedef struct cart_cm
{
   cartridge_t base;

   uint8_t *image;
   uint16_t bank_offset;
   uint8_t swcha;      /* D0 and D1 the bank, D4 no reading of RAM, D5 writing */
   uint8_t column;     /* of the keyboard, that is read next */
   uint8_t ram[CART_CM_RAM_SIZE];
} cart_cm_t;

extern const cartridge_ops_t cart_cm_ops;

RETRO_END_DECLS

#endif
