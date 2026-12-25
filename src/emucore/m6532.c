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

#include "controller.h"
#include "m6532.h"
#include "switches.h"

/* Number of the first accesses of a zero page address that aren't tracked. */
#define ZP_DELAY (1 * 2)

/* What a 7800 leaves in the RAM when it starts a 2600 game. */
static const uint8_t ram_7800[M6532_RAM_SIZE] = {
     0xA9, 0x00, 0xAA, 0x85, 0x01, 0x95, 0x03, 0xE8, 0xE0, 0x2A, 0xD0, 0xF9, 0x85, 0x02, 0xA9, 0x04,
     0xEA, 0x30, 0x23, 0xA2, 0x04, 0xCA, 0x10, 0xFD, 0x9A, 0x8D, 0x10, 0x01, 0x20, 0xCB, 0x04, 0x20,
     0xCB, 0x04, 0x85, 0x11, 0x85, 0x1B, 0x85, 0x1C, 0x85, 0x0F, 0xEA, 0x85, 0x02, 0xA9, 0x00, 0xEA,
     0x30, 0x04, 0x24, 0x03, 0x30, 0x09, 0xA9, 0x02, 0x85, 0x09, 0x8D, 0x12, 0xF1, 0xD0, 0x1E, 0x24,
     0x02, 0x30, 0x0C, 0xA9, 0x02, 0x85, 0x06, 0x8D, 0x18, 0xF1, 0x8D, 0x60, 0xF4, 0xD0, 0x0E, 0x85,
     0x2C, 0xA9, 0x08, 0x85, 0x1B, 0x20, 0xCB, 0x04, 0xEA, 0x24, 0x02, 0x30, 0xD9, 0xA9, 0xFD, 0x85,
     0x08, 0x6C, 0xFC, 0xFF, 0xEA, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
     0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF
   };

void m6532_init(m6532_t *riot)
{
   memset(riot, 0, sizeof(*riot));
   riot->divider = 1;
}

void m6532_reset(m6532_t *riot)
{
   bool console_7800 = false;
   bool ram_random   = false;
   system_t *system  = riot->system;
   rng_t *rng        = system->rng;

   system->host.ram_config(system->host.data, &console_7800, &ram_random);

   /* Initialize the 128 bytes of memory */
   if (console_7800)
      memcpy(riot->ram, ram_7800, sizeof(riot->ram));
   else if (ram_random)
   {
      unsigned i;

      for (i = 0; i < M6532_RAM_SIZE; ++i)
         riot->ram[i] = (uint8_t)rng_next(rng);
   }
   else
      memset(riot->ram, 0, sizeof(riot->ram));

   riot->timer              = rng_next(rng) & 0xff;
   riot->divider            = 1024;
   riot->sub_timer          = 0;
   riot->wrapped_this_cycle = false;

   riot->set_timer_cycle = 0;
   riot->last_cycle      = 0;

   /* Zero the I/O registers */
   riot->ddra  = 0x00;
   riot->ddrb  = 0x00;
   riot->out_a = 0x00;
   riot->out_b = 0x00;

   /* Zero the timer registers */
   memset(riot->out_timer, 0x00, sizeof(riot->out_timer));

   /* Zero the interrupt flag register and mark D7 as invalid */
   riot->interrupt_flag = 0x00;

   /* Edge-detect set to negative (high to low) */
   riot->edge_detect_positive = false;

   /* Let the controllers know about the reset */
   controller_reset(system->left);
   controller_reset(system->right);

#ifdef DEBUGGER_SUPPORT
   memset(riot->ram_access_base, 0, sizeof(riot->ram_access_base));
   memset(riot->stack_access_base, 0, sizeof(riot->stack_access_base));
   memset(riot->io_access_base, 0, sizeof(riot->io_access_base));
   memset(riot->ram_access_counter, 0, sizeof(riot->ram_access_counter));
   memset(riot->stack_access_counter, 0, sizeof(riot->stack_access_counter));
   memset(riot->io_access_counter, 0, sizeof(riot->io_access_counter));
   memset(riot->zp_access_delay, ZP_DELAY, sizeof(riot->zp_access_delay));
#endif
}

