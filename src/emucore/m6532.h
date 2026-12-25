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
#define M6532_RAM_MASK   (M6532_RAM_SIZE - 1)
#define M6532_STACK_SIZE M6532_RAM_SIZE
#define M6532_STACK_MASK M6532_RAM_MASK
#define M6532_STACK_BIT  0x100
#define M6532_IO_SIZE    0x20
#define M6532_IO_MASK    (M6532_IO_SIZE - 1)
#define M6532_IO_BIT     0x200

/* What is plugged into the chip. */
typedef struct m6532_host
{
   void *data;

   /* Whether the RAM starts as a 7800 leaves it, or else with random
      contents; called on reset. */
   void (*config)(void *data, bool *console_7800, bool *ram_random);

   void (*reset_controllers)(void *data);
   /* Read the input devices again, once per frame. */
   void (*update_inputs)(void *data);
   /* Pin four of the left controller, which is wired to PA7. */
   bool (*pa7)(void *data);

   /* Port A, left controller in the upper four bits; port B. */
   uint8_t (*read_port_a)(void *data);
   uint8_t (*read_port_b)(void *data);
   /* The pins of port A changed; 'swcha' if it was the output register. */
   void (*write_port_a)(void *data, uint8_t pins, bool swcha);
} m6532_host_t;

typedef struct m6532
{
   m6532_host_t host;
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

#ifdef DEBUGGER_SUPPORT
   /* How every byte has been used, and how often. Zero page and stack are
      the same RAM; the first two accesses of a zero page address don't
      count. */
   system_access_flags_t ram_access_base[M6532_RAM_SIZE];
   system_access_flags_t stack_access_base[M6532_STACK_SIZE];
   system_access_flags_t io_access_base[M6532_IO_SIZE];
   system_access_counter_t ram_access_counter[M6532_RAM_SIZE * 2];
   system_access_counter_t stack_access_counter[M6532_STACK_SIZE * 2];
   system_access_counter_t io_access_counter[M6532_IO_SIZE * 2];
   uint8_t zp_access_delay[M6532_RAM_SIZE];

   uint16_t tim_read_cycles;
   bool tim_wrapped_on_read;
   bool tim_wrapped_on_write;
#endif
} m6532_t;

void m6532_init(m6532_t *riot, const m6532_host_t *host);

#define m6532_install(riot, sys) ((void)((riot)->system = (sys)))

void m6532_reset(m6532_t *riot);

/* Read the input devices again, and notice an edge on PA7. */
void m6532_update(m6532_t *riot);

/* Have the timer catch up with the CPU. */
void m6532_update_emulation(m6532_t *riot);

uint8_t m6532_peek(m6532_t *riot, uint16_t address);
bool m6532_poke(m6532_t *riot, uint16_t address, uint8_t value);

bool m6532_save(const m6532_t *riot, serializer_t *out);
bool m6532_load(m6532_t *riot, serializer_t *in);

#ifdef DEBUGGER_SUPPORT
uint8_t m6532_intim(m6532_t *riot);
uint8_t m6532_timint(m6532_t *riot);
int32_t m6532_intim_clocks(m6532_t *riot);
#define m6532_timer_clocks(riot) \
   ((uint32_t)((riot)->system->cycles - (riot)->set_timer_cycle))
#define m6532_reset_tim_read_cycles(riot) ((void)((riot)->tim_read_cycles = 0))

system_access_flags_t m6532_get_access_flags(const m6532_t *riot, uint16_t address);
void m6532_set_access_flags(m6532_t *riot, uint16_t address, system_access_flags_t flags);
void m6532_increase_access_counter(m6532_t *riot, uint16_t address, bool is_write);
#endif

RETRO_END_DECLS

#endif /* M6532_H */
