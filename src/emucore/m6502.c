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

#ifdef DEBUGGER_SUPPORT
#define DISASM_CODE  SYSTEM_ACCESS_CODE
#define DISASM_DATA  SYSTEM_ACCESS_DATA
#define DISASM_WRITE SYSTEM_ACCESS_WRITE
#define DISASM_NONE  SYSTEM_ACCESS_NONE
#else
#define DISASM_CODE  0
#define DISASM_DATA  0
#define DISASM_WRITE 0
#define DISASM_NONE  0
#endif

void m6502_init(m6502_t *cpu)
{
   memset(cpu, 0, sizeof(*cpu));

   cpu->last_break_cycle   = ~(uint64_t)0;
   cpu->last_src_address_s = -1;
   cpu->last_src_address_a = -1;
   cpu->last_src_address_x = -1;
   cpu->last_src_address_y = -1;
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
   const bool developer       = settings_developer(settings);

   /* Clear the execution status flags */
   cpu->execution_status = 0;

   /* Set registers to random or default values */
   cpu->sp = initial_value(system, random, 'S', 0xfd);
   cpu->a  = initial_value(system, random, 'A', 0x00);
   cpu->x  = initial_value(system, random, 'X', 0x00);
   cpu->y  = initial_value(system, random, 'Y', 0x00);
   m6502_set_ps(cpu, initial_value(system, random, 'P', 0x20));

   cpu->icycles = 0;

   /* Load PC from the reset vector */
   cpu->pc  = system_peek(system, 0xfffc, SYSTEM_ACCESS_NONE);
   cpu->pc |= (uint16_t)system_peek(system, 0xfffd, SYSTEM_ACCESS_NONE) << 8;

   cpu->last_address           = 0;
   cpu->last_peek_address      = 0;
   cpu->last_poke_address      = 0;
   cpu->last_peek_base_address = 0;
   cpu->last_poke_base_address = 0;
   cpu->last_src_address_s     = -1;
   cpu->last_src_address_a     = -1;
   cpu->last_src_address_x     = -1;
   cpu->last_src_address_y     = -1;
   cpu->data_address_for_poke  = 0;
   cpu->flags                  = DISASM_NONE;

   cpu->halt_requested             = false;
   cpu->ghost_reads_trap           = settings_get_bool(settings, "dbg.ghostreadstrap");
   cpu->read_from_write_port_break =
      developer && settings_get_bool(settings, "dev.rwportbreak");
   cpu->write_to_read_port_break   =
      developer && settings_get_bool(settings, "dev.wrportbreak");
   cpu->log_breaks                 = settings_get_bool(settings, "dbg.logbreaks");
   cpu->log_trace                  = settings_get_bool(settings, "dbg.logtrace");

   cpu->last_break_cycle = ~(uint64_t)0;
}

/* The TIA holds the CPU until the line is over: move the clock there. */
#define handle_halt(cpu) \
   ((void)((cpu)->halt_requested \
      ? (tia_on_halt((cpu)->system->tia), (cpu)->halt_requested = false) : false))

CPU_INLINE uint8_t cpu_peek(m6502_t *cpu, uint16_t address, system_access_flags_t flags)
{
   uint8_t result;

   handle_halt(cpu);

   /* Keep track of distinct accesses, for the autodetection of paddles */
   if (address != cpu->last_address)
   {
      ++cpu->number_of_distinct_accesses;
      cpu->last_address = address;
   }
   ++cpu->system->cycles;
   ++cpu->icycles;
   cpu->flags = flags;
   result     = system_peek(cpu->system, address, flags);
   cpu->last_peek_address = address;

#ifdef DEBUGGER_SUPPORT
   if (cpu->peeked)
      cpu->peeked(cpu->hook_data, address, flags);
#endif

   return result;
}

CPU_INLINE void cpu_poke(m6502_t *cpu, uint16_t address, uint8_t value,
                         system_access_flags_t flags)
{
   if (address != cpu->last_address)
   {
      ++cpu->number_of_distinct_accesses;
      cpu->last_address = address;
   }
   ++cpu->system->cycles;
   ++cpu->icycles;
   system_poke(cpu->system, address, value, flags);
   cpu->last_poke_address = address;

#ifdef DEBUGGER_SUPPORT
   if (cpu->poked)
      cpu->poked(cpu->hook_data, address);
#endif
}