void m6532_update(m6532_t *riot)
{
   const system_t *system = riot->system;
   /* Pin four of the left controller is wired to PA7 */
   const bool *pa7        = &system->left->digital[CONTROLLER_PIN_FOUR];
   const bool prev_pa7    = *pa7;

   controller_update(system->left);
   controller_update(system->right);
   switches_update(system->switches);

   /* PA7 Flag is set on active transition in appropriate direction */
   if (prev_pa7 != *pa7 && *pa7 == riot->edge_detect_positive)
      riot->interrupt_flag |= M6532_PA7_BIT;
}

void m6532_update_emulation(m6532_t *riot)
{
   const uint64_t system_cycles = riot->system->cycles;
   uint32_t cycles              = (uint32_t)(system_cycles - riot->last_cycle);
   const uint32_t sub_timer     = riot->sub_timer;

   /* Guard against duplicate updates. */
   if (cycles == 0)
      return;

   riot->wrapped_this_cycle = false;
   riot->sub_timer          = (cycles + riot->sub_timer) % riot->divider;

   if ((riot->interrupt_flag & M6532_TIMER_BIT) == 0)
   {
      const uint32_t timer_ticks = (cycles + sub_timer) / riot->divider;

      if (timer_ticks > riot->timer)
      {
         cycles -= ((riot->timer + 1) * riot->divider - sub_timer);

         riot->wrapped_this_cycle = cycles == 0;
         riot->timer              = 0xFF;
         riot->interrupt_flag    |= M6532_TIMER_BIT;
      }
      else
      {
         riot->timer -= timer_ticks;
         cycles       = 0;
      }
   }

   /* After the wrap the timer counts down every cycle. */
   if ((riot->interrupt_flag & M6532_TIMER_BIT) != 0)
   {
      riot->timer              = (riot->timer - cycles) & 0xFF;
      riot->wrapped_this_cycle = riot->timer == 0xFF;
   }

   riot->last_cycle = system_cycles;

#ifdef DEBUGGER_SUPPORT
   riot->tim_wrapped_on_read  = false;
   riot->tim_wrapped_on_write = false;
#endif
}

static uint8_t read_port_a(const system_t *system)
{
   const uint8_t left = controller_read_port(system->left);

   return (uint8_t)((left << 4) | controller_read_port(system->right));
}

uint8_t m6532_peek(m6532_t *riot, uint16_t address)
{
   m6532_update_emulation(riot);

   /* A9 distinguishes I/O registers from RAM */
   if ((address & 0x0200) == 0x0000)
      return riot->ram[address & 0x007f];

   switch (address & 0x07)
   {
      case 0x00:    /* SWCHA - Port A I/O Register (Joystick) */
         return (riot->out_a | ~riot->ddra) & read_port_a(riot->system);

      case 0x01:    /* SWACNT - Port A Data Direction Register */
         return riot->ddra;

      case 0x02:    /* SWCHB - Port B I/O Register (Console switches) */
         return (riot->out_b | ~riot->ddrb)
            & (riot->system->switches->value | riot->ddrb);

      case 0x03:    /* SWBCNT - Port B Data Direction Register */
         return riot->ddrb;

      case 0x04:    /* INTIM - Timer Output */
      case 0x06:
         /* Timer Flag is always cleared when accessing INTIM */
         if (!riot->wrapped_this_cycle)
            riot->interrupt_flag &= ~M6532_TIMER_BIT;
#ifdef DEBUGGER_SUPPORT
         riot->tim_wrapped_on_read = riot->wrapped_this_cycle;
         riot->tim_read_cycles    += 7;
#endif
         return riot->timer;

      default:      /* TIMINT/INSTAT - Interrupt Flag */
      {
         /* PA7 Flag is always cleared after accessing TIMINT */
         const uint8_t result = riot->interrupt_flag;

         riot->interrupt_flag &= ~M6532_PA7_BIT;
#ifdef DEBUGGER_SUPPORT
         riot->tim_read_cycles += 7;
#endif
         return result;
      }
   }
}

