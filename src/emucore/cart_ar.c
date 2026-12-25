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

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cart_ar.h"
#include "logger.h"
#include "m6502.h"
#include "rng.h"

#define LOAD_SIZE   8448
#define HEADER_AT   8192    /* in a load */
#define MAX_PAGES   32      /* that fit in front of the header */

/* Writing happens so many accesses after the hold register was set */
#define WRITE_DELAY 5

/* What stands in for the BIOS, from src/tools/scrom.asm. The two offsets, and
   the entry at $F80A, change with it */
#define BIOS_FAST   109     /* $FF for no progress bars */
#define BIOS_RANDOM 281     /* what the accumulator will have */

static const uint8_t bios[294] = {
   0xa5, 0xfa, 0x85, 0x80, 0x4c, 0x18, 0xf8, 0xff,
   0xff, 0xff, 0x78, 0xd8, 0xa0, 0x00, 0xa2, 0x00,
   0x94, 0x00, 0xe8, 0xd0, 0xfb, 0x4c, 0x50, 0xf8,
   0xa2, 0x00, 0xbd, 0x06, 0xf0, 0xad, 0xf8, 0xff,
   0xa2, 0x00, 0xad, 0x00, 0xf0, 0xea, 0xbd, 0x00,
   0xf7, 0xca, 0xd0, 0xf6, 0x4c, 0x50, 0xf8, 0xff,
   0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
   0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
   0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
   0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
   0xa2, 0x03, 0xbc, 0x22, 0xf9, 0x94, 0xfa, 0xca,
   0x10, 0xf8, 0xa0, 0x00, 0xa2, 0x28, 0x94, 0x04,
   0xca, 0x10, 0xfb, 0xa2, 0x1c, 0x94, 0x81, 0xca,
   0x10, 0xfb, 0xa9, 0xff, 0xc9, 0x00, 0xd0, 0x03,
   0x4c, 0x13, 0xf9, 0xa9, 0x00, 0x85, 0x1b, 0x85,
   0x1c, 0x85, 0x1d, 0x85, 0x1e, 0x85, 0x1f, 0x85,
   0x19, 0x85, 0x1a, 0x85, 0x08, 0x85, 0x01, 0xa9,
   0x10, 0x85, 0x21, 0x85, 0x02, 0xa2, 0x07, 0xca,
   0xca, 0xd0, 0xfd, 0xa9, 0x00, 0x85, 0x20, 0x85,
   0x10, 0x85, 0x11, 0x85, 0x02, 0x85, 0x2a, 0xa9,
   0x05, 0x85, 0x0a, 0xa9, 0xff, 0x85, 0x0d, 0x85,
   0x0e, 0x85, 0x0f, 0x85, 0x84, 0x85, 0x85, 0xa9,
   0xf0, 0x85, 0x83, 0xa9, 0x74, 0x85, 0x09, 0xa9,
   0x0c, 0x85, 0x15, 0xa9, 0x1f, 0x85, 0x17, 0x85,
   0x82, 0xa9, 0x07, 0x85, 0x19, 0xa2, 0x08, 0xa0,
   0x00, 0x85, 0x02, 0x88, 0xd0, 0xfb, 0x85, 0x02,
   0x85, 0x02, 0xa9, 0x02, 0x85, 0x02, 0x85, 0x00,
   0x85, 0x02, 0x85, 0x02, 0x85, 0x02, 0xa9, 0x00,
   0x85, 0x00, 0xca, 0x10, 0xe4, 0x06, 0x83, 0x66,
   0x84, 0x26, 0x85, 0xa5, 0x83, 0x85, 0x0d, 0xa5,
   0x84, 0x85, 0x0e, 0xa5, 0x85, 0x85, 0x0f, 0xa6,
   0x82, 0xca, 0x86, 0x82, 0x86, 0x17, 0xe0, 0x0a,
   0xd0, 0xc3, 0xa9, 0x02, 0x85, 0x01, 0xa2, 0x1c,
   0xa0, 0x00, 0x84, 0x19, 0x84, 0x09, 0x94, 0x81,
   0xca, 0x10, 0xfb, 0xa6, 0x80, 0xdd, 0x00, 0xf0,
   0xa9, 0x9a, 0xa2, 0xff, 0xa0, 0x00, 0x9a, 0x4c,
   0xfa, 0x00, 0xcd, 0xf8, 0xff, 0x4c
};

