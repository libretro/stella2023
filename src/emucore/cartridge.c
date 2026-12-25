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

#include "cart_4a50.h"
#include "cart_ar.h"
#include "cart_bus.h"
#include "cart_cdf.h"
#include "cart_cm.h"
#include "cart_cty.h"
#include "cart_dpcp.h"
#include "cart_e7.h"
#include "cart_enhanced.h"
#include "cart_mvc.h"
#include "cartridge.h"
#include "rng.h"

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

   if (!settings_mode_get_bool(cart->settings, "ramrandom"))
      memset(ram, value, size);
   else
      for (i = 0; i < size; i++)
         ram[i] = (uint8_t)rng_next(cart->system->rng);
}

uint16_t cartridge_initialize_start_bank(cartridge_t *cart, uint16_t default_bank,
                                         uint16_t bank_count, bool may_be_random)
{
   int bank = cart->wanted_bank;

   if (may_be_random && settings_mode_get_bool(cart->settings, "bankrandom"))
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

const double cartridge_clock_rates[3] = { 1193191.66666667, 1182298.0, 1187500.0 };

void cartridge_page_init(cartridge_t *cart, system_page_access_t *page, uint8_t type)
{
   page->direct_peek_base = NULL;
   page->direct_poke_base = NULL;
   page->rom_access_base  = NULL;
   page->rom_peek_counter = NULL;
   page->rom_poke_counter = NULL;
   page->device           = &cart->device;
   page->type             = type;
}

void cartridge_claim_pages(cartridge_t *cart, unsigned first, unsigned end, uint8_t type)
{
   unsigned address;
   system_page_access_t page;

   cartridge_page_init(cart, &page, type);
   for (address = first; address < end; address += SYSTEM_PAGE_SIZE)
      system_set_page_access(cart->system, address, &page);
}

const cartridge_ops_t *cartridge_ops_for(enum bankswitch_type type)
{
   switch (type)
   {
      case BS_4A50: return &cart_4a50_ops;
      case BS_AR:   return &cart_ar_ops;
      case BS_BUS:  return &cart_bus_ops;
      case BS_CDF:  return &cart_cdf_ops;
      case BS_CM:   return &cart_cm_ops;
      case BS_CTY:  return &cart_cty_ops;
      case BS_DPCP: return &cart_dpcp_ops;
      case BS_E7:   return &cart_e7_ops;
      case BS_MVC:  return &cart_mvc_ops;
      default:      return cart_enhanced_type(type) ? &cart_enhanced_ops : NULL;
   }
}

cartridge_t *cartridge_new(enum bankswitch_type type)
{
   cartridge_t *cart          = NULL;
   const cartridge_ops_t *ops = cartridge_ops_for(type);

   if (ops && (cart = (cartridge_t*)calloc(1, ops->struct_size)))
   {
      cart->ops    = ops;
      cart->name   = ops->name;
      cart->scheme = type;
   }
   return cart;
}

void cartridge_delete(cartridge_t *cart)
{
   if (!cart)
      return;

   cart->ops->free(cart);
   plus_rom_free(&cart->plus_rom);
   free(cart->rom_access_base);
   free(cart->rom_access_counter);
   free(cart);
}

static uint8_t device_peek(void *data, uint16_t address)
{
   cartridge_t *cart = (cartridge_t*)data;

   return cart->ops->peek(cart, address);
}

static bool device_poke(void *data, uint16_t address, uint8_t value)
{
   cartridge_t *cart = (cartridge_t*)data;

   return cart->ops->poke(cart, address, value);
}

static void device_install(void *data, system_t *system)
{
   cartridge_t *cart = (cartridge_t*)data;

   cart->system = system;
   cart->ops->install(cart);
}

static void device_reset(void *data)
{
   cartridge_t *cart = (cartridge_t*)data;

   cart->ops->reset(cart);
}

static void device_console_changed(void *data, unsigned timing)
{
   cartridge_t *cart = (cartridge_t*)data;

   if (cart->ops->console_changed)
      cart->ops->console_changed(cart, timing);
}

static bool device_save(void *data, serializer_t *out)
{
   const cartridge_t *cart = (const cartridge_t*)data;

   return cart->ops->save(cart, out);
}

static bool device_load(void *data, serializer_t *in)
{
   cartridge_t *cart = (cartridge_t*)data;

   return cart->ops->load(cart, in);
}

static system_access_flags_t device_get_access_flags(void *data, uint16_t address)
{
   cartridge_t *cart = (cartridge_t*)data;
   const system_access_flags_t *flags = cart->ops->access_flags(cart, address);

   return flags ? *flags : 0;
}

static void device_set_access_flags(void *data, uint16_t address, system_access_flags_t add)
{
   cartridge_t *cart = (cartridge_t*)data;
   system_access_flags_t *flags = cart->ops->access_flags(cart, address);

   if (flags)
      *flags |= add;
}

void cartridge_init(cartridge_t *cart, uint32_t seed, const settings_t *settings,
                    void (*message)(void *data, const char *text), void *data)
{
   rng_t rand;
   int i;
   const bool has_flags = cart->ops->access_flags != NULL;

   cart->system             = NULL;
   cart->rom_access_base    = NULL;
   cart->rom_access_counter = NULL;
   cart->settings           = settings;
   cart->access_size        = 0;
   cart->start_bank         = 0;
   cart->wanted_bank        = -1;
   cart->ram_write_access   = 0;
   cart->ram_read_count     = 0;
   cart->bank_changed       = true;
   cart->hotspots_locked    = false;
   cart->random_hotspots    = settings_developer(settings) &&
      settings_get_bool(settings, "dev.hsrandom");

   rng_seed(&rand, seed);
   for (i = 0; i < 256; i++)
      cart->write_port_values[i] = (uint8_t)rng_next(&rand);

   plus_rom_init(&cart->plus_rom, settings, &cart->hotspots_locked, message, data);

   cart->device.data                    = cart;
   cart->device.peek                    = device_peek;
   cart->device.poke                    = device_poke;
   cart->device.install                 = device_install;
   cart->device.reset                   = device_reset;
   cart->device.console_changed         = device_console_changed;
   cart->device.save                    = device_save;
   cart->device.load                    = device_load;
   cart->device.get_access_flags        = has_flags ? device_get_access_flags : NULL;
   cart->device.set_access_flags        = has_flags ? device_set_access_flags : NULL;
   cart->device.increase_access_counter = NULL;
   if (cart->ops->device)
      cart->ops->device(cart);
}
