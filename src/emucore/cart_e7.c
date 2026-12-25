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

#include "cart_e7.h"
#include "rng.h"

#define MIN_SIZE       (8 * 1024)
#define MAX_SIZE       (16 * 1024)

/* RAM: 1K that takes the place of a bank, and then four banks of 256 bytes */
#define LARGE_RAM_SIZE 1024
#define SMALL_RAM_SIZE 256
#define SMALL_RAM(cart, address) \
   ((cart)->ram[LARGE_RAM_SIZE + ((cart)->current_ram << 8) + ((address) & 0xff)])

static uint16_t bank_count(const cartridge_t *base)
{
   return (uint16_t)(((const cart_e7_t*)base)->size / CART_E7_BANK_SIZE);
}

/* 'size' bytes from 'address' on. Without 'data', writes go through poke to
   notice reads from the write port */
static void map(cartridge_t *base, unsigned address, unsigned size, uint8_t *data,
                size_t records)
{
   unsigned i;
   system_page_access_t page;

   cartridge_page_init(base, &page, data ? SYSTEM_PAGE_READ : SYSTEM_PAGE_WRITE);
   page.direct_peek_base = data;
   cartridge_page_records(base, &page, records);
   for (i = 0; i < size; i += SYSTEM_PAGE_SIZE)
   {
      system_set_page_access(base->system, address + i, &page);
      if (data)
         page.direct_peek_base += SYSTEM_PAGE_SIZE;
      page.rom_access_base  += SYSTEM_PAGE_SIZE;
      page.rom_peek_counter += SYSTEM_PAGE_SIZE;
      page.rom_poke_counter += SYSTEM_PAGE_SIZE;
   }
}

void cart_e7_bank_ram(cart_e7_t *cart, uint16_t bank)
{
   /* All four have the same records */
   const size_t records = cart->size + LARGE_RAM_SIZE;

   if (cart->base.hotspots_locked)
      return;

   cart->current_ram = bank & 3;
   map(&cart->base, 0x1800, SMALL_RAM_SIZE, NULL, records);
   map(&cart->base, 0x1900, SMALL_RAM_SIZE, &SMALL_RAM(cart, 0), records);
   cart->base.bank_changed = true;
}

static bool bank(cartridge_t *base, uint16_t which, uint16_t segment)
{
   cart_e7_t *cart = (cart_e7_t*)base;

   (void)segment;
   if (base->hotspots_locked)
      return false;

   which                %= bank_count(base);
   cart->current_bank[0] = which;
   if (which != cart->ram_bank)
   {
      const size_t offset = (size_t)which * CART_E7_BANK_SIZE;

      map(base, 0x1000, CART_E7_BANK_SIZE, cart->image + offset, offset);
   }
   else
   {
      map(base, 0x1000, LARGE_RAM_SIZE, NULL, cart->size);
      map(base, 0x1000 + LARGE_RAM_SIZE, LARGE_RAM_SIZE, cart->ram, cart->size);
   }

   return base->bank_changed = true;
}

static bool setup(cartridge_t *base, const uint8_t *image, size_t size)
{
   cart_e7_t *cart = (cart_e7_t*)base;

   cart->size = size < MIN_SIZE ? MIN_SIZE : size > MAX_SIZE ? MAX_SIZE
              : size / CART_E7_BANK_SIZE * CART_E7_BANK_SIZE;
   cart->ram_bank = bank_count(base) - 1;
   cart->image    = (uint8_t*)calloc(cart->size, 1);
   if (!cart->image || !cartridge_create_access_arrays(base, cart->size + CART_E7_RAM_SIZE))
      return false;

   memcpy(cart->image, image, size < cart->size ? size : cart->size);
   memset(cart->ram, 0xff, CART_E7_RAM_SIZE);
   plus_rom_initialize(&base->plus_rom, cart->image, cart->size);

   return true;
}

static void cart_free(cartridge_t *base)
{
   free(((cart_e7_t*)base)->image);
}

static void reset(cartridge_t *base)
{
   uint16_t ram_bank = 0;
   cart_e7_t *cart   = (cart_e7_t*)base;

   cartridge_initialize_ram(base, cart->ram, CART_E7_RAM_SIZE, 0);
   cartridge_initialize_start_bank(base, 0, bank_count(base), true);
   if (settings_mode_get_bool(base->settings, "bankrandom"))
      ram_bank = (uint16_t)(rng_next(base->system->rng) % 4);

   cart_e7_bank_ram(cart, ram_bank);
   bank(base, base->start_bank, 0);

   if (plus_rom_is_valid(&base->plus_rom))
      plus_rom_reset(&base->plus_rom);
}

static void install(cartridge_t *base)
{
   system_page_access_t page;
   cart_e7_t *cart     = (cart_e7_t*)base;
   const size_t offset = (size_t)cart->ram_bank * CART_E7_BANK_SIZE;

   /* The page with the hotspots, and before it the rest of the last bank */
   cartridge_page_init(base, &page, SYSTEM_PAGE_READ);
   cartridge_page_records(base, &page, 0x1fc0);
   system_set_page_access(base->system, 0x1fc0, &page);
   map(base, 0x1a00, 0x05c0, cart->image + offset + 0x0200, offset + 0x0200);
   cart->current_bank[1] = cart->ram_bank;

   cart_e7_bank_ram(cart, 0);
   bank(base, base->start_bank, 0);
}

