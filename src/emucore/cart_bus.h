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

#ifndef CART_BUS_H
#define CART_BUS_H

#include <boolean.h>
#include <retro_common_api.h>

#include "cart_arm.h"

/*
  BUS, by Darrell Spice Jr, Chris Walton and Fred Quimby, which came before
  CDF: 32K of ROM and 8K of RAM. After STY in the zero page the cartridge pulls
  bits of the bus low, so that a register of the TIA gets a byte of a stream
  instead. A map says which stream that is for the next few writes to it.

  This was an experiment, whose registers moved from one version to the next.
*/

RETRO_BEGIN_DECLS

#define CART_BUS_RAM_SIZE (8 * 1024)
#define CART_BUS_NUM_MAPS 0x25          /* VSYNC to HMBL */

enum cart_bus_type
{
   CART_BUS0,   /* the first demos, whose driver has 3K */
   CART_BUS1,   /* draconian_20161102 */
   CART_BUS2,   /* 128bus_20170120, 128chronocolour_20170101, parrot_20161231 */
   CART_BUS3    /* rpg_20170616 */
};

typedef struct cart_bus
{
   cart_arm_t arm;

   /* Where the driver has its tables, in RAM */
   uint16_t pointers;
   uint16_t increments;
   uint16_t maps;
   uint16_t waveforms;

   uint16_t overdrive_address;   /* the write that gets a byte of a stream */
   uint16_t sty_address;         /* of the operand of an STY that was just read, or 0 */
   uint16_t jump_address;        /* of the byte that a jump reads next, or 0 */
   uint8_t jump_active;          /* bytes left of a jump */
   uint8_t mode;                 /* $x0 with overdrive, $0x for a digital sample */
   uint8_t type;                 /* enum cart_bus_type */
} cart_bus_t;

extern const cartridge_ops_t cart_bus_ops;

/* What the debugger shows */
#define cart_bus_pointer(cart, stream) \
   cart_arm_get32(&(cart)->arm.ram.bytes[(cart)->pointers + (stream) * 4])
#define cart_bus_increment(cart, stream) \
   cart_arm_get32(&(cart)->arm.ram.bytes[(cart)->increments + (stream) * 4])
#define cart_bus_map(cart, address) \
   cart_arm_get32(&(cart)->arm.ram.bytes[(cart)->maps + (address) * 4])
#define cart_bus_sample(cart) \
   cart_arm_get32(&(cart)->arm.ram.bytes[(cart)->waveforms])
uint32_t cart_bus_waveform(const cart_bus_t *cart, unsigned voice);

RETRO_END_DECLS

#endif
