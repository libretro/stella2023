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
#include "m6532.h"
#include "tia/tia.h"

/* The part of the ROM that the middle and the upper segment show */
#define UPPER_HALF 0x10000

/* RAM has its access records behind those of the ROM */
#define RECORD_SIZE (CART_4A50_IMAGE_SIZE + CART_4A50_RAM_SIZE)

/* The segment, or CART_4A50_NUM_SEGMENTS for the fixed end */
static int segment_of(uint16_t address)
{
   address &= CARTRIDGE_ROM_MASK;
   if (address < 0x0800)
      return CART_4A50_LOW;
   if (address < 0x0e00)
      return CART_4A50_MIDDLE;
   if (address < 0x0f00)
      return CART_4A50_HIGH;
   return CART_4A50_NUM_SEGMENTS;
}

/* Where 'address' is in the ROM, or in the RAM behind it */
static uint32_t offset_of(const cart_4a50_t *cart, uint16_t address)
{
   uint32_t offset;
   const int segment = segment_of(address);

   if (segment == CART_4A50_NUM_SEGMENTS)
      return (address & 0xff) + 0x1ff00;

   offset = (address & (segment == CART_4A50_HIGH ? 0xff : 0x7ff)) + cart->slice[segment];
   if (!cart->is_rom[segment])
      return CART_4A50_IMAGE_SIZE + (offset & (CART_4A50_RAM_SIZE - 1));
   return (segment == CART_4A50_LOW ? 0 : UPPER_HALF) + (offset & 0xffff);
}

static uint8_t *byte_at(const cart_4a50_t *cart, uint16_t address)
{
   const uint32_t offset = offset_of(cart, address);

   return offset < CART_4A50_IMAGE_SIZE ? &cart->image[offset]
                                        : &cart->ram[offset - CART_4A50_IMAGE_SIZE];
}

void cart_4a50_map(cart_4a50_t *cart, enum cart_4a50_segment segment, bool rom,
                   uint16_t value)
{
   cart->is_rom[segment]    = rom;
   cart->slice[segment]     = (uint16_t)(value << (segment == CART_4A50_HIGH ? 8 : 11));
   cart->base.bank_changed  = true;
}

static bool setup(cartridge_t *base, const uint8_t *image, size_t size)
{
   size_t i;
   size_t part;
   cart_4a50_t *cart = (cart_4a50_t*)base;

   cart->image = (uint8_t*)calloc(CART_4A50_IMAGE_SIZE, 1);
   cart->ram   = (uint8_t*)calloc(CART_4A50_RAM_SIZE, 1);
   if (!cart->image || !cart->ram || !cartridge_create_access_arrays(base, RECORD_SIZE))
      return false;

   /* 32K and 64K are repeated */
   part       = size < 64 * 1024 ? 32 * 1024 : size < 128 * 1024 ? 64 * 1024 : 128 * 1024;
   cart->size = size < CART_4A50_IMAGE_SIZE ? size : CART_4A50_IMAGE_SIZE;
   for (i = 0; i < CART_4A50_IMAGE_SIZE; i += part)
      memcpy(cart->image + i, image, size < part ? size : part);

   return true;
}

static void cart_free(cartridge_t *base)
{
   cart_4a50_t *cart = (cart_4a50_t*)base;

   free(cart->image);
   free(cart->ram);
}

static void reset(cartridge_t *base)
{
   int i;
   cart_4a50_t *cart = (cart_4a50_t*)base;

   cartridge_initialize_ram(base, cart->ram, CART_4A50_RAM_SIZE, 0);
   for (i = 0; i < CART_4A50_NUM_SEGMENTS; i++)
   {
      cart->slice[i]  = 0;
      cart->is_rom[i] = true;
   }

   cart->last_data    = 0xff;
   cart->last_address = 0xffff;
   base->bank_changed = true;
}

