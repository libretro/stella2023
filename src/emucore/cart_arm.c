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

#include <stdlib.h>
#include <string.h>

#include "cart_arm.h"
#include "m6502.h"

/* What the 32 bit parts of the driver would do, which only the 16 bit parts of
   the program can ask for here */
static uint32_t callback(void *data, uint8_t function, uint32_t voice, uint32_t value)
{
   cart_arm_t *cart = (cart_arm_t*)data;

   if (voice >= 3)
      return 0;

   switch (function)
   {
      case 0:  /* the frequency of a note */
         cart->music_frequencies[voice] = value;
         break;
      case 1:  /* back to the start of the waveform, or of a sample */
         cart->music_counters[voice] = 0;
         break;
      case 2:
         return cart->music_counters[voice];
      case 3:
         cart->waveform_sizes[voice] = (uint8_t)value;
         break;
   }
   return 0;
}

bool cart_arm_set_image(cart_arm_t *cart, const uint8_t *image, size_t size,
                        size_t offset, size_t room)
{
   cart->image = (uint8_t*)calloc(room + CART_ARM_IMAGE_SPARE, 1);
   if (!cart->image)
      return false;

   memcpy(cart->image + offset, image, size);
   cart->shown_image = cart->image + offset;
   cart->shown_size  = size;
   return true;
}

bool cart_arm_start(cart_arm_t *cart, size_t room, uint32_t c_base, uint32_t c_start,
                    uint32_t c_stack, enum thumb_configure configure_for)
{
   cartridge_t *base = &cart->base;
   const bool dev    = cartridge_config_bool(base, CARTRIDGE_DEV_SETTINGS);

   cart->clock_rate = cartridge_clock_rates[0];
   cart->thumb      = thumbulator_new((const uint16_t*)cart->image, cart->ram.half_words,
         (uint32_t)room, c_base, c_start, c_stack,
         dev && cartridge_config_bool(base, CARTRIDGE_ARM_TRAP_FATAL),
         dev ? base->host.config(base->host.data, CARTRIDGE_ARM_CYCLE_FACTOR) / 1000000.0 : 1.0,
         configure_for, callback, cart);
   if (!cart->thumb)
      return false;

   plus_rom_initialize(&base->plus_rom, cart->shown_image, cart->shown_size);
   return true;
}

void cart_arm_free(cartridge_t *base)
{
   cart_arm_t *cart = (cart_arm_t*)base;

   thumbulator_free(cart->thumb);
   free(cart->image);
}

void cart_arm_initial_state(cart_arm_t *cart)
{
   int chip          = THUMB_CHIP_AUTO;
   cartridge_t *base = &cart->base;
   const bool dev    = cartridge_config_bool(base, CARTRIDGE_DEV_SETTINGS);

   cart->bank_offset       = 0;
   cart->audio_cycles      = 0;
   cart->arm_cycles        = 0;
   cart->fractional_clocks = 0.0;
   memset(cart->waveform_sizes, 27, sizeof(cart->waveform_sizes));

   if (dev)
      chip = base->host.config(base->host.data, CARTRIDGE_ARM_CHIP);
   thumbulator_set_chip_type(cart->thumb, chip);
   if (dev)
      thumbulator_set_mam_mode(cart->thumb,
            base->host.config(base->host.data, CARTRIDGE_ARM_MAM_MODE));

   cart->inc_cycles = dev && cartridge_config_bool(base, CARTRIDGE_ARM_INC_CYCLES);
   thumbulator_enable_cycle_count(cart->thumb, dev);
}

void cart_arm_reset(cart_arm_t *cart, uint16_t start_bank)
{
   cartridge_t *base = &cart->base;

   /* The program of the ARM relies on it, so it isn't a matter of chance */
   cartridge_initialize_start_bank(base, start_bank, cart->bank_count, false);
   cart_arm_bank(base, base->start_bank, 0);

   if (plus_rom_is_valid(&base->plus_rom))
      plus_rom_reset(&base->plus_rom);
}

void cart_arm_install(cartridge_t *base)
{
   cartridge_claim_pages(base, 0x1000, 0x1000 + ((cart_arm_t*)base)->window, SYSTEM_PAGE_READ);
   cart_arm_bank(base, base->start_bank, 0);
}

void cart_arm_console_changed(cartridge_t *base, unsigned timing)
{
   cart_arm_t *cart = (cart_arm_t*)base;

   thumbulator_set_console_timing(cart->thumb, timing);
   if (timing < 3)
      cart->clock_rate = cartridge_clock_rates[timing];
}

void cart_arm_call(cart_arm_t *cart, uint8_t function)
{
   uint32_t cycles;
   system_t *system = cart->base.system;

   if (function < 254)
      return;

   cycles           = (uint32_t)(system->cycles - cart->arm_cycles);
   cart->arm_cycles = system->cycles;

   if (thumbulator_run(cart->thumb, &cycles, function == 254))
   {
      if (cart->inc_cycles)
         system->cycles += cycles;
#ifdef DEBUGGER_SUPPORT
      cart->prev_stats  = cart->stats;
      cart->stats       = cart->thumb->stats;
      cart->prev_cycles = cart->cycles;
      cart->cycles      = thumbulator_cycles(cart->thumb);
#endif
   }
   else if (!system->autodetect)
      m6502_raise_fatal(system->cpu, thumbulator_message(cart->thumb));
}

