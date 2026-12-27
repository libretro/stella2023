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
#ifndef M6532_H
#define M6532_H

#include <stdint.h>

#include <boolean.h>
#include <retro_common_api.h>

#include "serializer.h"
#include "system.h"

RETRO_BEGIN_DECLS

/**
  The RIOT of the 2600: 128 bytes of RAM, the two I/O ports the controllers
  and the console switches hang on, and the interval timer.
*/

#define M6532_TIMER_BIT 0x80
#define M6532_PA7_BIT   0x40

#define M6532_RAM_SIZE   0x80

typedef struct m6532
{
   system_t *system;

   /* Cycle the timer was last set at, and the one it is updated to. */
   uint64_t set_timer_cycle;
   uint64_t last_cycle;

   /* Cycles into the current tick, and how many cycles a tick is. */
   uint32_t sub_timer;
   uint32_t divider;

   uint8_t timer;
   /* Data direction and output registers of ports A and B. */
   uint8_t ddra;
   uint8_t ddrb;
   uint8_t out_a;
   uint8_t out_b;
   uint8_t interrupt_flag;
   /* Last value written to each of the timer registers. */
   uint8_t out_timer[4];

   /* The timer wrapped on the cycle that is read or written. */
   bool wrapped_this_cycle;
   /* PA7 raises its flag on the positive edge. */
   bool edge_detect_positive;

   uint8_t ram[M6532_RAM_SIZE];
} m6532_t;

void m6532_init(m6532_t *riot);

void m6532_reset(m6532_t *riot);

/* Read the input devices again, and notice an edge on PA7. */
void m6532_update(m6532_t *riot);

/* Have the timer catch up with the CPU. */
void m6532_update_emulation(m6532_t *riot);

uint8_t m6532_peek(m6532_t *riot, uint16_t address);
void m6532_poke(m6532_t *riot, uint16_t address, uint8_t value);

bool m6532_save(const m6532_t *riot, serializer_t *out);
bool m6532_load(m6532_t *riot, serializer_t *in);

RETRO_END_DECLS

#endif /* M6532_H */