static void install(cartridge_t *base)
{
   cartridge_claim_pages(base, 0x1000, 0x2000, SYSTEM_PAGE_READ);

   /* The hotspots are among the addresses of the TIA and the RIOT, which only
      see what is passed on to them */
   tia_install(base->system->tia, base->system);
   m6532_install(base->system->riot, base->system);
   system_install_tia(base->system, base->device);
   system_install_riot(base->system, base->device);
}

/* Some hotspots only count after one of the instructions from $60 to $7F that
   wasn't in the RIOT */
static bool is_armed(const cart_4a50_t *cart)
{
   return (cart->last_data & 0xe0) == 0x60
       && (cart->last_address >= 0x1000 || cart->last_address < 0x200);
}

static void check_switch(cart_4a50_t *cart, uint16_t address, uint8_t value)
{
   if (cart->base.hotspots_locked)
      return;

   if (is_armed(cart))
   {
      if ((address & 0x0f00) == 0x0c00)
         cart_4a50_map(cart, CART_4A50_HIGH, true, address & 0xff);
      else if ((address & 0x0f00) == 0x0d00)
         cart_4a50_map(cart, CART_4A50_HIGH, false, address & 0x7f);
      else if ((address & 0x0f40) == 0x0e00)
         cart_4a50_map(cart, CART_4A50_LOW, true, address & 0x1f);
      else if ((address & 0x0f40) == 0x0e40)
         cart_4a50_map(cart, CART_4A50_LOW, false, address & 0x0f);
      else if ((address & 0x0f40) == 0x0f00)
         cart_4a50_map(cart, CART_4A50_MIDDLE, true, address & 0x1f);
      else if ((address & 0x0f50) == 0x0f40)
         cart_4a50_map(cart, CART_4A50_MIDDLE, false, address & 0x0f);
      /* These change A11 or A12 of the slice */
      else if ((address & 0x0e00) == 0x0400 || (address & 0x0e00) == 0x0800)
      {
         cart->slice[address & 0x0800 ? CART_4A50_MIDDLE : CART_4A50_LOW]
            ^= address & 0x0100 ? 0x1000 : 0x0800;
         cart->base.bank_changed = true;
      }
   }

   /* And these are in the zero page: $F4 to $F7 and $FC to $FF for the upper
      segment, $F8 to $FB for the others, all of them also at $74 and so on */
   if ((address & 0x0f75) == 0x0074)
      cart_4a50_map(cart, CART_4A50_HIGH, true, value);
   else if ((address & 0x0f75) == 0x0075)
      cart_4a50_map(cart, CART_4A50_HIGH, false, value & 0x7f);
   else if ((address & 0x0f7c) == 0x0078)
   {
      switch (value & 0xf0)
      {
         case 0x00:
            cart_4a50_map(cart, CART_4A50_LOW, true, value & 0x0f);
            break;
         case 0x40:
            cart_4a50_map(cart, CART_4A50_LOW, false, value & 0x0f);
            break;
         case 0x90:
            cart_4a50_map(cart, CART_4A50_MIDDLE, true, (value & 0x0f) | 0x10);
            break;
         case 0xc0:
            cart_4a50_map(cart, CART_4A50_MIDDLE, false, value & 0x0f);
            break;
      }
   }
}

/* The fixed end has hotspots too, for four bits of the upper slice */
static bool check_switch_end(cart_4a50_t *cart, uint16_t address)
{
   if (cart->base.hotspots_locked || !is_armed(cart))
      return false;

   cart->slice[CART_4A50_HIGH] = (cart->slice[CART_4A50_HIGH] & 0xf0ff)
                               | ((address & 0x08) << 8) | ((address & 0x70) << 4);
   return true;
}