void cart_arm_update_music(cart_arm_t *cart)
{
   const uint64_t now    = cart->base.system->cycles;
   const uint32_t cycles = (uint32_t)(now - cart->audio_cycles);
   const double clocks   = 20000.0 * cycles / cart->clock_rate + cart->fractional_clocks;
   const uint32_t whole  = (uint32_t)clocks;

   cart->audio_cycles      = now;
   cart->fractional_clocks = clocks - (double)whole;
   if (whole)
   {
      cart->music_counters[0] += cart->music_frequencies[0] * whole;
      cart->music_counters[1] += cart->music_frequencies[1] * whole;
      cart->music_counters[2] += cart->music_frequencies[2] * whole;
   }
}

uint8_t cart_arm_mix(const cart_arm_t *cart, const uint32_t waveforms[3])
{
   int i;
   unsigned sum          = 0;
   const uint32_t offset = (uint32_t)(cart->display - cart->ram.bytes);

   for (i = 0; i < 3; i++)
   {
      const uint32_t at = offset + waveforms[i]
                        + (cart->music_counters[i] >> (cart->waveform_sizes[i] & 31));

      if (at < CART_ARM_RAM_SIZE)
         sum += cart->ram.bytes[at];
   }
   return (uint8_t)sum;
}

uint16_t cart_arm_bank_count(const cartridge_t *base)
{
   return ((const cart_arm_t*)base)->bank_count;
}

bool cart_arm_bank(cartridge_t *base, uint16_t which, uint16_t segment)
{
   unsigned address;
   system_page_access_t page;
   cart_arm_t *cart = (cart_arm_t*)base;

   (void)segment;
   if (base->hotspots_locked)
      return false;

   cart->bank_offset = (uint16_t)((which % cart->bank_count) << 12);

   cartridge_page_init(base, &page, SYSTEM_PAGE_READ);
   cartridge_page_records(base, &page, cart->bank_offset + cart->window);
   for (address = 0x1000 + cart->window; address < 0x2000; address += SYSTEM_PAGE_SIZE)
   {
      system_set_page_access(base->system, address, &page);
      page.rom_access_base  += SYSTEM_PAGE_SIZE;
      page.rom_peek_counter += SYSTEM_PAGE_SIZE;
      page.rom_poke_counter += SYSTEM_PAGE_SIZE;
   }

   return base->bank_changed = true;
}

uint16_t cart_arm_get_bank(const cartridge_t *base, uint16_t address)
{
   (void)address;
   return ((const cart_arm_t*)base)->bank_offset >> 12;
}

bool cart_arm_patch(cartridge_t *base, uint16_t address, uint8_t value)
{
   cart_arm_t *cart = (cart_arm_t*)base;

   /* The registers can't be patched */
   address &= CARTRIDGE_ROM_MASK;
   if (address < cart->window)
      return false;

   cart->program[cart->bank_offset + address] = value;
   return base->bank_changed = true;
}

const uint8_t *cart_arm_image(const cartridge_t *base, size_t *size)
{
   const cart_arm_t *cart = (const cart_arm_t*)base;

   *size = cart->shown_size;
   return cart->shown_image;
}

const uint8_t *cart_arm_ram(const cartridge_t *base, size_t *size)
{
   const cart_arm_t *cart = (const cart_arm_t*)base;

   *size = cart->ram_size;
   return cart->ram.bytes;
}

bool cart_arm_save(const cart_arm_t *cart, serializer_t *out)
{
#ifdef DEBUGGER_SUPPORT
   serializer_put_int(out, cart->prev_cycles);
   serializer_put_int(out, cart->prev_stats.instructions);
   serializer_put_int(out, cart->cycles);
   serializer_put_int(out, cart->stats.instructions);
#endif
   if (plus_rom_is_valid(&cart->base.plus_rom) && !plus_rom_save(&cart->base.plus_rom, out))
      return false;

   return serializer_ok(out);
}

bool cart_arm_load(cart_arm_t *cart, serializer_t *in)
{
#ifdef DEBUGGER_SUPPORT
   cart->prev_cycles             = serializer_get_int(in);
   cart->prev_stats.instructions = serializer_get_int(in);
   cart->cycles                  = serializer_get_int(in);
   cart->stats.instructions      = serializer_get_int(in);
#endif
   if (plus_rom_is_valid(&cart->base.plus_rom) && !plus_rom_load(&cart->base.plus_rom, in))
      return false;

   cart_arm_bank(&cart->base, cart->bank_offset >> 12, 0);
   return serializer_ok(in);
}

void cart_arm_save_carried(const cartridge_t *base, serializer_t *out)
{
   const thumbulator_t *thumb = ((const cart_arm_t*)base)->thumb;

   serializer_put_int(out, thumb->t1tcr);
   serializer_put_int(out, thumb->t1tc);
   serializer_put_byte(out, thumb->mamcr);
}

void cart_arm_load_carried(cartridge_t *base, serializer_t *in)
{
   thumbulator_t *thumb   = ((cart_arm_t*)base)->thumb;
   const uint32_t control = serializer_get_int(in);
   const uint32_t count   = serializer_get_int(in);
   const uint8_t mamcr    = serializer_get_byte(in);

   /* An older state ends before them */
   if (serializer_ok(in))
   {
      thumb->t1tcr = control;
      thumb->t1tc  = count;
      thumb->mamcr = mamcr;
   }
}
