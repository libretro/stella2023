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

#include "cartridge.h"
#include "rng.h"

void cartridge_init(cartridge_t *cart, uint32_t seed, system_device_t *device,
                    const cartridge_host_t *host, const plus_rom_host_t *plus_host)
{
   rng_t rand;
   int i;

   cart->system             = NULL;
   cart->device             = device;
   cart->rom_access_base    = NULL;
   cart->rom_access_counter = NULL;
   cart->host               = *host;
   cart->access_size        = 0;
   cart->start_bank         = 0;
   cart->ram_write_access   = 0;
   cart->ram_read_count     = 0;
   cart->bank_changed       = true;
   cart->hotspots_locked    = false;
   cart->random_hotspots    = false;

   rng_seed(&rand, seed);
   for (i = 0; i < 256; i++)
      cart->write_port_values[i] = (uint8_t)rng_next(&rand);

   plus_rom_init(&cart->plus_rom, plus_host);
}

void cartridge_free(cartridge_t *cart)
{
   plus_rom_free(&cart->plus_rom);
   free(cart->rom_access_base);
   free(cart->rom_access_counter);
   cart->rom_access_base    = NULL;
   cart->rom_access_counter = NULL;
}

bool cartridge_create_access_arrays(cartridge_t *cart, size_t size)
{
   size_t i;

   free(cart->rom_access_base);
   free(cart->rom_access_counter);

   cart->access_size        = (uint32_t)size;
   cart->rom_access_base    = (system_access_flags_t*)malloc(size * sizeof(*cart->rom_access_base));
   cart->rom_access_counter = (system_access_counter_t*)calloc(size * 2,
         sizeof(*cart->rom_access_counter));

   if (!cart->rom_access_base || !cart->rom_access_counter)
      return false;

   for (i = 0; i < size; i++)
      cart->rom_access_base[i] = SYSTEM_ACCESS_ROW;

   return true;
}

uint8_t cartridge_peek_ram(cartridge_t *cart, uint8_t *dest, uint16_t address)
{
   const uint8_t value = cart->write_port_values[address & 0xff];

   /* Reading from the write port triggers an unwanted write, but only in
      normal emulation mode */
#ifdef DEBUGGER_SUPPORT
   if (!cart->hotspots_locked && !cart->system->autodetect)
   {
      /* Recorded here, judged by cartridge_poke_ram() */
      if (cart->ram_read_count < CARTRIDGE_MAX_RAM_READS)
         cart->ram_reads[cart->ram_read_count++] = address;
      *dest = value;
   }
#else
   if (!cart->system->autodetect)
      *dest = value;
#endif

   return value;
}

void cartridge_poke_ram(cartridge_t *cart, uint8_t *dest, uint16_t address, uint8_t value)
{
#ifdef DEBUGGER_SUPPORT
   int i;

   for (i = 0; i < cart->ram_read_count; i++)
   {
      if (cart->ram_reads[i] == address)
      {
         cart->ram_read_count--;
         for (; i < cart->ram_read_count; i++)
            cart->ram_reads[i] = cart->ram_reads[i + 1];
         break;
      }
   }
#else
   (void)cart;
   (void)address;
#endif

   *dest = value;
}

void cartridge_initialize_ram(cartridge_t *cart, uint8_t *ram, size_t size, uint8_t value)
{
   size_t i;

   if (!cartridge_config_bool(cart, CARTRIDGE_RANDOM_RAM))
      memset(ram, value, size);
   else
      for (i = 0; i < size; i++)
         ram[i] = (uint8_t)rng_next(cart->system->rng);
}

uint16_t cartridge_initialize_start_bank(cartridge_t *cart, uint16_t default_bank,
                                         uint16_t bank_count, bool may_be_random)
{
   int bank = cart->host.config(cart->host.data, CARTRIDGE_START_BANK);

   if (may_be_random && cartridge_config_bool(cart, CARTRIDGE_RANDOM_BANK))
      bank = (int)(rng_next(cart->system->rng) % bank_count);
   else
   {
      if (bank < 0)
         bank = default_bank;
      if (bank >= bank_count)
         bank = bank_count - 1;
   }

   return cart->start_bank = (uint16_t)bank;
}
