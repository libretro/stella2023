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

#include "cart_cm.h"
#include "m6532.h"

#define SWCHA_NO_RAM    0x10
#define SWCHA_RAM_WRITE 0x20
#define SWCHA_FIRST     0x20   /* back to the first column of the keyboard */
#define SWCHA_NEXT      0x40   /* on to the next one */

#define NUM_COLUMNS     10

static bool bank(cartridge_t *base, uint16_t which, uint16_t segment)
{
   unsigned address;
   system_page_access_t page;
   cart_cm_t *cart  = (cart_cm_t*)base;

   (void)segment;
   if (base->hotspots_locked)
      return false;

   cart->bank_offset = (which & 3) << 12;

   /* The lower half is always ROM */
   cartridge_page_init(base, &page, SYSTEM_PAGE_READ);
   for (address = 0x1000; address < 0x1800; address += SYSTEM_PAGE_SIZE)
   {
      const unsigned offset = cart->bank_offset + (address & CARTRIDGE_ROM_MASK);

      page.direct_peek_base = &cart->image[offset];
      cartridge_page_records(base, &page, offset);
      system_set_page_access(base->system, address, &page);
   }

   /* The upper one can be RAM, for reading, writing or both */
   page.type = SYSTEM_PAGE_READWRITE;
   for (address = 0x1800; address < 0x2000; address += SYSTEM_PAGE_SIZE)
   {
      const unsigned in_ram = address & (CART_CM_RAM_SIZE - 1);

      if (cart->swcha & SWCHA_NO_RAM)
      {
         const unsigned offset = cart->bank_offset + (address & CARTRIDGE_ROM_MASK);

         page.direct_peek_base = &cart->image[offset];
         cartridge_page_records(base, &page, offset);
      }
      else
      {
         page.direct_peek_base = &cart->ram[in_ram];
         cartridge_page_records(base, &page, cart->bank_offset + in_ram);
      }
      page.direct_poke_base = (cart->swcha & (SWCHA_NO_RAM | SWCHA_RAM_WRITE)) == SWCHA_RAM_WRITE
                            ? &cart->ram[in_ram] : NULL;
      system_set_page_access(base->system, address, &page);
   }

   return base->bank_changed = true;
}

static bool setup(cartridge_t *base, const uint8_t *image, size_t size)
{
   cart_cm_t *cart = (cart_cm_t*)base;

   cart->swcha = 0xff;
   cart->image = (uint8_t*)calloc(CART_CM_IMAGE_SIZE, 1);
   if (!cart->image || !cartridge_create_access_arrays(base, CART_CM_IMAGE_SIZE))
      return false;

   memcpy(cart->image, image, size < CART_CM_IMAGE_SIZE ? size : CART_CM_IMAGE_SIZE);
   return true;
}

static void cart_free(cartridge_t *base)
{
   free(((cart_cm_t*)base)->image);
}

static void reset(cartridge_t *base)
{
   cart_cm_t *cart = (cart_cm_t*)base;

   cartridge_initialize_ram(base, cart->ram, CART_CM_RAM_SIZE, 0);

   /* The last bank, and no RAM */
   cart->swcha = 0xff;
   cartridge_initialize_start_bank(base, cart->swcha & 3, 4, true);
   bank(base, base->start_bank, 0);
}

static void install(cartridge_t *base)
{
   /* The port is in the RIOT, which only sees what is passed on to it */
   m6532_install(base->system->riot, base->system);
   system_install_riot(base->system, base->device);
   bank(base, base->start_bank, 0);
}

static uint8_t peek(cartridge_t *base, uint16_t address)
{
   /* The ROM and the RAM are read without asking */
   return m6532_peek(base->system->riot, address);
}

static bool poke(cartridge_t *base, uint16_t address, uint8_t value)
{
   cart_cm_t *cart = (cart_cm_t*)base;

   /* A write to the ROM does nothing */
   if (!(address & 0x1000))
   {
      if (address == 0x0280)
      {
         cart->swcha = value;
         bank(base, value & 3, 0);

         if (value & SWCHA_FIRST)
            cart->column = 0;
         if (value & SWCHA_NEXT)
            cart->column = (cart->column + 1) % NUM_COLUMNS;
      }
      m6532_poke(base->system->riot, address, value);
   }

   return base->bank_changed;
}

static uint16_t bank_count(const cartridge_t *base)
{
   /* Of ROM, the RAM isn't switched like a bank */
   (void)base;
   return 4;
}

static uint16_t get_bank(const cartridge_t *base, uint16_t address)
{
   (void)address;
   return ((const cart_cm_t*)base)->bank_offset >> 12;
}

static bool patch(cartridge_t *base, uint16_t address, uint8_t value)
{
   cart_cm_t *cart = (cart_cm_t*)base;

   if ((address & 0x0800) && !(cart->swcha & SWCHA_NO_RAM))
      cart->ram[address & (CART_CM_RAM_SIZE - 1)] = value;
   else
      cart->image[cart->bank_offset + (address & CARTRIDGE_ROM_MASK)] = value;

   return base->bank_changed = true;
}

static const uint8_t *image_of(const cartridge_t *base, size_t *size)
{
   *size = CART_CM_IMAGE_SIZE;
   return ((const cart_cm_t*)base)->image;
}

static bool save(const cartridge_t *base, serializer_t *out)
{
   const cart_cm_t *cart = (const cart_cm_t*)base;

   serializer_put_short(out, cart->bank_offset);
   serializer_put_byte(out, cart->swcha);
   serializer_put_byte(out, cart->column);
   serializer_put_byte_array(out, cart->ram, CART_CM_RAM_SIZE);

   return serializer_ok(out);
}

static bool load(cartridge_t *base, serializer_t *in)
{
   cart_cm_t *cart = (cart_cm_t*)base;

   cart->bank_offset = serializer_get_short(in);
   cart->swcha       = serializer_get_byte(in);
   cart->column      = serializer_get_byte(in);
   serializer_get_byte_array(in, cart->ram, CART_CM_RAM_SIZE);
   bank(base, cart->bank_offset >> 12, 0);

   return serializer_ok(in);
}

const cartridge_ops_t cart_cm_ops = {
   "CartridgeCM", sizeof(cart_cm_t), setup, cart_free, install, reset, NULL, peek, poke,
   save, load, bank_count, bank, get_bank, patch, image_of, NULL, NULL, NULL, NULL, NULL, NULL,
   NULL
};
