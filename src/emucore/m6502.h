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

#include "dispatch_result.h"
#include "serializer.h"
#include "system.h"

RETRO_BEGIN_DECLS

/**
  The 6507 of the 2600: a 6502 with 13 address lines and no interrupt pins,
  emulated one bus access at a time.
*/

#define M6502_STOP_EXECUTION_BIT        0x01
#define M6502_FATAL_ERROR_BIT           0x02
#define M6502_MASKABLE_INTERRUPT_BIT    0x04
#define M6502_NONMASKABLE_INTERRUPT_BIT 0x08

/* What the debugger hook that runs before each instruction decided. */
enum m6502_hook_result
{
   M6502_HOOK_CONTINUE,
   M6502_HOOK_RETURN,     /* leave m6502_execute, the result is filled in */
   M6502_HOOK_FATAL       /* the message of the result is filled in        */
};

struct m6502;

/* The settings the CPU reads when it is reset. */
typedef struct m6502_config
{
   /* Start with random contents of the registers. */
   bool random_sp;
   bool random_a;
   bool random_x;
   bool random_y;
   bool random_ps;
   /* Debugger: also trap reads the CPU does without using the value, and
      stop on accesses to the wrong half of cartridge RAM. */
   bool ghost_reads_trap;
   bool read_from_write_port_break;
   bool write_to_read_port_break;
   bool log_breaks;
   bool log_trace;
} m6502_config_t;

typedef struct m6502
{
   system_t *system;

   /* Called with 'host' on reset; may be NULL. */
   void (*config)(void *host, m6502_config_t *config);
   void *host;

   /* Debugger hooks, called with 'host'; all may be NULL. */
   enum m6502_hook_result (*before_instruction)(void *host, dispatch_result_t *result,
                                                uint64_t current_cycles);
   /* Returns whether to leave m6502_execute. */
   bool (*after_instruction)(void *host, dispatch_result_t *result,
                             uint64_t current_cycles, uint16_t old_pc);
   void (*peeked)(void *host, uint16_t address, system_access_flags_t flags);
   void (*poked)(void *host, uint16_t address);

   uint64_t last_break_cycle;

   /* Why the program can't go on, if a device found out. */
   char fatal_message[128];

   uint32_t number_of_distinct_accesses;

   /* Where the value in a register came from, or -1. */
   int32_t last_src_address_s;
   int32_t last_src_address_a;
   int32_t last_src_address_x;
   int32_t last_src_address_y;

   uint16_t pc;
   uint16_t last_address;
   uint16_t last_peek_address;
   uint16_t last_poke_address;
   uint16_t last_peek_base_address;
   uint16_t last_poke_base_address;
   /* Access flags of the last read; none means the value wasn't used. */
   uint16_t flags;
   /* Where the value being written was read from. */
   uint16_t data_address_for_poke;

   uint8_t execution_status;
   uint8_t a;
   uint8_t x;
   uint8_t y;
   uint8_t sp;
   uint8_t ir;
   /* Cycles of the last instruction. */
   uint8_t icycles;

   bool n;
   bool v;
   bool b;
   bool d;
   bool i;
   bool not_z;
   bool c;

   /* WSYNC was written: the next bus access waits for the end of the line. */
   bool halt_requested;

   bool ghost_reads_trap;
   bool read_from_write_port_break;
   bool write_to_read_port_break;
   /* Debugger: have TIA and RIOT catch up after every instruction. */
   bool step_state_by_instruction;
   bool log_breaks;
   bool log_trace;
} m6502_t;

void m6502_init(m6502_t *cpu);

#define m6502_install(cpu, sys) ((void)((cpu)->system = (sys)))

void m6502_reset(m6502_t *cpu);

#define m6502_irq(cpu) ((void)((cpu)->execution_status |= M6502_MASKABLE_INTERRUPT_BIT))
#define m6502_nmi(cpu) ((void)((cpu)->execution_status |= M6502_NONMASKABLE_INTERRUPT_BIT))

/* Have the CPU wait for the TIA to finish the line. */
#define m6502_request_halt(cpu)       ((void)((cpu)->halt_requested = true))
#define m6502_clear_halt_request(cpu) ((void)((cpu)->halt_requested = false))

/* Have m6502_execute return after the current instruction. */
#define m6502_stop(cpu) ((void)((cpu)->execution_status |= M6502_STOP_EXECUTION_BIT))

/**
  For the devices: the program did something there is no way to go on from.
  The CPU stops after the current instruction, with 'message' in the result.
*/
void m6502_raise_fatal(m6502_t *cpu, const char *message);

#define m6502_fatal_error(cpu) (((cpu)->execution_status & M6502_FATAL_ERROR_BIT) != 0)

#define m6502_last_was_ghost_peek(cpu) ((cpu)->flags == 0)

/**
  Run instructions until 'cycles' are used up, m6502_stop is called or an
  error occurs, then have TIA and RIOT catch up. 'result' may be NULL;
  returns whether the run ended without an error.
*/
bool m6502_execute(m6502_t *cpu, uint64_t cycles, dispatch_result_t *result);

/* The status register as the program sees it. */
uint8_t m6502_ps(const m6502_t *cpu);
void m6502_set_ps(m6502_t *cpu, uint8_t ps);

bool m6502_save(const m6502_t *cpu, serializer_t *out);
bool m6502_load(m6502_t *cpu, serializer_t *in);

RETRO_END_DECLS

#endif /* M6502_H */
