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
#include <string.h>

#include <retro_inline.h>

#include "logger.h"
#include "m6502.h"
#include "m6532.h"
#include "tia.h"

#if defined(__GNUC__)
#define CPU_INLINE static __inline__ __attribute__((always_inline))
#elif defined(_MSC_VER)
#define CPU_INLINE static __forceinline
#else
#define CPU_INLINE static INLINE
#endif

void m6502_init(m6502_t *cpu)
{
   memset(cpu, 0, sizeof(*cpu));
}

uint8_t m6502_ps(const m6502_t *cpu)
{
   uint8_t ps = 0x20;

   if (cpu->n)      ps |= 0x80;
   if (cpu->v)      ps |= 0x40;
   if (cpu->b)      ps |= 0x10;
   if (cpu->d)      ps |= 0x08;
   if (cpu->i)      ps |= 0x04;
   if (!cpu->not_z) ps |= 0x02;
   if (cpu->c)      ps |= 0x01;

   return ps;
}

void m6502_set_ps(m6502_t *cpu, uint8_t ps)
{
   cpu->n     = (ps & 0x80) != 0;
   cpu->v     = (ps & 0x40) != 0;
   cpu->b     = true;        /* The 6507's B flag is always true */
   cpu->d     = (ps & 0x08) != 0;
   cpu->i     = (ps & 0x04) != 0;
   cpu->not_z = !(ps & 0x02);
   cpu->c     = (ps & 0x01) != 0;
}

/* What a register starts with: something random if its letter is among those
   of the setting, as a capital or not */
static uint8_t initial_value(system_t *system, const char *letters, char letter,
                             uint8_t otherwise)
{
   return strchr(letters, letter) || strchr(letters, letter + ('a' - 'A')) ?
      (uint8_t)rng_next(system->rng) : otherwise;
}

void m6502_reset(m6502_t *cpu)
{
   system_t *system           = cpu->system;
   const settings_t *settings = system->host.settings;
   const char *random         = settings_mode_get(settings, "cpurandom");

   /* Clear the execution status flags */
   cpu->execution_status = 0;

   /* Set registers to random or default values */
   cpu->sp = initial_value(system, random, 'S', 0xfd);
   cpu->a  = initial_value(system, random, 'A', 0x00);
   cpu->x  = initial_value(system, random, 'X', 0x00);
   cpu->y  = initial_value(system, random, 'Y', 0x00);
   m6502_set_ps(cpu, initial_value(system, random, 'P', 0x20));

   /* Load PC from the reset vector */
   cpu->pc  = system_peek(system, 0xfffc);
   cpu->pc |= (uint16_t)system_peek(system, 0xfffd) << 8;

   cpu->last_address   = 0;
   cpu->halt_requested = false;
}

/* The TIA holds the CPU until the line is over: move the clock there. */
#define handle_halt(cpu) \
   ((void)((cpu)->halt_requested \
      ? (tia_on_halt((cpu)->system->tia), (cpu)->halt_requested = false) : false))

CPU_INLINE uint8_t cpu_peek(m6502_t *cpu, uint16_t address)
{
   const system_page_access_t *access;

   handle_halt(cpu);

   /* Keep track of distinct accesses, for the autodetection of paddles */
   if (address != cpu->last_address)
   {
      ++cpu->number_of_distinct_accesses;
      cpu->last_address = address;
   }
   ++cpu->system->cycles;
   access = system_get_page_access(cpu->system, address);
   if (access->direct_peek_base)
      return cpu->system->data_bus_state = access->direct_peek_base[address & SYSTEM_PAGE_MASK];
   return system_peek(cpu->system, address);
}

CPU_INLINE void cpu_poke(m6502_t *cpu, uint16_t address, uint8_t value)
{
   if (address != cpu->last_address)
   {
      ++cpu->number_of_distinct_accesses;
      cpu->last_address = address;
   }
   ++cpu->system->cycles;
   system_poke(cpu->system, address, value);
}

/* The names the instructions are written with. */
#define A    (cpu->a)
#define X    (cpu->x)
#define Y    (cpu->y)
#define SP   (cpu->sp)
#define IR   (cpu->ir)
#define PC   (cpu->pc)
#define N    (cpu->n)
#define V    (cpu->v)
#define B    (cpu->b)
#define D    (cpu->d)
#define I    (cpu->i)
#define notZ (cpu->not_z)
#define C    (cpu->c)
#define peek(address)        cpu_peek(cpu, address)
#define poke(address, value) cpu_poke(cpu, address, value)

void m6502_raise_fatal(m6502_t *cpu, const char *message)
{
   logger_error(message);
   cpu->execution_status |= M6502_FATAL_ERROR_BIT;
}