static void check_switch(cartridge_t *base, uint16_t offset)
{
   static const uint8_t banks_12k[8] = { 0, 1, 0, 1, 2, 3, 4, 5 };

   if (offset >= 0x0fe8 && offset <= 0x0feb)
      cart_e7_bank_ram((cart_e7_t*)base, offset & 3);
   else if (offset >= 0x0fe0 && offset <= 0x0fe7)
   {
      switch (bank_count(base))
      {
         case 4:
            if (offset >= 0x0fe4)
               bank(base, offset & 3, 0);
            break;
         case 6:
            bank(base, banks_12k[offset & 7], 0);
            break;
         case 8:
            bank(base, offset & 7, 0);
            break;
      }
   }
}

static uint8_t peek(cartridge_t *base, uint16_t address)
{
   cart_e7_t *cart       = (cart_e7_t*)base;
   const uint16_t offset = address & CARTRIDGE_ROM_MASK;

   if (plus_rom_is_valid(&base->plus_rom))
   {
      uint8_t value = 0;

      if (plus_rom_peek_hotspot(&base->plus_rom, address, &value))
         return value;
   }

   check_switch(base, offset);

   /* Reads from the write ports of RAM */
   if (cart->current_bank[0] == cart->ram_bank && offset < LARGE_RAM_SIZE)
      return cartridge_peek_ram(base, &cart->ram[offset], address);
   if (offset >= 0x0800 && offset <= 0x08ff)
      return cartridge_peek_ram(base, &SMALL_RAM(cart, offset), address);

   return cart->image[(size_t)cart->current_bank[offset >> 11] * CART_E7_BANK_SIZE
                    + (offset & (CART_E7_BANK_SIZE - 1))];
}

static bool poke(cartridge_t *base, uint16_t address, uint8_t value)
{
   uint8_t ignored       = 0;
   cart_e7_t *cart       = (cart_e7_t*)base;
   const uint16_t offset = address & CARTRIDGE_ROM_MASK;

   if (plus_rom_is_valid(&base->plus_rom)
         && plus_rom_poke_hotspot(&base->plus_rom, address, value))
      return true;

   check_switch(base, offset);

   if (cart->current_bank[0] == cart->ram_bank && offset < LARGE_RAM_SIZE)
      cartridge_poke_ram(base, &cart->ram[offset], address, value);
   else if (offset >= 0x0800 && offset <= 0x08ff)
      cartridge_poke_ram(base, &SMALL_RAM(cart, offset), address, value);
   else
   {
      /* A write to a read port does nothing but tell the debugger */
      if ((offset >= 0x0900 && offset <= 0x09ff)
            || (cart->current_bank[0] == cart->ram_bank && offset < 0x0800))
      {
         cartridge_poke_ram(base, &ignored, address, value);
         base->ram_write_access = address;
      }
      return false;
   }

   return true;
}

static uint16_t get_bank(const cartridge_t *base, uint16_t address)
{
   return ((const cart_e7_t*)base)->current_bank[(address & CARTRIDGE_ROM_MASK) >> 11];
}

static bool patch(cartridge_t *base, uint16_t address, uint8_t value)
{
   cart_e7_t *cart = (cart_e7_t*)base;

   address &= CARTRIDGE_ROM_MASK;
   if (address < 0x0800 && cart->current_bank[0] == cart->ram_bank)
      cart->ram[address & (LARGE_RAM_SIZE - 1)] = value;
   else if (address >= 0x0800 && address < 0x0a00)
      SMALL_RAM(cart, address) = value;
   else
      cart->image[(size_t)cart->current_bank[address >> 11] * CART_E7_BANK_SIZE
                + (address & (CART_E7_BANK_SIZE - 1))] = value;

   return base->bank_changed = true;
}

static const uint8_t *image_of(const cartridge_t *base, size_t *size)
{
   const cart_e7_t *cart = (const cart_e7_t*)base;

   *size = cart->size;
   return cart->image;
}

static bool save(const cartridge_t *base, serializer_t *out)
{
   const cart_e7_t *cart = (const cart_e7_t*)base;

   serializer_put_short_array(out, cart->current_bank, 2);
   serializer_put_short(out, cart->current_ram);
   serializer_put_byte_array(out, cart->ram, CART_E7_RAM_SIZE);
   if (plus_rom_is_valid(&base->plus_rom) && !plus_rom_save(&base->plus_rom, out))
      return false;

   return serializer_ok(out);
}

static bool load(cartridge_t *base, serializer_t *in)
{
   cart_e7_t *cart = (cart_e7_t*)base;

   cart->current_bank[0] = serializer_get_short(in);
   serializer_get_short(in);  /* the second segment always has the last one */
   cart->current_ram     = serializer_get_short(in);
   serializer_get_byte_array(in, cart->ram, CART_E7_RAM_SIZE);
   if (plus_rom_is_valid(&base->plus_rom) && !plus_rom_load(&base->plus_rom, in))
      return false;

   cart_e7_bank_ram(cart, cart->current_ram);
   bank(base, cart->current_bank[0], 0);

   return serializer_ok(in);
}

const cartridge_ops_t cart_e7_ops = {
   "CartridgeE7", sizeof(cart_e7_t), setup, cart_free, install, reset, NULL, peek, poke,
   save, load, bank_count, bank, get_bank, patch, image_of, NULL, NULL, NULL, NULL, NULL, NULL,
   NULL
};
