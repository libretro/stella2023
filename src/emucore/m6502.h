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
#ifndef M6502_H
#define M6502_H

#include <stdint.h>

#include <boolean.h>
#include <retro_common_api.h>

#include "serializer.h"
#include "system.h"

RETRO_BEGIN_DECLS

/**
  The 6507 of the 2600: a 6502 with 13 address lines and no interrupt pins,
  emulated one bus access at a time.
*/

#define M6502_STOP_EXECUTION_BIT        0x01
#define M6502_FATAL_ERROR_BIT           0x02

typedef struct m6502
{
   system_t *system;

   /* When the TIA has to catch up, even if nobody asks it for anything */
   uint64_t line_end;

   uint32_t number_of_distinct_accesses;
   uint16_t pc;
   uint16_t last_address;

   uint8_t execution_status;
   uint8_t a;
   uint8_t x;
   uint8_t y;
   uint8_t sp;
   uint8_t ir;

   bool n;
   bool v;
   bool b;
   bool d;
   bool i;
   bool not_z;
   bool c;

   /* WSYNC was written: the next bus access waits for the end of the line. */
   bool halt_requested;
} m6502_t;

void m6502_init(m6502_t *cpu);

void m6502_reset(m6502_t *cpu);

/* Have the CPU wait for the TIA to finish the line. */
#define m6502_request_halt(cpu)       ((void)((cpu)->halt_requested = true))
#define m6502_clear_halt_request(cpu) ((void)((cpu)->halt_requested = false))

/* Have m6502_execute return after the current instruction. */
#define m6502_stop(cpu) ((void)((cpu)->execution_status |= M6502_STOP_EXECUTION_BIT))

/* Have it ask the TIA again when the line ends. */
#define m6502_look_up(cpu) ((void)((cpu)->line_end = 0))

/**
  For the devices: the program did something there is no way to go on from.
  The CPU stops after the current instruction, and 'message' is logged.
*/
void m6502_raise_fatal(m6502_t *cpu, const char *message);

/**
  Run instructions until 'cycles' are used up, m6502_stop is called or an
  error occurs, then have TIA and RIOT catch up. False if the program can't go
  on after an error.
*/
bool m6502_execute(m6502_t *cpu, uint64_t cycles);
/* The same, but they also catch up at the end of each line. So this stops with the
   instruction that completes a frame, and not with the next one that has to do with
   the TIA. */
bool m6502_execute_lines(m6502_t *cpu, uint64_t cycles);

/* The status register as the program sees it. */
uint8_t m6502_ps(const m6502_t *cpu);
void m6502_set_ps(m6502_t *cpu, uint8_t ps);

bool m6502_save(const m6502_t *cpu, serializer_t *out);
bool m6502_load(m6502_t *cpu, serializer_t *in);

RETRO_END_DECLS

#endif /* M6502_H */