static void set_timer_register(m6532_t *riot, uint8_t value, uint8_t interval)
{
   static const uint32_t divider[4] = { 1, 8, 64, 1024 };

   riot->divider             = divider[interval];
   riot->out_timer[interval] = value;

   riot->timer     = value;
   riot->sub_timer = riot->divider - 1;

   /* Interrupt timer flag is cleared (and invalid) when writing to the
      timer */
   if (!riot->wrapped_this_cycle)
      riot->interrupt_flag &= ~M6532_TIMER_BIT;
#ifdef DEBUGGER_SUPPORT
   riot->tim_wrapped_on_write = riot->wrapped_this_cycle;
#endif

   riot->set_timer_cycle = riot->system->cycles;
}

/*
  When a bit in the DDR is set as input, +5V is placed on its output pin.
  When it's set as output, either +5V or 0V (depending on the contents of
  SWCHA) will be placed on the output pin. The standard macros for the
  AtariVox and SaveKey use this fact to send data to the port.
*/
static void set_pin_state(const m6532_t *riot)
{
   const uint8_t pins = (uint8_t)(riot->out_a | ~riot->ddra);

   controller_write_port(riot->system->left, pins >> 4);
   controller_write_port(riot->system->right, pins & 0xf);
}

bool m6532_poke(m6532_t *riot, uint16_t address, uint8_t value)
{
   m6532_update_emulation(riot);

   /* A9 distinguishes I/O registers from RAM */
   if ((address & 0x0200) == 0x0000)
   {
      riot->ram[address & 0x007f] = value;
      return true;
   }

   /* A2 distinguishes I/O registers from the timer; A2 = 1 is write timer,
      A2 = 0 is write I/O */
   if ((address & 0x04) != 0)
   {
      /* A4 = 1 is write timer, A4 = 0 is write edge detect control */
      if ((address & 0x10) != 0)
         set_timer_register(riot, value, address & 0x03);  /* A1A0 determines interval */
      else
         riot->edge_detect_positive = (address & 0x01) != 0;  /* A0 determines direction */
   }
   else
   {
      switch (address & 0x03)
      {
         case 0:     /* SWCHA - Port A I/O Register (Joystick) */
            riot->out_a = value;
            set_pin_state(riot);
            controller_port_written(riot->system->left);
            controller_port_written(riot->system->right);
            break;

         case 1:     /* SWACNT - Port A Data Direction Register */
            riot->ddra = value;
            set_pin_state(riot);
            break;

         case 2:     /* SWCHB - Port B I/O Register (Console switches) */
            riot->out_b = value;
            break;

         default:    /* SWBCNT - Port B Data Direction Register */
            riot->ddrb = value;
            break;
      }
   }
   return true;
}

bool m6532_save(const m6532_t *riot, serializer_t *out)
{
   serializer_put_byte_array(out, riot->ram, sizeof(riot->ram));

   serializer_put_int(out, riot->timer);
   serializer_put_int(out, riot->sub_timer);
   serializer_put_int(out, riot->divider);
   serializer_put_bool(out, riot->wrapped_this_cycle);
   serializer_put_long(out, riot->last_cycle);
   serializer_put_long(out, riot->set_timer_cycle);
#ifdef DEBUGGER_SUPPORT
   serializer_put_int(out, riot->tim_read_cycles);
#endif

   serializer_put_byte(out, riot->ddra);
   serializer_put_byte(out, riot->ddrb);
   serializer_put_byte(out, riot->out_a);
   serializer_put_byte(out, riot->out_b);

   serializer_put_byte(out, riot->interrupt_flag);
   serializer_put_bool(out, riot->edge_detect_positive);
   serializer_put_byte_array(out, riot->out_timer, sizeof(riot->out_timer));

   return serializer_ok(out);
}