/* For a ROM that has none, from z26 */
static const uint8_t default_header[256] = {
   0xac, 0xfa, 0x0f, 0x18, 0x62, 0x00, 0x24, 0x02,
   0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
   0x00, 0x04, 0x08, 0x0c, 0x10, 0x14, 0x18, 0x1c,
   0x01, 0x05, 0x09, 0x0d, 0x11, 0x15, 0x19, 0x1d,
   0x02, 0x06, 0x0a, 0x0e, 0x12, 0x16, 0x1a, 0x1e,
   0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
   0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
   0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
   0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
   0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
   0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
   0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
   0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
   0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
   0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
   0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
   0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
   0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
   0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
   0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
   0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
   0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
   0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
   0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
   0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
   0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
   0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
   0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
   0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
   0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
   0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
   0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x00
};

#define MEMORY_AT(cart, address) \
   ((cart)->memory[((address) & 0x07ff) + (cart)->offset[((address) & 0x0800) ? 1 : 0]])

static uint8_t checksum(const uint8_t *data, size_t size)
{
   unsigned sum = 0;

   while (size--)
      sum += *data++;
   return (uint8_t)sum;
}

/* D4 to D2 choose what the two segments show, D1 enables writing, and D0
   turns the power of the ROM off */
static bool configure(cart_ar_t *cart, uint8_t configuration)
{
   static const uint8_t banks[8][2] = {
      { 2, 3 },
      { 0, 3 },
      { 2, 0 },   /* as in Commie Mutants and many others */
      { 0, 2 },   /* as in Suicide Mission */
      { 2, 3 },
      { 1, 3 },
      { 2, 1 },   /* as in Killer Satellites */
      { 1, 2 }    /* as used for clones of 2K and 4K ROMs */
   };
   const uint8_t *bank = banks[(configuration & 0x1c) >> 2];

   cart->current_bank  = configuration & 0x1f;
   cart->power         = !(configuration & 0x01);
   cart->write_enabled = (configuration & 0x02) != 0;
   cart->offset[0]     = bank[0] * CART_AR_BANK_SIZE;
   cart->offset[1]     = bank[1] * CART_AR_BANK_SIZE;

   return cart->base.bank_changed = true;
}

static bool setup(cartridge_t *base, const uint8_t *image, size_t size)
{
   cart_ar_t *cart = (cart_ar_t*)base;

   cart->power     = true;
   cart->size      = size < LOAD_SIZE ? LOAD_SIZE : size;
   cart->num_loads = (uint8_t)(cart->size / LOAD_SIZE);
   cart->loads     = (uint8_t*)calloc(cart->size, 1);
   if (!cart->loads || !cartridge_create_access_arrays(base, cart->size))
      return false;

   memcpy(cart->loads, image, size);
   if (size < LOAD_SIZE)
      memcpy(cart->loads + HEADER_AT, default_header, sizeof(default_header));

   return true;
}

static void cart_free(cartridge_t *base)
{
   free(((cart_ar_t*)base)->loads);
}

static void initialize_rom(cart_ar_t *cart)
{
   uint8_t *rom = cart->memory + CART_AR_RAM_SIZE;

   /* An illegal opcode that stops the CPU, wherever the program isn't */
   memset(rom, 0x02, CART_AR_BANK_SIZE);
   memcpy(rom, bios, sizeof(bios));
   rom[BIOS_FAST]   = cartridge_config_bool(&cart->base, CARTRIDGE_FAST_SC_BIOS) ? 0xff : 0x00;
   rom[BIOS_RANDOM] = (uint8_t)rng_next(cart->base.system->rng);

   rom[CART_AR_BANK_SIZE - 4] = 0x0a;
   rom[CART_AR_BANK_SIZE - 3] = 0xf8;
   rom[CART_AR_BANK_SIZE - 2] = 0x0a;
   rom[CART_AR_BANK_SIZE - 1] = 0xf8;
}