static uint8_t peek(cartridge_t *base, uint16_t address)
{
   uint8_t value     = 0;
   cart_4a50_t *cart = (cart_4a50_t*)base;

   if (address & 0x1000)
   {
      value = *byte_at(cart, address);
      if ((address & 0x1f00) == 0x1f00)
         check_switch_end(cart, address);
   }
   else
   {
      if (address & 0x0080)
         value = m6532_peek(base->system->riot, address);
      else if (!(address & 0x0200))
         value = tia_peek(base->system->tia, address);
      check_switch(cart, address, value);
   }

   cart->last_data    = value;
   cart->last_address = address & CARTRIDGE_ADDRESS_MASK;
   return value;
}

static bool poke(cartridge_t *base, uint16_t address, uint8_t value)
{
   cart_4a50_t *cart = (cart_4a50_t*)base;

   if (address & 0x1000)
   {
      const int segment = segment_of(address);

      if (segment == CART_4A50_NUM_SEGMENTS)
      {
         if (check_switch_end(cart, address))
            base->bank_changed = true;
      }
      else if (!cart->is_rom[segment])
      {
         *byte_at(cart, address) = value;
         base->bank_changed      = true;
      }
   }
   else
   {
      if (address & 0x0080)
         m6532_poke(base->system->riot, address, value);
      else if (!(address & 0x0200))
         tia_poke(base->system->tia, address, value);
      check_switch(cart, address, value);
   }

   cart->last_data    = value;
   cart->last_address = address & CARTRIDGE_ADDRESS_MASK;
   return base->bank_changed;
}

static system_access_flags_t *access_flags(cartridge_t *base, uint16_t address)
{
   return address & 0x1000 ? &base->rom_access_base[offset_of((cart_4a50_t*)base, address)]
                           : NULL;
}

static uint16_t bank_count(const cartridge_t *base)
{
   (void)base;
   return 1;
}

static bool bank(cartridge_t *base, uint16_t which, uint16_t segment)
{
   (void)base;
   (void)which;
   (void)segment;
   return false;
}

static uint16_t get_bank(const cartridge_t *base, uint16_t address)
{
   (void)base;
   (void)address;
   return 0;
}

static bool patch(cartridge_t *base, uint16_t address, uint8_t value)
{
   *byte_at((cart_4a50_t*)base, address) = value;

   return base->bank_changed = true;
}

static const uint8_t *image_of(const cartridge_t *base, size_t *size)
{
   const cart_4a50_t *cart = (const cart_4a50_t*)base;

   *size = cart->size;
   return cart->image;
}

static bool save(const cartridge_t *base, serializer_t *out)
{
   int i;
   const cart_4a50_t *cart = (const cart_4a50_t*)base;

   serializer_put_byte_array(out, cart->ram, CART_4A50_RAM_SIZE);
   for (i = 0; i < CART_4A50_NUM_SEGMENTS; i++)
      serializer_put_short(out, cart->slice[i]);
   for (i = 0; i < CART_4A50_NUM_SEGMENTS; i++)
      serializer_put_bool(out, cart->is_rom[i]);
   serializer_put_byte(out, cart->last_data);
   serializer_put_short(out, cart->last_address);

   return serializer_ok(out);
}

static bool load(cartridge_t *base, serializer_t *in)
{
   int i;
   cart_4a50_t *cart = (cart_4a50_t*)base;

   serializer_get_byte_array(in, cart->ram, CART_4A50_RAM_SIZE);
   for (i = 0; i < CART_4A50_NUM_SEGMENTS; i++)
      cart->slice[i] = serializer_get_short(in);
   for (i = 0; i < CART_4A50_NUM_SEGMENTS; i++)
      cart->is_rom[i] = serializer_get_bool(in);
   cart->last_data    = serializer_get_byte(in);
   cart->last_address = serializer_get_short(in);

   return serializer_ok(in);
}

const cartridge_ops_t cart_4a50_ops = {
   "Cartridge4A50", sizeof(cart_4a50_t), setup, cart_free, install, reset, NULL, peek, poke,
   save, load, bank_count, bank, get_bank, patch, image_of, NULL, access_flags, NULL, NULL, NULL, NULL,
   NULL
};
