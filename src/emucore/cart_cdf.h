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

#ifndef CART_CDF_H
#define CART_CDF_H

#include <boolean.h>
#include <retro_common_api.h>

#include "cart_arm.h"

/*
  CDF and CDFJ, by Chris Walton, Darrell Spice Jr, Fred Quimby and John
  Champeau: 32K of ROM and 8K of RAM. There are 32 streams of display data,
  that LDA # reads from when its operand is the number of one, streams of
  addresses that JMP $0000 goes to, and one to write to.

    $FFF0  write a byte to the stream
    $FFF1  set its position, high byte first
    $FFF2  mode, $x0 to have LDA # and JMP do this, $0x for a digital sample
    $FFF3  call a function

  CDFJ+ has up to 512K of ROM and 32K of RAM, can have LDX # and LDY # do the
  same, and numbers of streams that don't start at 0.
*/

RETRO_BEGIN_DECLS

enum cart_cdf_type
{
   CART_CDF0,
   CART_CDF1,
   CART_CDFJ,
   CART_CDFJ_PLUS
};

typedef struct cart_cdf
{
   cart_arm_t arm;

   /* Where the driver has its tables, in RAM */
   uint16_t pointers;
   uint16_t increments;
   uint16_t waveforms;
   uint16_t fetch_offset;      /* of the number of the first stream, or 0 */

   uint16_t operand_address;   /* of an LDA # that was just read, or CART_CDF_NO_OPERAND */
   uint16_t jump_address;      /* of the byte that a jump reads next, or 0 */
   uint8_t jump_active;        /* bytes left of a jump */
   uint8_t jump_stream;
   uint8_t jump_mask;          /* of what has to be 0 in the operand of a jump */
   uint8_t mode;
   uint8_t amplitude_stream;   /* the music, which comes after all others */
   uint8_t type;               /* enum cart_cdf_type */
   bool ldx_enabled;
   bool ldy_enabled;
} cart_cdf_t;

#define CART_CDF_NO_OPERAND 0xffff

extern const cartridge_ops_t cart_cdf_ops;

/* What the debugger shows */
#define cart_cdf_pointer(cart, stream) \
   cart_arm_get32(&(cart)->arm.ram.bytes[(cart)->pointers + (stream) * 4])
#define cart_cdf_increment(cart, stream) \
   cart_arm_get32(&(cart)->arm.ram.bytes[(cart)->increments + (stream) * 4])
#define cart_cdf_sample(cart) \
   cart_arm_get32(&(cart)->arm.ram.bytes[(cart)->waveforms])
uint32_t cart_cdf_waveform(const cart_cdf_t *cart, unsigned voice);

RETRO_END_DECLS

#endif