static void reset(cartridge_t *base)
{
   cart_ar_t *cart = (cart_ar_t*)base;

   memset(cart->memory, 0, sizeof(cart->memory));
   initialize_rom(cart);

   cart->data_hold         = 0;
   cart->distinct_accesses = 0;
   cart->write_pending     = false;
   configure(cart, 0);
}

static void install(cartridge_t *base)
{
   cartridge_claim_pages(base, 0x1000, 0x2000, SYSTEM_PAGE_READ);
   configure((cart_ar_t*)base, 0);
}

/* Copies the load with this number to where its header says */
static void load_into_ram(cart_ar_t *cart, uint8_t number)
{
   char text[80];
   int i;
   unsigned page;
   unsigned num_pages;
   system_t *system  = cart->base.system;
   const uint8_t *load = cart->loads;
   uint8_t *header     = cart->header;
   bool success        = true;
   bool pages_ok       = true;

   for (i = 0; i < cart->num_loads; i++, load += LOAD_SIZE)
      if (load[HEADER_AT + 5] == number)
         break;
   if (i == cart->num_loads)
   {
      logger_error("Supercharger load is missing from ROM image...");
      return;
   }

   memcpy(header, load + HEADER_AT, sizeof(cart->header));
   if (checksum(header, 8) != 0x55)
   {
      logger_error("The Supercharger header checksum is invalid...");
      sprintf(text, "Supercharger load #%u done with header checksum error", (unsigned)number);
      cartridge_message(&cart->base, text);
      success = false;
   }

   num_pages = header[3] < MAX_PAGES ? header[3] : MAX_PAGES;
   for (page = 0; page < num_pages; page++, load += 256)
   {
      const uint8_t target = header[16 + page];
      const unsigned bank  = target & 0x03;

      if (pages_ok && (uint8_t)(checksum(load, 256) + target + header[64 + page]) != 0x55)
      {
         logger_error("Some Supercharger page checksums are invalid...");
         sprintf(text, "Supercharger load #%u done with page #%u checksum error",
                 (unsigned)number, page);
         cartridge_message(&cart->base, text);
         pages_ok = false;
      }

      /* Never into the ROM */
      if (bank < 3)
         memcpy(cart->memory + bank * CART_AR_BANK_SIZE + ((target & 0x1c) >> 2) * 256,
                load, 256);
   }

   /* For the BIOS: the configuration, and where to start */
   system_poke(system, 0xfe, header[0], SYSTEM_ACCESS_NONE);
   system_poke(system, 0xff, header[1], SYSTEM_ACCESS_NONE);
   system_poke(system, 0x80, header[2], SYSTEM_ACCESS_NONE);

   cart->base.bank_changed = true;
   if (success && pages_ok)
   {
      sprintf(text, "Supercharger load #%u done", (unsigned)number);
      cartridge_message(&cart->base, text);
   }
}

/* What any access does. Whether it wrote to RAM */
static bool access_byte(cart_ar_t *cart, uint16_t address)
{
   bool written          = false;
   const uint32_t now    = cart->base.system->cpu->number_of_distinct_accesses;

   /* TODO: handle a wrap around of the counter */
   if (cart->write_pending && now > cart->distinct_accesses + WRITE_DELAY)
      cart->write_pending = false;

   if (!(address & 0x0f00) && (!cart->write_enabled || !cart->write_pending))
   {
      cart->data_hold         = (uint8_t)address;
      cart->distinct_accesses = now;
      cart->write_pending     = true;
   }
   else if ((address & CARTRIDGE_ADDRESS_MASK) == 0x1ff8)
   {
      cart->write_pending = false;
      configure(cart, cart->data_hold);
   }
   else if (cart->write_enabled && cart->write_pending
         && now == cart->distinct_accesses + WRITE_DELAY)
   {
      if (!(address & 0x0800) || cart->offset[1] != CART_AR_RAM_SIZE)
      {
         MEMORY_AT(cart, address) = cart->data_hold;
         written                  = true;
      }
      cart->write_pending = false;
   }

   return written;
}