static void interrupt_handler(m6502_t *cpu)
{
   system_t *system = cpu->system;

   /* Handle the interrupt */
   if ((cpu->execution_status & M6502_MASKABLE_INTERRUPT_BIT) && !cpu->i)
   {
      system->cycles += 7;
      system_poke(system, 0x0100 + cpu->sp--, (cpu->pc - 1) >> 8, SYSTEM_ACCESS_NONE);
      system_poke(system, 0x0100 + cpu->sp--, (cpu->pc - 1) & 0x00ff, SYSTEM_ACCESS_NONE);
      system_poke(system, 0x0100 + cpu->sp--, m6502_ps(cpu) & (~0x10), SYSTEM_ACCESS_NONE);
      cpu->d   = false;
      cpu->i   = true;
      cpu->pc  = system_peek(system, 0xFFFE, SYSTEM_ACCESS_NONE);
      cpu->pc |= (uint16_t)system_peek(system, 0xFFFF, SYSTEM_ACCESS_NONE) << 8;
   }
   else if (cpu->execution_status & M6502_NONMASKABLE_INTERRUPT_BIT)
   {
      system->cycles += 7;
      system_poke(system, 0x0100 + cpu->sp--, (cpu->pc - 1) >> 8, SYSTEM_ACCESS_NONE);
      system_poke(system, 0x0100 + cpu->sp--, (cpu->pc - 1) & 0x00ff, SYSTEM_ACCESS_NONE);
      system_poke(system, 0x0100 + cpu->sp--, m6502_ps(cpu) & (~0x10), SYSTEM_ACCESS_NONE);
      cpu->d   = false;
      cpu->pc  = system_peek(system, 0xFFFA, SYSTEM_ACCESS_NONE);
      cpu->pc |= (uint16_t)system_peek(system, 0xFFFB, SYSTEM_ACCESS_NONE) << 8;
   }

   /* Clear the interrupt bits in the execution status */
   cpu->execution_status &= ~(M6502_MASKABLE_INTERRUPT_BIT | M6502_NONMASKABLE_INTERRUPT_BIT);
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
#define peek(address, flags)        cpu_peek(cpu, address, flags)
#define poke(address, value, flags) cpu_poke(cpu, address, value, flags)

static void set_message(dispatch_result_t *result, const char *message)
{
   size_t length = strlen(message);

   if (length >= sizeof(result->message))
      length = sizeof(result->message) - 1;
   memcpy(result->message, message, length);
   result->message[length] = '\0';
}

void m6502_raise_fatal(m6502_t *cpu, const char *message)
{
   size_t length = strlen(message);

   if (length >= sizeof(cpu->fatal_message))
      length = sizeof(cpu->fatal_message) - 1;
   memcpy(cpu->fatal_message, message, length);
   cpu->fatal_message[length] = '\0';

   cpu->execution_status |= M6502_FATAL_ERROR_BIT;
}

CPU_INLINE void execute(m6502_t *cpu, uint64_t cycles, dispatch_result_t *result)
{
   system_t *system              = cpu->system;
   const uint64_t previous_cycles = system->cycles;
   uint64_t current_cycles        = 0;

   /* Clear all of the execution status bits except for the fatal error bit */
   cpu->execution_status = 0;

   /* Loop until execution is stopped or a fatal error occurs */
   for (;;)
   {
      while (!cpu->execution_status && current_cycles < cycles)
      {
         uint16_t operandAddress = 0, intermediateAddress = 0;
         uint8_t operand = 0;
#ifdef DEBUGGER_SUPPORT
         uint16_t old_pc;

         if (cpu->before_instruction)
         {
            const enum m6502_hook_result hooked =
               cpu->before_instruction(cpu->hook_data, result, current_cycles);

            if (hooked == M6502_HOOK_RETURN)
               return;
            if (hooked == M6502_HOOK_FATAL)
            {
               cpu->data_address_for_poke = 0;
               cpu->icycles               = 0;
               cpu->execution_status     |= M6502_FATAL_ERROR_BIT;
               current_cycles             = system->cycles - previous_cycles;
               continue;
            }
         }
         old_pc = PC;
#endif

         cpu->data_address_for_poke = 0;

         /* Reset the data poke address pointer */
         cpu->icycles = 0;

         /* This address represents a code section */
         IR = peek(PC++, DISASM_CODE);

         /* Call code to execute the instruction */
         switch (IR)
         {
            /* 6502 instruction emulation is generated by an M4 macro file */
#include "M6502.ins"

            default:
               /* Oops, illegal instruction executed so set fatal error flag */
               cpu->execution_status |= M6502_FATAL_ERROR_BIT;
               set_message(result, "invalid instruction");
         }

         /* The instruction variables aren't all used by every instruction. */
         (void)operandAddress;
         (void)intermediateAddress;
         (void)operand;

#ifdef DEBUGGER_SUPPORT
         if (!(cpu->execution_status & M6502_FATAL_ERROR_BIT) && cpu->after_instruction
               && cpu->after_instruction(cpu->hook_data, result, current_cycles, old_pc))
            return;
#endif

         current_cycles = system->cycles - previous_cycles;

#ifdef DEBUGGER_SUPPORT
         if (cpu->step_state_by_instruction)
         {
            /* Check out M6502_execute for an explanation. */
            handle_halt(cpu);

            tia_update_emulation(system->tia);
            m6532_update_emulation(system->riot);
         }
#endif
      }

      /* See if we need to handle an interrupt */
      if ((cpu->execution_status & M6502_MASKABLE_INTERRUPT_BIT) ||
          (cpu->execution_status & M6502_NONMASKABLE_INTERRUPT_BIT))
      {
         /* Yes, so handle the interrupt */
         interrupt_handler(cpu);
      }

      /* See if a fatal error has occurred */
      if (cpu->execution_status & M6502_FATAL_ERROR_BIT)
      {
         /* Yes, so answer that something when wrong */
         if (cpu->fatal_message[0])
         {
            set_message(result, cpu->fatal_message);
            cpu->fatal_message[0] = '\0';
         }
         dispatch_result_set_fatal(result, current_cycles);
         return;
      }

      /* See if execution has been stopped */
      if (cpu->execution_status & M6502_STOP_EXECUTION_BIT)
      {
         /* Yes, so answer that everything finished fine */
         dispatch_result_set_ok(result, current_cycles);
         return;
      }

      if (current_cycles >= cycles)
      {
         dispatch_result_set_ok(result, current_cycles);
         return;
      }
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

bool m6502_execute(m6502_t *cpu, uint64_t cycles, dispatch_result_t *result)
{
   dispatch_result_t own_result;

   if (!result)
   {
      result = &own_result;
      dispatch_result_init(result);
   }

   execute(cpu, cycles, result);

#ifdef DEBUGGER_SUPPORT
   /* Debugger hack: this ensures that stepping a "STA WSYNC" will actually
      end at the beginning of the next line (otherwise, the next instruction
      would be stepped in order for the halt to take effect). This would
      trip up developers. We risk no issues by doing this as long as halt is
      idempotent. */
   handle_halt(cpu);
#endif

   /* Make sure that the hardware state matches the current system clock.
      This is necessary to maintain a consistent state for the debugger
      after stepping and to make sure that audio samples are generated for
      the whole timeslice. */
   tia_update_emulation(cpu->system->tia);
   m6532_update_emulation(cpu->system->riot);

   return dispatch_result_is_success(result);
}

bool m6502_save(const m6502_t *cpu, serializer_t *out)
{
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
   /* Indicates the last address(es) which was accessed */
   serializer_put_short(out, cpu->last_address);
   serializer_put_short(out, cpu->last_peek_address);
   serializer_put_short(out, cpu->last_poke_address);
   serializer_put_short(out, cpu->data_address_for_poke);
   serializer_put_int(out, cpu->last_src_address_s);
   serializer_put_int(out, cpu->last_src_address_a);
   serializer_put_int(out, cpu->last_src_address_x);
   serializer_put_int(out, cpu->last_src_address_y);
   serializer_put_byte(out, (uint8_t)cpu->flags);

   serializer_put_bool(out, cpu->halt_requested);
   serializer_put_long(out, cpu->last_break_cycle);

   return serializer_ok(out);
}

bool m6502_load(m6502_t *cpu, serializer_t *in)
{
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
   cpu->last_address          = serializer_get_short(in);
   cpu->last_peek_address     = serializer_get_short(in);
   cpu->last_poke_address     = serializer_get_short(in);
   cpu->data_address_for_poke = serializer_get_short(in);
   cpu->last_src_address_s    = (int32_t)serializer_get_int(in);
   cpu->last_src_address_a    = (int32_t)serializer_get_int(in);
   cpu->last_src_address_x    = (int32_t)serializer_get_int(in);
   cpu->last_src_address_y    = (int32_t)serializer_get_int(in);
   cpu->flags                 = serializer_get_byte(in);

   cpu->halt_requested   = serializer_get_bool(in);
   cpu->last_break_cycle = serializer_get_long(in);

   return serializer_ok(in);
}