static void execute(m6502_t *cpu)
{
   const system_t *system = cpu->system;

   /* Loop until the line ends, execution is stopped or a fatal error occurs */
   while (!cpu->execution_status && system->cycles < cpu->line_end)
   {
      uint16_t operandAddress = 0, intermediateAddress = 0;
      uint8_t operand = 0;

      IR = peek(PC++);

      /* Call code to execute the instruction */
      switch (IR)
      {
         /* 6502 instruction emulation is generated by an M4 macro file */
#include "M6502.ins"

         default:
            if (system->autodetect)
               cpu->execution_status |= M6502_FATAL_ERROR_BIT;
            else
               m6502_raise_fatal(cpu, "The program has run into an invalid instruction");
      }

      /* The instruction variables aren't all used by every instruction. */
      (void)operandAddress;
      (void)intermediateAddress;
      (void)operand;
   }
}

#undef A
#undef X
#undef Y
#undef SP
#undef IR
#undef PC
#undef N
#undef V
#undef B
#undef D
#undef I
#undef notZ
#undef C
#undef peek
#undef poke

bool m6502_execute(m6502_t *cpu, uint64_t cycles)
{
   system_t *system   = cpu->system;
   const uint64_t end = system->cycles + cycles;

   cpu->execution_status = 0;

   /* The TIA may shorten the line, which doesn't matter here */
   while (!cpu->execution_status && system->cycles < end)
   {
      cpu->line_end = end;
      execute(cpu);
   }

   tia_update_emulation(system->tia);
   m6532_update_emulation(system->riot);

   return !(cpu->execution_status & M6502_FATAL_ERROR_BIT);
}

bool m6502_execute_lines(m6502_t *cpu, uint64_t cycles)
{
   system_t *system   = cpu->system;
   const uint64_t end = system->cycles + cycles;

   cpu->execution_status = 0;

   while (!cpu->execution_status && system->cycles < end)
   {
      cpu->line_end = system->cycles + tia_cycles_of_line(system->tia);
      if (cpu->line_end > end)
         cpu->line_end = end;

      execute(cpu);

      /* A frame can only end where a line does */
      tia_update_emulation(system->tia);
      m6532_update_emulation(system->riot);
   }

   return !(cpu->execution_status & M6502_FATAL_ERROR_BIT);
}

bool m6502_save(const m6502_t *cpu, serializer_t *out)
{
   int i;

   serializer_put_byte(out, cpu->a);
   serializer_put_byte(out, cpu->x);
   serializer_put_byte(out, cpu->y);
   serializer_put_byte(out, cpu->sp);
   serializer_put_byte(out, cpu->ir);
   serializer_put_short(out, cpu->pc);

   serializer_put_bool(out, cpu->n);
   serializer_put_bool(out, cpu->v);
   serializer_put_bool(out, cpu->b);
   serializer_put_bool(out, cpu->d);
   serializer_put_bool(out, cpu->i);
   serializer_put_bool(out, cpu->not_z);
   serializer_put_bool(out, cpu->c);

   serializer_put_byte(out, cpu->execution_status);

   /* Indicates the number of distinct memory accesses */
   serializer_put_int(out, cpu->number_of_distinct_accesses);
   /* Indicates the last address which was accessed */
   serializer_put_short(out, cpu->last_address);
   /* The layout has room for these: addresses of the last read and write, where
      the values of the registers came from, and how the last read was used */
   serializer_put_short(out, 0);
   serializer_put_short(out, 0);
   serializer_put_short(out, 0);
   for (i = 0; i < 4; i++)
      serializer_put_int(out, 0xffffffff);
   serializer_put_byte(out, 0);

   serializer_put_bool(out, cpu->halt_requested);
   serializer_put_long(out, ~(uint64_t)0);

   return serializer_ok(out);
}

bool m6502_load(m6502_t *cpu, serializer_t *in)
{
   uint8_t skipped[3 * 2 + 4 * 4 + 1];   /* see m6502_save() */

   cpu->a  = serializer_get_byte(in);
   cpu->x  = serializer_get_byte(in);
   cpu->y  = serializer_get_byte(in);
   cpu->sp = serializer_get_byte(in);
   cpu->ir = serializer_get_byte(in);
   cpu->pc = serializer_get_short(in);

   cpu->n     = serializer_get_bool(in);
   cpu->v     = serializer_get_bool(in);
   cpu->b     = serializer_get_bool(in);
   cpu->d     = serializer_get_bool(in);
   cpu->i     = serializer_get_bool(in);
   cpu->not_z = serializer_get_bool(in);
   cpu->c     = serializer_get_bool(in);

   cpu->execution_status = serializer_get_byte(in);

   cpu->number_of_distinct_accesses = serializer_get_int(in);
   cpu->last_address                = serializer_get_short(in);
   serializer_get_byte_array(in, skipped, sizeof(skipped));

   cpu->halt_requested = serializer_get_bool(in);
   serializer_get_long(in);

   return serializer_ok(in);
}