bool m6532_load(m6532_t *riot, serializer_t *in)
{
   serializer_get_byte_array(in, riot->ram, sizeof(riot->ram));

   riot->timer              = (uint8_t)serializer_get_int(in);
   riot->sub_timer          = serializer_get_int(in);
   riot->divider            = serializer_get_int(in);
   riot->wrapped_this_cycle = serializer_get_bool(in);
   riot->last_cycle         = serializer_get_long(in);
   riot->set_timer_cycle    = serializer_get_long(in);
#ifdef DEBUGGER_SUPPORT
   riot->tim_read_cycles = (uint16_t)serializer_get_int(in);
#endif

   /* A divider of zero would divide by it. */
   if (riot->divider == 0)
      riot->divider = 1;

   riot->ddra  = serializer_get_byte(in);
   riot->ddrb  = serializer_get_byte(in);
   riot->out_a = serializer_get_byte(in);
   riot->out_b = serializer_get_byte(in);

   riot->interrupt_flag       = serializer_get_byte(in);
   riot->edge_detect_positive = serializer_get_bool(in);
   serializer_get_byte_array(in, riot->out_timer, sizeof(riot->out_timer));

   return serializer_ok(in);
}

#ifdef DEBUGGER_SUPPORT
uint8_t m6532_intim(m6532_t *riot)
{
   m6532_update_emulation(riot);

   return riot->timer;
}

uint8_t m6532_timint(m6532_t *riot)
{
   m6532_update_emulation(riot);

   return riot->interrupt_flag;
}

int32_t m6532_intim_clocks(m6532_t *riot)
{
   m6532_update_emulation(riot);

   /* This method is similar to intim(), except instead of giving the actual
      INTIM value, it will give the current number of CPU clocks since the
      last timer register write */
   return ((riot->interrupt_flag & M6532_TIMER_BIT) != 0)
      ? 1 : (int32_t)(riot->divider - riot->sub_timer);
}

system_access_flags_t m6532_get_access_flags(const m6532_t *riot, uint16_t address)
{
   if (address & M6532_IO_BIT)
      return riot->io_access_base[address & M6532_IO_MASK];
   if (address & M6532_STACK_BIT)
      return riot->stack_access_base[address & M6532_STACK_MASK];
   return riot->ram_access_base[address & M6532_RAM_MASK];
}

void m6532_set_access_flags(m6532_t *riot, uint16_t address, system_access_flags_t flags)
{
   if (flags == SYSTEM_ACCESS_NONE)
      return;

   if (address & M6532_IO_BIT)
      riot->io_access_base[address & M6532_IO_MASK] |= flags;
   else if (riot->zp_access_delay[address & M6532_RAM_MASK])
      /* the first access, either by direct RAM or stack access is assumed
         as initialization */
      riot->zp_access_delay[address & M6532_RAM_MASK]--;
   else if (address & M6532_STACK_BIT)
      riot->stack_access_base[address & M6532_STACK_MASK] |= flags;
   else
      riot->ram_access_base[address & M6532_RAM_MASK] |= flags;
}

void m6532_increase_access_counter(m6532_t *riot, uint16_t address, bool is_write)
{
   if (address & M6532_IO_BIT)
      riot->io_access_counter[(is_write ? M6532_IO_SIZE : 0) + (address & M6532_IO_MASK)]++;
   else if (riot->zp_access_delay[address & M6532_RAM_MASK])
      riot->zp_access_delay[address & M6532_RAM_MASK]--;
   else if (address & M6532_STACK_BIT)
      riot->stack_access_counter[(is_write ? M6532_STACK_SIZE : 0)
                                 + (address & M6532_STACK_MASK)]++;
   else
      riot->ram_access_counter[(is_write ? M6532_RAM_SIZE : 0)
                               + (address & M6532_RAM_MASK)]++;
}
#endif