static uint8_t peek(cartridge_t *base, uint16_t address)
{
   cart_ar_t *cart = (cart_ar_t*)base;

   /* The debugger must not change anything */
   if (!base->hotspots_locked)
   {
      /* The BIOS asks for a load, whose number is at $80 */
      if ((address & CARTRIDGE_ADDRESS_MASK) == 0x1850 && cart->offset[1] == CART_AR_RAM_SIZE)
         load_into_ram(cart, system_peek(base->system, 0x0080, SYSTEM_ACCESS_NONE));
      else if (access_byte(cart, address))
         system_set_dirty_page(base->system, address);
   }

   return MEMORY_AT(cart, address);
}

static bool poke(cartridge_t *base, uint16_t address, uint8_t value)
{
   (void)value;
   return access_byte((cart_ar_t*)base, address);
}

static system_access_flags_t *access_flags(cartridge_t *base, uint16_t address)
{
   const cart_ar_t *cart = (const cart_ar_t*)base;

   return &base->rom_access_base[(address & 0x07ff) + cart->offset[(address & 0x0800) ? 1 : 0]];
}

static uint16_t bank_count(const cartridge_t *base)
{
   (void)base;
   return 32;
}

static bool bank(cartridge_t *base, uint16_t which, uint16_t segment)
{
   (void)segment;
   return !base->hotspots_locked && configure((cart_ar_t*)base, (uint8_t)which);
}

static uint16_t get_bank(const cartridge_t *base, uint16_t address)
{
   (void)address;
   return ((const cart_ar_t*)base)->current_bank;
}

static bool patch(cartridge_t *base, uint16_t address, uint8_t value)
{
   /* TODO */
   (void)base;
   (void)address;
   (void)value;
   return false;
}

static const uint8_t *image_of(const cartridge_t *base, size_t *size)
{
   const cart_ar_t *cart = (const cart_ar_t*)base;

   *size = cart->size;
   return cart->loads;
}

static bool save(const cartridge_t *base, serializer_t *out)
{
   const cart_ar_t *cart = (const cart_ar_t*)base;

   serializer_put_int_array(out, cart->offset, 2);
   serializer_put_byte_array(out, cart->memory, sizeof(cart->memory));
   serializer_put_byte_array(out, cart->header, sizeof(cart->header));
   serializer_put_byte_array(out, cart->loads, (size_t)cart->num_loads * LOAD_SIZE);
   serializer_put_byte(out, cart->num_loads);
   serializer_put_bool(out, cart->write_enabled);
   serializer_put_bool(out, cart->power);
   serializer_put_byte(out, cart->data_hold);
   serializer_put_int(out, cart->distinct_accesses);
   serializer_put_bool(out, cart->write_pending);

   return serializer_ok(out);
}

static bool load(cartridge_t *base, serializer_t *in)
{
   int i;
   cart_ar_t *cart = (cart_ar_t*)base;

   serializer_get_int_array(in, cart->offset, 2);
   for (i = 0; i < 2; i++)
      if (cart->offset[i] > CART_AR_RAM_SIZE)
         cart->offset[i] = CART_AR_RAM_SIZE;
   serializer_get_byte_array(in, cart->memory, sizeof(cart->memory));
   serializer_get_byte_array(in, cart->header, sizeof(cart->header));
   serializer_get_byte_array(in, cart->loads, (size_t)cart->num_loads * LOAD_SIZE);
   serializer_get_byte(in);  /* the number of loads, which is the same */
   cart->write_enabled     = serializer_get_bool(in);
   cart->power             = serializer_get_bool(in);
   cart->data_hold         = serializer_get_byte(in);
   cart->distinct_accesses = serializer_get_int(in);
   cart->write_pending     = serializer_get_bool(in);

   return serializer_ok(in);
}

const cartridge_ops_t cart_ar_ops = {
   "CartridgeAR", sizeof(cart_ar_t), setup, cart_free, install, reset, NULL, peek, poke,
   save, load, bank_count, bank, get_bank, patch, image_of, NULL, access_flags, NULL, NULL, NULL, NULL,
   NULL
};
