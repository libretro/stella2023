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

#ifdef _MSC_VER
#include <compat/msvc.h>
#endif

#include "cart_enhanced.h"
#include "logger.h"
#include "m6532.h"
#include "tia/tia.h"

#define KB(n) ((n) * 1024)

/* WD: no bank is waiting to be switched to */
#define WD_NO_BANK 0xf0

/* The passing of a flash operation of the Harmony cartridge, in cycles */
#define FA2_READ_CYCLES  597     /* 0.5 ms */
#define FA2_WRITE_CYCLES 120511  /* 101 ms */

#define SEGMENT_OF(cart, address) \
   ((((address) & CARTRIDGE_ROM_MASK) >> (cart)->bank_shift) % (cart)->bank_segments)

/* Where the byte at 'address' is in the ROM */
#define ROM_AT(cart, address) \
   ((cart)->image[(cart)->segment_offset[SEGMENT_OF(cart, address)] \
                  + ((address) & (cart)->bank_mask)])

/* Where the RAM bank at 'address' starts in the RAM */
#define RAM_BANK_OFFSET(cart, address) \
   ((uint16_t)(((cart)->segment_offset[SEGMENT_OF(cart, address)] - (uint32_t)(cart)->size) \
               >> ((cart)->bank_shift - (cart)->ram_bank_shift)))

/* Passes an access on to what was mapped there before */
#define PASS_PEEK(page, address) \
   ((page)->device->peek((page)->device->data, address))
#define PASS_POKE(page, address, value) \
   ((page)->device->poke((page)->device->data, address, value))

/* The first of its eight pages that a hotspot in $0800 - $0FFF is in */
#define UPPER_PAGE(address) ((((address) & 0x0f00) >> 8) - 8)

static bool switch_bank(cart_enhanced_t *cart, uint16_t address, uint8_t value)
{
   const cart_enhanced_type_t *type = cart->type;

   if (type->ops->check_switch)
      return type->ops->check_switch(cart, address, value);

   if (address >= type->hotspot && address < type->hotspot + type->hotspot_count)
   {
      cart_enhanced_bank(cart, address - type->hotspot, 0);
      return true;
   }

   return false;
}

static bool is_ram_bank(const cart_enhanced_t *cart, uint16_t address)
{
   return cart->ram_bank_count > 0
       && cart_enhanced_get_bank(cart, address) >= cart_enhanced_bank_count(cart);
}

static void page_init(const cart_enhanced_t *cart, system_page_access_t *page, uint8_t type)
{
   page->direct_peek_base = NULL;
   page->direct_poke_base = NULL;
   page->rom_access_base  = NULL;
   page->rom_peek_counter = NULL;
   page->rom_poke_counter = NULL;
   page->device           = cart->base.device;
   page->type             = type;
}

static void page_set_records(const cart_enhanced_t *cart, system_page_access_t *page,
                             size_t offset)
{
   page->rom_access_base  = &cart->base.rom_access_base[offset];
   page->rom_peek_counter = &cart->base.rom_access_counter[offset];
   page->rom_poke_counter = &cart->base.rom_access_counter[offset + cart->base.access_size];
}

/* Accesses from 'first' up to 'end' come to the cartridge */
static void claim_pages(cart_enhanced_t *cart, uint16_t first, uint16_t end, uint8_t type)
{
   unsigned address;
   system_page_access_t page;

   page_init(cart, &page, type);
   for (address = first; address < end; address += SYSTEM_PAGE_SIZE)
      system_set_page_access(cart->base.system, address, &page);
}

static void keep_upper_pages(cart_enhanced_t *cart)
{
   int i;

   for (i = 0; i < 8; i++)
      cart->hotspot_pages[i] = *system_get_page_access(cart->base.system, 0x0800 + (i << 8));
}

/* What the schemes share */

static void install(cart_enhanced_t *cart)
{
   system_page_access_t page;
   size_t address;
   uint16_t ram_window;
   unsigned segments;
   system_t *system = cart->base.system;

   if (!cart->ram_bank_shift)
      cart->ram_bank_shift = cart->bank_shift - 1;

   /* Of banked RAM, one bank is seen at a time */
   ram_window = cart->ram_bank_count > 0
              ? 1 << cart->ram_bank_shift : (uint16_t)cart->ram_size;

   cart->bank_size = 1 << cart->bank_shift;
   cart->bank_mask = cart->bank_size - 1;

   /* Either there are several segments, or the ROM is smaller than 4K */
   segments = 1 << (12 - cart->bank_shift);
   if (segments > cart->size / cart->bank_size && cart->type->size != CART_SIZE_1K_BANKS)
      segments = (unsigned)(cart->size / cart->bank_size);
   cart->bank_segments = (uint16_t)segments;

   /* RAM that isn't banked is in front of the ROM */
   cart->rom_offset   = cart->ram_bank_count > 0 ? 0 : (uint16_t)(cart->ram_size * 2);
   cart->ram_mask     = ram_window - 1;
   cart->write_offset = cart->ram_write_high ? ram_window : 0;
   cart->read_offset  = cart->ram_write_high ? 0 : ram_window;

   /* More records only if RAM has banks of its own */
   cartridge_create_access_arrays(&cart->base,
         cart->size + (cart->rom_offset > 0 ? 0 : cart->ram_size));

   if (cart->rom_offset > 0)
   {
      /* Writes go through poke to notice reads from the write port */
      page_init(cart, &page, SYSTEM_PAGE_WRITE);
      for (address = 0; address < cart->ram_size; address += SYSTEM_PAGE_SIZE)
      {
         page_set_records(cart, &page, cart->write_offset + address);
         system_set_page_access(system, CARTRIDGE_ROM_OFFSET + cart->write_offset + address,
                                &page);
      }

      page.type = SYSTEM_PAGE_READ;
      for (address = 0; address < cart->ram_size; address += SYSTEM_PAGE_SIZE)
      {
         page.direct_peek_base = &cart->ram[address];
         page_set_records(cart, &page, cart->read_offset + address);
         system_set_page_access(system, CARTRIDGE_ROM_OFFSET + cart->read_offset + address,
                                &page);
      }
   }

   /* The startup bank in the first segment, and the last one in the last */
   cart_enhanced_bank(cart, cart->base.start_bank, 0);
   if (cart->size >= KB(4) && cart->bank_segments > 1)
      cart_enhanced_bank(cart, cart_enhanced_bank_count(cart) - 1, cart->bank_segments - 1);
}

static void reset(cart_enhanced_t *cart)
{
   if (cart->ram_size > 0)
      cartridge_initialize_ram(&cart->base, cart->ram, cart->ram_size, 0);

   cartridge_initialize_start_bank(&cart->base, cart->type->start_bank,
         cart_enhanced_bank_count(cart), !(cart->type->flags & CART_FIXED_START_BANK));
   cart_enhanced_bank(cart, cart->base.start_bank, 0);

   if (plus_rom_is_valid(&cart->base.plus_rom))
      plus_rom_reset(&cart->base.plus_rom);
}

static uint8_t peek(cart_enhanced_t *cart, uint16_t address)
{
   uint16_t offset;

   if (plus_rom_is_valid(&cart->base.plus_rom))
   {
      uint8_t value = 0;

      if (plus_rom_peek_hotspot(&cart->base.plus_rom, address, &value))
         return value;
   }

   /* Hotspots in the TIA only react to writes */
   if (cart->type->hotspot >= 0x80
         && switch_bank(cart, address & CARTRIDGE_ADDRESS_MASK, 0)
         && cart->base.random_hotspots)
      return cart->base.write_port_values[address & 0xff];

   /* What isn't ROM is a read from the write port of RAM */
   if (is_ram_bank(cart, address))
      return cartridge_peek_ram(&cart->base,
            &cart->ram[RAM_BANK_OFFSET(cart, address) + (address & cart->ram_mask)], address);

   offset = address & CARTRIDGE_ROM_MASK;
   if (offset < cart->rom_offset && offset >= cart->write_offset
         && offset < cart->write_offset + cart->ram_size)
      return cartridge_peek_ram(&cart->base, &cart->ram[offset - cart->write_offset], address);

   return ROM_AT(cart, address);
}

static bool poke(cart_enhanced_t *cart, uint16_t address, uint8_t value)
{
   uint8_t *ram;
   bool write_port;
   uint8_t ignored       = 0;
   const uint16_t offset = address & CARTRIDGE_ROM_MASK;

   if (plus_rom_is_valid(&cart->base.plus_rom)
         && plus_rom_poke_hotspot(&cart->base.plus_rom, address, value))
      return true;

   if (switch_bank(cart, address & CARTRIDGE_ADDRESS_MASK, value))
      return false;

   if (is_ram_bank(cart, address))
   {
      ram        = cart->ram + RAM_BANK_OFFSET(cart, address);
      write_port = cart->bank_shift == cart->ram_bank_shift
                || ((address & (cart->bank_size >> 1)) != 0) == cart->ram_write_high;
   }
   else if (cart->ram_size > 0 && offset < cart->rom_offset)
   {
      ram        = cart->ram;
      write_port = offset >= cart->write_offset && offset < cart->write_offset + cart->ram_size;
   }
   else
      return false;  /* ROM */

   if (write_port)
   {
      cartridge_poke_ram(&cart->base, &ram[address & cart->ram_mask], address, value);
      return true;
   }

   /* A write to the read port does nothing but tell the debugger */
   cartridge_poke_ram(&cart->base, &ignored, address, value);
   cart->base.ram_write_access = address;

   return false;
}

static bool bank_rom(cart_enhanced_t *cart, uint16_t bank, uint16_t segment)
{
   system_page_access_t page;
   uint16_t address;
   const uint16_t window   = CARTRIDGE_ROM_OFFSET + (segment << cart->bank_shift);
   const uint32_t offset   = (uint32_t)(bank % cart_enhanced_bank_count(cart)) << cart->bank_shift;
   const uint16_t hotspot  = cart->type->hotspot;
   /* Pages with hotspots have to ask the cartridge */
   const uint16_t hot_page = (hotspot & 0x1000) ? (hotspot & ~SYSTEM_PAGE_MASK) : 0xffff;
   const uint16_t plus_page = plus_rom_is_valid(&cart->base.plus_rom)
                            ? (0x1ff0 & ~SYSTEM_PAGE_MASK) : 0xffff;
   /* RAM that isn't banked is only in the first segment */
   const uint16_t first    = (window + (segment == 0 ? cart->rom_offset : 0)) & ~SYSTEM_PAGE_MASK;
   /* A ROM smaller than 4K is seen everywhere */
   const uint16_t end      = (window + (cart->size < KB(4) ? KB(4) : cart->bank_size))
                           & ~SYSTEM_PAGE_MASK;

   cart->segment_offset[segment] = offset;

   page_init(cart, &page, SYSTEM_PAGE_READ);
   for (address = first; address < end; address += SYSTEM_PAGE_SIZE)
   {
      const uint32_t at = offset + (address & cart->bank_mask);

      page.direct_peek_base = cart->direct_peek && address != hot_page && address != plus_page
                            ? &cart->image[at] : NULL;
      page_set_records(cart, &page, at);
      system_set_page_access(cart->base.system, address, &page);
   }

   return cart->base.bank_changed = true;
}

static bool bank_ram(cart_enhanced_t *cart, uint16_t bank, uint16_t segment)
{
   system_page_access_t page;
   uint16_t address;
   const uint16_t window = CARTRIDGE_ROM_OFFSET + (segment << cart->bank_shift);
   const uint16_t size   = 1 << cart->ram_bank_shift;
   const uint32_t offset = (uint32_t)(bank % cart->ram_bank_count) << cart->ram_bank_shift;

   cart->segment_offset[segment] = (uint32_t)cart->size
      + ((uint32_t)(bank % cart->ram_bank_count) << cart->bank_shift);

   /* Writes go through poke to notice reads from the write port */
   page_init(cart, &page, SYSTEM_PAGE_WRITE);
   for (address = 0; address < size; address += SYSTEM_PAGE_SIZE)
   {
      page_set_records(cart, &page, cart->size + offset + address);
      system_set_page_access(cart->base.system, window + cart->write_offset + address, &page);
   }

   page.type = SYSTEM_PAGE_READ;
   for (address = 0; address < size; address += SYSTEM_PAGE_SIZE)
   {
      page.direct_peek_base = &cart->ram[offset + address];
      page_set_records(cart, &page, cart->size + offset + address);
      system_set_page_access(cart->base.system, window + cart->read_offset + address, &page);
   }

   return cart->base.bank_changed = true;
}

static bool bank(cart_enhanced_t *cart, uint16_t which, uint16_t segment)
{
   const uint16_t count = cart_enhanced_bank_count(cart);

   if (cart->base.hotspots_locked)
      return false;

   if (cart->ram_bank_count == 0 || which < count)
      return bank_rom(cart, which, segment);
   return bank_ram(cart, which - count, segment);
}

/* 2K, and less */

static void setup_2k(cart_enhanced_t *cart, const uint8_t *image, size_t size)
{
   size_t i;

   (void)image;
   if (size > KB(2))
      size = KB(2);

   cart->size       = 1;
   cart->bank_shift = 0;
   while (cart->size < size)
   {
      cart->size <<= 1;
      cart->bank_shift++;
   }

   /* What is smaller than a page is repeated in it */
   if (cart->size < SYSTEM_PAGE_SIZE)
   {
      for (i = cart->size; i < SYSTEM_PAGE_SIZE; i++)
         cart->image[i] = cart->image[i - cart->size];
      cart->size       = SYSTEM_PAGE_SIZE;
      cart->bank_shift = SYSTEM_PAGE_SHIFT;
   }
}

/* 03E0 and E0: three segments of 1K can be switched */

static void reset_e0(cart_enhanced_t *cart)
{
   uint16_t segment;
   const bool random = cartridge_config_bool(&cart->base, CARTRIDGE_RANDOM_BANK);

   for (segment = 0; segment < 3; segment++)
      cart_enhanced_bank(cart, random ? (uint16_t)(rng_next(cart->base.system->rng) % 8)
                                      : (uint16_t)(4 + segment), segment);

   cart->base.bank_changed = true;
}

static bool check_switch_e0(cart_enhanced_t *cart, uint16_t address, uint8_t value)
{
   const uint16_t offset = address & CARTRIDGE_ROM_MASK;

   (void)value;
   if (offset < 0x0fe0 || offset > 0x0ff7)
      return false;

   cart_enhanced_bank(cart, offset & 7, (offset - 0x0fe0) >> 3);
   return true;
}

static void install_03e0(cart_enhanced_t *cart)
{
   install(cart);

   /* The hotspots are where the TIA is */
   cart->hotspot_pages[0] = *system_get_page_access(cart->base.system, 0x0380);
   cart->hotspot_pages[1] = *system_get_page_access(cart->base.system, 0x03c0);
   claim_pages(cart, 0x0380, 0x03ff, SYSTEM_PAGE_READ);
}

static bool check_switch_03e0(cart_enhanced_t *cart, uint16_t address, uint8_t value)
{
   uint16_t segment;
   bool switched = false;

   (void)value;
   for (segment = 0; segment < 3; segment++)
   {
      if (!(address & (0x10 << segment)))
      {
         cart_enhanced_bank(cart, address & 7, segment);
         switched = true;
      }
   }

   return switched;
}

static uint8_t peek_03e0(cart_enhanced_t *cart, uint16_t address)
{
   check_switch_03e0(cart, address, 0);

   return PASS_PEEK(&cart->hotspot_pages[(address & 0x40) >> 6], address);
}

static bool poke_03e0(cart_enhanced_t *cart, uint16_t address, uint8_t value)
{
   /* A write to the ROM does nothing */
   if (!(address & 0x1000))
   {
      check_switch_03e0(cart, address, 0);
      PASS_POKE(&cart->hotspot_pages[(address & 0x40) >> 6], address, value);
   }

   return false;
}

/* 0840, MDM and SB: hotspots in $0800 - $0FFF */

static void install_upper(cart_enhanced_t *cart)
{
   install(cart);
   keep_upper_pages(cart);
   claim_pages(cart, 0x0800, 0x0fff, SYSTEM_PAGE_READ);
}

static bool check_switch_0840(cart_enhanced_t *cart, uint16_t address, uint8_t value)
{
   (void)value;
   if ((address & 0x1800) != 0x0800)
      return false;

   cart_enhanced_bank(cart, (address & 0x0040) >> 6, 0);
   return true;
}

static uint8_t peek_0840(cart_enhanced_t *cart, uint16_t address)
{
   check_switch_0840(cart, address, 0);

   return PASS_PEEK(&cart->hotspot_pages[UPPER_PAGE(address)], address);
}

static bool poke_0840(cart_enhanced_t *cart, uint16_t address, uint8_t value)
{
   check_switch_0840(cart, address, 0);

   if (!(address & 0x1000))
      PASS_POKE(&cart->hotspot_pages[UPPER_PAGE(address)], address, value);

   return false;
}

static void install_mdm(cart_enhanced_t *cart)
{
   install(cart);
   keep_upper_pages(cart);
   claim_pages(cart, 0x0800, 0x0bff, SYSTEM_PAGE_READWRITE);
}

static void reset_unlocked(cart_enhanced_t *cart)
{
   cart->latch = false;
   reset(cart);
}

static bool check_switch_mdm(cart_enhanced_t *cart, uint16_t address, uint8_t value)
{
   (void)value;
   if ((address & 0x1c00) != 0x0800)
      return false;

   cart_enhanced_bank(cart, address & 0x00ff, 0);
   return true;
}

static bool bank_mdm(cart_enhanced_t *cart, uint16_t which, uint16_t segment)
{
   (void)segment;
   if (cart->base.hotspots_locked || cart->latch)
      return false;

   bank(cart, which, 0);

   /* A bank above 127 is the last one */
   cart->latch = which > 127;
   return true;
}

static uint8_t peek_mdm(cart_enhanced_t *cart, uint16_t address)
{
   check_switch_mdm(cart, address, 0);

   return PASS_PEEK(&cart->hotspot_pages[UPPER_PAGE(address)], address);
}

static bool poke_mdm(cart_enhanced_t *cart, uint16_t address, uint8_t value)
{
   if (!(address & 0x1000))
   {
      check_switch_mdm(cart, address, 0);
      PASS_POKE(&cart->hotspot_pages[UPPER_PAGE(address)], address, value);
   }

   return false;
}

static void save_latch(const cart_enhanced_t *cart, serializer_t *out)
{
   serializer_put_bool(out, cart->latch);
}

static void load_latch(cart_enhanced_t *cart, serializer_t *in)
{
   cart->latch = serializer_get_bool(in);
}

static bool check_switch_sb(cart_enhanced_t *cart, uint16_t address, uint8_t value)
{
   (void)value;
   if ((address & 0x1800) != 0x0800)
      return false;

   cart_enhanced_bank(cart, address & (cart_enhanced_bank_count(cart) - 1), 0);
   return true;
}

static uint8_t peek_sb(cart_enhanced_t *cart, uint16_t address)
{
   address &= 0x17ff + cart_enhanced_bank_count(cart);
   check_switch_sb(cart, address, 0);

   return address & 0x1000 ? 0 : PASS_PEEK(&cart->hotspot_pages[UPPER_PAGE(address)], address);
}

static bool poke_sb(cart_enhanced_t *cart, uint16_t address, uint8_t value)
{
   address &= 0x17ff + cart_enhanced_bank_count(cart);
   check_switch_sb(cart, address, 0);

   if (!(address & 0x1000))
      PASS_POKE(&cart->hotspot_pages[UPPER_PAGE(address)], address, value);

   return false;
}

/* 0FA0 */

static void install_0fa0(cart_enhanced_t *cart)
{
   system_page_access_t page;
   int i;

   install(cart);

   /* The hotspots are where the TIA is. A11 and A8 aren't connected, A10, A9
      and A7 are fixed, A6 and A5 choose the bank */
   cart->hotspot_pages[0] = *system_get_page_access(cart->base.system, 0x06a0);
   page_init(cart, &page, SYSTEM_PAGE_READ);
   for (i = 0; i < 4; i++)
   {
      const uint16_t address = ((i & 2) << 10) | ((i & 1) << 8);

      system_set_page_access(cart->base.system, 0x06a0 | address, &page);
      system_set_page_access(cart->base.system, 0x06c0 | address, &page);
   }

   cart_enhanced_bank(cart, cart->base.start_bank, 0);
}

static bool check_switch_0fa0(cart_enhanced_t *cart, uint16_t address, uint8_t value)
{
   (void)value;
   switch (address & 0x16e0)
   {
      case 0x06a0:
         cart_enhanced_bank(cart, 0, 0);
         return true;
      case 0x06c0:
         cart_enhanced_bank(cart, 1, 0);
         return true;
   }

   return false;
}

static uint8_t peek_0fa0(cart_enhanced_t *cart, uint16_t address)
{
   address &= cart->bank_mask;
   check_switch_0fa0(cart, address, 0);

   return PASS_PEEK(&cart->hotspot_pages[0], address);
}

static bool poke_0fa0(cart_enhanced_t *cart, uint16_t address, uint8_t value)
{
   address &= cart->bank_mask;
   check_switch_0fa0(cart, address, 0);

   if (!(address & 0x1000))
      PASS_POKE(&cart->hotspot_pages[0], address, value);

   return false;
}

/* UA and UASW */

static void install_ua(cart_enhanced_t *cart)
{
   system_page_access_t page;
   int i;

   install(cart);

   /* The hotspots are where the TIA is. A11, A10 and A8 aren't connected, A9
      is fixed, A7 is used by Brazilian ones, A6 and A5 choose the bank */
   cart->hotspot_pages[0] = *system_get_page_access(cart->base.system, 0x0220);
   cart->hotspot_pages[1] = *system_get_page_access(cart->base.system, 0x02a0);
   page_init(cart, &page, SYSTEM_PAGE_READ);
   for (i = 0; i < 16; i++)
   {
      const uint16_t address = ((i & 0xc) << 8) | ((i & 3) << 7);

      system_set_page_access(cart->base.system, 0x0220 | address, &page);
      system_set_page_access(cart->base.system, 0x0240 | address, &page);
   }

   cart_enhanced_bank(cart, cart->base.start_bank, 0);
}

static bool check_switch_ua(cart_enhanced_t *cart, uint16_t address, uint8_t value)
{
   const uint16_t swapped = cart->type->flags & CART_SWAPPED_HOTSPOTS ? 1 : 0;

   (void)value;
   switch (address & 0x1260)
   {
      case 0x0220:
         cart_enhanced_bank(cart, swapped, 0);
         return true;
      case 0x0240:
         cart_enhanced_bank(cart, swapped ^ 1, 0);
         return true;
   }

   return false;
}

static uint8_t peek_ua(cart_enhanced_t *cart, uint16_t address)
{
   address &= cart->bank_mask;
   check_switch_ua(cart, address, 0);

   return PASS_PEEK(&cart->hotspot_pages[(address & 0x80) >> 7], address);
}

static bool poke_ua(cart_enhanced_t *cart, uint16_t address, uint8_t value)
{
   address &= cart->bank_mask;
   check_switch_ua(cart, address, 0);

   if (!(address & 0x1000))
      PASS_POKE(&cart->hotspot_pages[(address & 0x80) >> 7], address, value);

   return false;
}

/* 3E, 3EX, 3E+ and 3F: writes to $3E and $3F of the TIA choose the bank */

static void setup_3ex(cart_enhanced_t *cart, const uint8_t *image, size_t size)
{
   /* The number of RAM banks, less one, is in the ROM */
   cart->ram_bank_count = size < 6 ? 1 : image[size - 6] + 1;
   cart->ram_size       = KB(2) * cart->ram_bank_count;
}

static void install_3e(cart_enhanced_t *cart)
{
   install(cart);
   claim_pages(cart, 0x0000, 0x0040, SYSTEM_PAGE_WRITE);
}

static bool check_switch_3e(cart_enhanced_t *cart, uint16_t address, uint8_t value)
{
   if (address == 0x003f)
      cart_enhanced_bank(cart, value, 0);
   else if (address == 0x003e)
      cart_enhanced_bank(cart, value + cart_enhanced_bank_count(cart), 0);
   else
      return false;

   return true;
}

static uint8_t peek_3e(cart_enhanced_t *cart, uint16_t address)
{
   if ((address & CARTRIDGE_ROM_MASK) < 0x0040)
      return tia_peek(cart->base.system->tia, address & CARTRIDGE_ROM_MASK);

   return peek(cart, address);
}

static bool poke_3e(cart_enhanced_t *cart, uint16_t address, uint8_t value)
{
   system_t *system      = cart->base.system;
   const uint16_t offset = address & CARTRIDGE_ROM_MASK;

   if (offset < 0x0040)
   {
      switch_bank(cart, offset, value);
      return system->tia_device.poke(system->tia_device.data, offset, value);
   }

   return poke(cart, address, value);
}

static void reset_3e_plus(cart_enhanced_t *cart)
{
   uint16_t segment;

   reset(cart);
   for (segment = 0; segment < 3; segment++)
      cart_enhanced_bank(cart, rng_next(cart->base.system->rng) % cart_enhanced_bank_count(cart),
                         segment);
   cart_enhanced_bank(cart, cart->base.start_bank, 3);
}

static bool check_switch_3e_plus(cart_enhanced_t *cart, uint16_t address, uint8_t value)
{
   if (address == 0x003f)
      cart_enhanced_bank(cart, value & 0x3f, value >> 6);
   else if (address == 0x003e)
      cart_enhanced_bank(cart, (value & 0x3f) + cart_enhanced_bank_count(cart), value >> 6);
   else
      return false;

   return true;
}

static void install_3f(cart_enhanced_t *cart)
{
   install(cart);
   claim_pages(cart, 0x0000, 0x0040, SYSTEM_PAGE_READWRITE);
}

static bool check_switch_3f(cart_enhanced_t *cart, uint16_t address, uint8_t value)
{
   if (address > 0x003f)
      return false;

   cart_enhanced_bank(cart, value % cart_enhanced_bank_count(cart), 0);
   return true;
}

/* CV: 1K of RAM, and at most 2K of ROM */

static bool set_initial_ram(cart_enhanced_t *cart, const uint8_t *data, size_t size)
{
   cart->initial_ram = (uint8_t*)malloc(size);
   if (!cart->initial_ram)
      return false;

   memcpy(cart->initial_ram, data, size);
   cart->initial_ram_size = size;
   return true;
}

static void setup_cv(cart_enhanced_t *cart, const uint8_t *image, size_t size)
{
   size_t i;

   if (size > 0 && size <= KB(2))
   {
      /* The ROM is in the second half, the first one is where RAM is */
      for (i = 0; i < KB(2); i++)
         cart->image[KB(2) + i] = image[i % size];
   }
   else if (size == KB(4))
   {
      /* Something was saved in RAM, such as a program for MagiCard */
      memcpy(cart->image, image + KB(2), KB(2));
      set_initial_ram(cart, image, KB(1));
   }
}

static void reset_cv(cart_enhanced_t *cart)
{
   if (cart->initial_ram)
      memcpy(cart->ram, cart->initial_ram, cart->initial_ram_size);
   else
      cartridge_initialize_ram(&cart->base, cart->ram, cart->ram_size, 0);

   cart->base.bank_changed = true;
}

/* F0: every access switches to the next bank */

static bool check_switch_f0(cart_enhanced_t *cart, uint16_t address, uint8_t value)
{
   (void)value;
   if (address != 0x1ff0)
      return false;

   cart_enhanced_bank(cart, (cart_enhanced_get_bank(cart, 0) + 1) & 0x0f, 0);
   return true;
}

/* FA2: RAM can be kept in the flash of a Harmony cartridge */

static void setup_fa2(cart_enhanced_t *cart, const uint8_t *image, size_t size)
{
   /* A 29K or 32K image has 1K of something else first */
   if (size >= KB(29))
   {
      cart->size = KB(28);
      memcpy(cart->image, image + KB(1), KB(28));
   }
}

void cart_fa2_set_flash_file(cart_enhanced_t *cart, const char *path)
{
   static const char suffix[] = "_flash.dat";
   const size_t len           = strlen(path);

   if (cart->type->ops->save || cart->type->hotspot != 0x1ff5)
      return;

   free(cart->flash_file);
   cart->flash_file = (char*)malloc(len + sizeof(suffix));
   if (cart->flash_file)
   {
      memcpy(cart->flash_file, path, len);
      memcpy(cart->flash_file + len, suffix, sizeof(suffix));
   }
}

void cart_fa2_flash(cart_enhanced_t *cart, enum cart_fa2_flash operation)
{
   static const uint8_t empty[256] = { 0 };
   serializer_t file;

   if (!cart->flash_file || !serializer_open(&file, cart->flash_file, SERIALIZER_READ_WRITE))
      return;

   if (operation == CART_FA2_READ)
      /* Zeros when it can't be read */
      serializer_get_byte_array(&file, cart->ram, cart->ram_size);
   else
   {
      serializer_put_byte_array(&file, operation == CART_FA2_ERASE ? empty : cart->ram,
                                cart->ram_size);
      if (!serializer_ok(&file))
         logger_error(operation == CART_FA2_ERASE
                      ? "CartridgeFA2: ERROR erasing score table"
                      : "CartridgeFA2: ERROR saving score table");
   }
   serializer_free(&file);
}

/* An access to $1FF4 starts the operation that the last byte of RAM asks for,
   1 to read and 2 to write. Bit 6 is set for as long as that takes on the
   real thing; then the byte is cleared, which means success. */
static uint8_t fa2_flash_status(cart_enhanced_t *cart)
{
   const uint8_t value   = cart->image[cart->segment_offset[0] + 0x0ff4];
   const uint64_t cycles = cart->base.system->cycles;

   if (cart->timeout == 0)
   {
      cart->timeout = cycles;
      if (cart->flash_file)
      {
         if (cart->ram[255] == CART_FA2_READ)
         {
            cart_fa2_flash(cart, CART_FA2_READ);
            cart->timeout += FA2_READ_CYCLES;
         }
         else if (cart->ram[255] == CART_FA2_WRITE)
         {
            cart_fa2_flash(cart, CART_FA2_WRITE);
            cart->timeout += FA2_WRITE_CYCLES;
         }
      }
      return value | 0x40;
   }

   /* A state of an earlier time may have been loaded meanwhile */
   if (cycles >= cart->timeout || cart->timeout - cycles > FA2_WRITE_CYCLES)
   {
      cart->timeout  = 0;
      cart->ram[255] = 0;
      return value & ~0x40;
   }

   return value | 0x40;
}

static uint8_t peek_fa2(cart_enhanced_t *cart, uint16_t address)
{
   if ((address & CARTRIDGE_ROM_MASK) == 0x0ff4 && cart->size == KB(28)
         && !cart->base.hotspots_locked)
      return fa2_flash_status(cart);

   return peek(cart, address);
}

static bool poke_fa2(cart_enhanced_t *cart, uint16_t address, uint8_t value)
{
   if ((address & CARTRIDGE_ROM_MASK) == 0x0ff4)
   {
      if (cart->size == KB(28) && !cart->base.hotspots_locked)
         fa2_flash_status(cart);
      return false;
   }

   return poke(cart, address, value);
}

/* FC: the bank is written first, and switched to by an access */

static void reset_fc(cart_enhanced_t *cart)
{
   reset(cart);
   cart->pending_bank = 0;
}

static bool check_switch_fc(cart_enhanced_t *cart, uint16_t address, uint8_t value)
{
   (void)value;
   if (address != 0x1ffc)
      return false;

   cart_enhanced_bank(cart, cart->pending_bank, 0);
   return true;
}

static bool poke_fc(cart_enhanced_t *cart, uint16_t address, uint8_t value)
{
   const uint16_t count = cart_enhanced_bank_count(cart);

   address &= cart->bank_mask;
   if (address == 0x0ff8)
      cart->pending_bank = value & 3;
   else if (address == 0x0ff9)
   {
      if (value << 2 < count)
         cart->pending_bank = (cart->pending_bank + (value << 2)) % count;
      else
         /* Both values are the same then, 4 and 4 or 5 and 5 */
         cart->pending_bank = value % count;
   }

   return false;
}

/* FE: the byte after an access to $01FE of the stack has the bank */

static void setup_fe(cart_enhanced_t *cart, const uint8_t *image, size_t size)
{
   (void)image;
   (void)size;
   cart->direct_peek = false;
}

static void install_fe(cart_enhanced_t *cart)
{
   install(cart);
   claim_pages(cart, 0x01c0, 0x0200, SYSTEM_PAGE_READWRITE);
}

static void reset_fe(cart_enhanced_t *cart)
{
   reset(cart);
   cart->latch = false;
}

static bool check_switch_fe(cart_enhanced_t *cart, uint16_t address, uint8_t value)
{
   if (cart->latch)
   {
      cart_enhanced_bank(cart, (value >> 5) ^ 7, 0);
      cart->latch = false;
      return true;
   }

   cart->latch = address == 0x01fe;
   return false;
}

static uint8_t peek_fe(cart_enhanced_t *cart, uint16_t address)
{
   const uint8_t value = address < 0x0200
                       ? m6532_peek(cart->base.system->riot, address) : ROM_AT(cart, address);

   check_switch_fe(cart, address, value);
   return value;
}

static bool poke_fe(cart_enhanced_t *cart, uint16_t address, uint8_t value)
{
   if (address < 0x0200)
      m6532_poke(cart->base.system->riot, address, value);
   check_switch_fe(cart, address, value);

   return false;
}

/* GL: four segments of 1K, twelve banks of RAM */

static void setup_gl(cart_enhanced_t *cart, const uint8_t *image, size_t size)
{
   cart->ram_bank_shift = cart->bank_shift;
   if (size == KB(6))
      set_initial_ram(cart, image + KB(4), KB(2));
}

static void install_gl(cart_enhanced_t *cart)
{
   static const uint16_t pages[] = { 0x480, 0x580, 0x680, 0x880, 0x980, 0xc80, 0xd80 };
   unsigned i;

   install(cart);
   for (i = 0; i < sizeof(pages) / sizeof(pages[0]); i++)
      claim_pages(cart, pages[i], pages[i] + 1, SYSTEM_PAGE_READ);

   cart->read_offset  = 0;
   cart->write_offset = 0;
}

static void reset_gl(cart_enhanced_t *cart)
{
   uint16_t segment;

   reset(cart);
   for (segment = 0; segment < 4; segment++)
      cart_enhanced_bank(cart, 0, segment);
   cart->base.bank_changed = true;

   cart->hotspot_pages[0] = *system_get_page_access(cart->base.system, 0x1fc0);

   cartridge_initialize_ram(&cart->base, cart->ram, cart->ram_size, 0);
   if (cart->initial_ram)
      memcpy(cart->ram, cart->initial_ram, cart->initial_ram_size);
}

static bool check_switch_gl(cart_enhanced_t *cart, uint16_t address, uint8_t value)
{
   uint16_t segment;

   (void)value;
   switch (address & 0x1f80)
   {
      case 0x0480: segment = 0; break;
      case 0x0580: segment = 1; break;
      case 0x0880: segment = 2; break;
      case 0x0980: segment = 3; break;

      case 0x0c80:
         cart->latch = (address & 0x30) == 0x30;
         if (cart->latch)
            claim_pages(cart, 0x1fc0, 0x2000, SYSTEM_PAGE_READ);
         else
            system_set_page_access(cart->base.system, 0x1fc0, &cart->hotspot_pages[0]);
         return true;

      default:
         return false;
   }

   cart_enhanced_bank(cart, address & 0x0f, segment);
   return true;
}

static uint8_t peek_gl(cart_enhanced_t *cart, uint16_t address)
{
   const uint16_t offset = address & CARTRIDGE_ADDRESS_MASK;

   /* Enough for the ROM to find the PROM */
   if (cart->latch && offset >= 0x1fc0 && offset <= 0x1fdf)
      return 0;

   check_switch_gl(cart, address, 0);
   return cart->base.write_port_values[address & 0xff];
}

/* TVBOY: one switch, then the bank is fixed */

static bool check_switch_tvboy(cart_enhanced_t *cart, uint16_t address, uint8_t value)
{
   (void)value;
   if (address < 0x1800 || address > 0x187f)
      return false;

   cart_enhanced_bank(cart, address & (cart_enhanced_bank_count(cart) - 1), 0);
   return true;
}

static bool bank_tvboy(cart_enhanced_t *cart, uint16_t which, uint16_t segment)
{
   (void)segment;
   if (cart->latch || !bank(cart, which, 0))
      return false;

   /* Bank 0 is the one it starts with */
   cart->latch = which != 0;
   return true;
}

/* WD: a bank is an order of four segments, and comes some cycles late */

const uint8_t cart_wd_segments[8][4] = {
   { 0, 0, 1, 3 },
   { 0, 1, 2, 3 },
   { 4, 5, 6, 7 },
   { 7, 4, 2, 3 },
   { 0, 0, 6, 7 },
   { 0, 1, 7, 6 },
   { 2, 3, 4, 5 },
   { 6, 0, 5, 1 }
};

static void setup_wd(cart_enhanced_t *cart, const uint8_t *image, size_t size)
{
   cart->direct_peek = false;
   if (size == KB(8) + 3)
   {
      /* A bad dump, with two banks swapped */
      memcpy(cart->image + KB(2), image + KB(3), KB(1));
      memcpy(cart->image + KB(3), image + KB(2), KB(1));
   }
}

static void install_wd(cart_enhanced_t *cart)
{
   install(cart);
   claim_pages(cart, 0x0000, 0x0040, SYSTEM_PAGE_READ);
}

static void reset_wd(cart_enhanced_t *cart)
{
   reset(cart);
   cart->timeout      = 0;
   cart->pending_bank = WD_NO_BANK;
}

static bool check_switch_wd(cart_enhanced_t *cart, uint16_t address, uint8_t value)
{
   (void)cart;
   (void)address;
   (void)value;
   return false;
}

static bool bank_wd(cart_enhanced_t *cart, uint16_t which, uint16_t segment)
{
   if (cart->base.hotspots_locked)
      return false;

   cart->current_bank = which % cart_enhanced_bank_count(cart);
   for (segment = 0; segment < 4; segment++)
      bank(cart, cart_wd_segments[cart->current_bank][segment], segment);

   return true;
}

static uint8_t peek_wd(cart_enhanced_t *cart, uint16_t address)
{
   system_t *system = cart->base.system;

   if (!cart->base.hotspots_locked && cart->pending_bank != WD_NO_BANK
         && system->cycles > cart->timeout + 3)
   {
      bank_wd(cart, cart->pending_bank, 0);
      cart->pending_bank = WD_NO_BANK;
   }

   if (address & 0x1000)
      return peek(cart, address);

   if (!cart->base.hotspots_locked && (address & 0x00ff) >= 0x30 && (address & 0x00ff) <= 0x3f)
   {
      cart->timeout      = system->cycles;
      cart->pending_bank = address & 0x000f;
   }

   return tia_peek(system->tia, address);
}

static bool poke_wd(cart_enhanced_t *cart, uint16_t address, uint8_t value)
{
   system_t *system = cart->base.system;

   if (address < 0x0040)
      return system->tia_device.poke(system->tia_device.data, address, value);

   return poke(cart, address, value);
}

static void save_wd(const cart_enhanced_t *cart, serializer_t *out)
{
   serializer_put_short(out, cart->current_bank);
   serializer_put_long(out, cart->timeout);
   serializer_put_short(out, cart->pending_bank);
}

static void load_wd(cart_enhanced_t *cart, serializer_t *in)
{
   cart->current_bank = serializer_get_short(in);
   cart->timeout      = serializer_get_long(in);
   cart->pending_bank = serializer_get_short(in);
   bank_wd(cart, cart->current_bank, 0);
}

/* X07: hotspots nearly everywhere below $1000 */

static void install_x07(cart_enhanced_t *cart)
{
   install(cart);
   claim_pages(cart, 0x0000, 0x1000, SYSTEM_PAGE_READWRITE);
}

static bool check_switch_x07(cart_enhanced_t *cart, uint16_t address, uint8_t value)
{
   (void)value;
   if ((address & 0x180f) == 0x080d)
      cart_enhanced_bank(cart, (address & 0xf0) >> 4, 0);
   else if (!(address & 0x1880) && (cart_enhanced_get_bank(cart, 0) & 0x0e) == 0x0e)
      cart_enhanced_bank(cart, ((address & 0x40) >> 6) | 0x0e, 0);
   else
      return false;

   return true;
}

static uint8_t peek_x07(cart_enhanced_t *cart, uint16_t address)
{
   uint8_t value    = 0;
   system_t *system = cart->base.system;

   if (address & 0x0080)
      value = m6532_peek(system->riot, address);
   else if (!(address & 0x0200))
      value = tia_peek(system->tia, address);

   check_switch_x07(cart, address, 0);
   return value;
}

static bool poke_x07(cart_enhanced_t *cart, uint16_t address, uint8_t value)
{
   system_t *system = cart->base.system;

   if (address & 0x0080)
      m6532_poke(system->riot, address, value);
   else if (!(address & 0x0200))
      tia_poke(system->tia, address, value);

   check_switch_x07(cart, address, 0);
   return false;
}

/* DPC: F8, and a chip with data fetchers, sound and random numbers */

static void setup_dpc(cart_enhanced_t *cart, const uint8_t *image, size_t size)
{
   (void)image;
   (void)size;
   memset(&cart->dpc, 0, sizeof(cart->dpc));
   cart->dpc.display_image = cart->image + KB(8);
   cart->dpc.random_number = 1;
   cart_enhanced_console_changed(cart, 0);
}

static void install_dpc(cart_enhanced_t *cart)
{
   install(cart);

   cart->rom_offset = 0x80;
   cartridge_create_access_arrays(&cart->base, KB(8));
   cart_enhanced_bank(cart, cart->base.start_bank, 0);

   claim_pages(cart, 0x1000, 0x1080, SYSTEM_PAGE_READWRITE);
}

static void reset_dpc(cart_enhanced_t *cart)
{
   reset(cart);

   cart->dpc.audio_cycles      = 0;
   cart->dpc.fractional_clocks = 0.0;
   cart->dpc.pitch             = cart->base.host.config(cart->base.host.data, CARTRIDGE_DPC_PITCH);
}

static void dpc_clock_random(cart_dpc_t *dpc)
{
   /* The NOT of the EOR of bits 7, 5, 4 and 3 goes in */
   static const uint8_t bits[16] = {
      1, 0, 0, 1, 0, 1, 1, 0, 0, 1, 1, 0, 1, 0, 0, 1
   };

   dpc->random_number = (uint8_t)((dpc->random_number << 1)
      | bits[((dpc->random_number >> 3) & 0x07) | ((dpc->random_number & 0x80) >> 4)]);
}

static void dpc_update_music(cart_dpc_t *dpc, uint64_t now)
{
   int i;
   uint32_t whole;
   const uint32_t cycles = (uint32_t)(now - dpc->audio_cycles);
   const double clocks   = ((dpc->pitch * cycles) / dpc->clock_rate) + dpc->fractional_clocks;

   whole                  = (uint32_t)clocks;
   dpc->audio_cycles      = now;
   dpc->fractional_clocks = clocks - (double)whole;
   if (whole == 0)
      return;

   for (i = 5; i <= 7; i++)
   {
      int32_t low = 0;

      if (!dpc->music_mode[i - 5])
         continue;

      if (dpc->tops[i] != 0)
      {
         const int32_t top = dpc->tops[i] + 1;

         low = (int32_t)(dpc->counters[i] & 0x00ff) - (int32_t)(whole % (uint32_t)top);
         if (low < 0)
            low += top;
      }

      if (low <= dpc->bottoms[i])
         dpc->flags[i] = 0x00;
      else if (low <= dpc->tops[i])
         dpc->flags[i] = 0xff;

      dpc->counters[i] = (uint16_t)((dpc->counters[i] & 0x0700) | low);
   }
}

static uint8_t peek_dpc(cart_enhanced_t *cart, uint16_t address)
{
   static const uint8_t amplitudes[8] = {
      0x00, 0x04, 0x05, 0x09, 0x06, 0x0a, 0x0b, 0x0f
   };
   cart_dpc_t *dpc       = &cart->dpc;
   const uint16_t offset = address & CARTRIDGE_ROM_MASK;
   const unsigned index  = address & 0x07;
   uint8_t result        = 0;

   /* The debugger must not change anything */
   if (cart->base.hotspots_locked)
      return cart->image[cart->segment_offset[0] + offset];

   /* On the chip every access clocks it, but these are what matters */
   dpc_clock_random(dpc);

   if (offset >= 0x0040)
      return peek(cart, address);

   if ((dpc->counters[index] & 0x00ff) == dpc->tops[index])
      dpc->flags[index] = 0xff;
   else if ((dpc->counters[index] & 0x00ff) == dpc->bottoms[index])
      dpc->flags[index] = 0x00;

   switch ((offset >> 3) & 0x07)
   {
      case 0x00:
         if (index < 4)
            result = dpc->random_number;
         else
         {
            dpc_update_music(dpc, cart->base.system->cycles);
            result = amplitudes[(dpc->music_mode[0] && dpc->flags[5] ? 1 : 0)
                              | (dpc->music_mode[1] && dpc->flags[6] ? 2 : 0)
                              | (dpc->music_mode[2] && dpc->flags[7] ? 4 : 0)];
         }
         break;

      case 0x01:  /* display data */
         result = dpc->display_image[2047 - dpc->counters[index]];
         break;

      case 0x02:  /* display data and the flag */
         result = dpc->display_image[2047 - dpc->counters[index]] & dpc->flags[index];
         break;

      case 0x07:
         result = dpc->flags[index];
         break;
   }

   if (index < 5 || !dpc->music_mode[index - 5])
      dpc->counters[index] = (dpc->counters[index] - 1) & 0x07ff;

   return result;
}

static bool poke_dpc(cart_enhanced_t *cart, uint16_t address, uint8_t value)
{
   cart_dpc_t *dpc       = &cart->dpc;
   const uint16_t offset = address & CARTRIDGE_ROM_MASK;
   const unsigned index  = address & 0x07;

   dpc_clock_random(dpc);

   if (offset < 0x0040 || offset >= 0x0080)
   {
      poke(cart, address, value);
      return false;
   }

   switch ((offset >> 3) & 0x07)
   {
      case 0x00:
         dpc->tops[index]  = value;
         dpc->flags[index] = 0x00;
         break;

      case 0x01:
         dpc->bottoms[index] = value;
         break;

      case 0x02:  /* the low byte of the counter, which music takes from the top */
         dpc->counters[index] = (dpc->counters[index] & 0x0700)
            | (index >= 5 && dpc->music_mode[index - 5] ? dpc->tops[index] : value);
         break;

      case 0x03:  /* the high bits, and the mode; the clock source isn't handled */
         dpc->counters[index] = ((value & 0x07) << 8) | (dpc->counters[index] & 0x00ff);
         if (index >= 5)
            dpc->music_mode[index - 5] = (value & 0x10) != 0;
         break;

      case 0x06:
         dpc->random_number = 1;
         break;
   }

   return false;
}

static void save_dpc(const cart_enhanced_t *cart, serializer_t *out)
{
   int i;
   const cart_dpc_t *dpc = &cart->dpc;

   serializer_put_byte_array(out, dpc->tops, 8);
   serializer_put_byte_array(out, dpc->bottoms, 8);
   serializer_put_short_array(out, dpc->counters, 8);
   serializer_put_byte_array(out, dpc->flags, 8);
   for (i = 0; i < 3; i++)
      serializer_put_bool(out, dpc->music_mode[i]);
   serializer_put_byte(out, dpc->random_number);
   serializer_put_long(out, dpc->audio_cycles);
   serializer_put_double(out, dpc->fractional_clocks);
}

static void load_dpc(cart_enhanced_t *cart, serializer_t *in)
{
   int i;
   cart_dpc_t *dpc = &cart->dpc;

   serializer_get_byte_array(in, dpc->tops, 8);
   serializer_get_byte_array(in, dpc->bottoms, 8);
   serializer_get_short_array(in, dpc->counters, 8);
   serializer_get_byte_array(in, dpc->flags, 8);
   for (i = 0; i < 8; i++)
      dpc->counters[i] &= 0x07ff;
   for (i = 0; i < 3; i++)
      dpc->music_mode[i] = serializer_get_bool(in);
   dpc->random_number     = serializer_get_byte(in);
   dpc->audio_cycles      = serializer_get_long(in);
   dpc->fractional_clocks = serializer_get_double(in);
}

/* The table */

static const cart_enhanced_ops_t ops_plain = {
   NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL };
static const cart_enhanced_ops_t ops_2k = {
   setup_2k, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL };
static const cart_enhanced_ops_t ops_03e0 = {
   NULL, install_03e0, reset_e0, check_switch_03e0, NULL, peek_03e0, poke_03e0, NULL, NULL };
static const cart_enhanced_ops_t ops_0840 = {
   NULL, install_upper, NULL, check_switch_0840, NULL, peek_0840, poke_0840, NULL, NULL };
static const cart_enhanced_ops_t ops_0fa0 = {
   NULL, install_0fa0, NULL, check_switch_0fa0, NULL, peek_0fa0, poke_0fa0, NULL, NULL };
static const cart_enhanced_ops_t ops_3e = {
   NULL, install_3e, NULL, check_switch_3e, NULL, peek_3e, poke_3e, NULL, NULL };
static const cart_enhanced_ops_t ops_3ex = {
   setup_3ex, install_3e, NULL, check_switch_3e, NULL, peek_3e, poke_3e, NULL, NULL };
static const cart_enhanced_ops_t ops_3ep = {
   NULL, install_3e, reset_3e_plus, check_switch_3e_plus, NULL, peek_3e, poke_3e, NULL, NULL };
static const cart_enhanced_ops_t ops_3f = {
   NULL, install_3f, NULL, check_switch_3f, NULL, NULL, NULL, NULL, NULL };
static const cart_enhanced_ops_t ops_cv = {
   setup_cv, NULL, reset_cv, NULL, NULL, NULL, NULL, NULL, NULL };
static const cart_enhanced_ops_t ops_dpc = {
   setup_dpc, install_dpc, reset_dpc, NULL, NULL, peek_dpc, poke_dpc, save_dpc, load_dpc };
static const cart_enhanced_ops_t ops_e0 = {
   NULL, NULL, reset_e0, check_switch_e0, NULL, NULL, NULL, NULL, NULL };
static const cart_enhanced_ops_t ops_f0 = {
   NULL, NULL, NULL, check_switch_f0, NULL, NULL, NULL, NULL, NULL };
static const cart_enhanced_ops_t ops_fa2 = {
   setup_fa2, NULL, NULL, NULL, NULL, peek_fa2, poke_fa2, NULL, NULL };
static const cart_enhanced_ops_t ops_fc = {
   NULL, NULL, reset_fc, check_switch_fc, NULL, NULL, poke_fc, NULL, NULL };
static const cart_enhanced_ops_t ops_fe = {
   setup_fe, install_fe, reset_fe, check_switch_fe, NULL, peek_fe, poke_fe, save_latch,
   load_latch };
static const cart_enhanced_ops_t ops_gl = {
   setup_gl, install_gl, reset_gl, check_switch_gl, NULL, peek_gl, NULL, NULL, NULL };
static const cart_enhanced_ops_t ops_mdm = {
   NULL, install_mdm, reset_unlocked, check_switch_mdm, bank_mdm, peek_mdm, poke_mdm,
   save_latch, load_latch };
static const cart_enhanced_ops_t ops_sb = {
   NULL, install_upper, NULL, check_switch_sb, NULL, peek_sb, poke_sb, NULL, NULL };
static const cart_enhanced_ops_t ops_tvboy = {
   NULL, NULL, reset_unlocked, check_switch_tvboy, bank_tvboy, NULL, NULL, save_latch,
   load_latch };
static const cart_enhanced_ops_t ops_ua = {
   NULL, install_ua, NULL, check_switch_ua, NULL, peek_ua, poke_ua, NULL, NULL };
static const cart_enhanced_ops_t ops_wd = {
   setup_wd, install_wd, reset_wd, check_switch_wd, bank_wd, peek_wd, poke_wd, save_wd,
   load_wd };
static const cart_enhanced_ops_t ops_x07 = {
   NULL, install_x07, NULL, check_switch_x07, NULL, peek_x07, poke_x07, NULL, NULL };

typedef struct type_entry
{
   enum bankswitch_type type;
   cart_enhanced_type_t info;
} type_entry_t;

/* ops, name, ROM size, RAM size, first hotspot, startup bank, hotspots,
   bank shift, RAM banks, flags */
static const type_entry_t types[] = {
   { BS_03E0,  { &ops_03e0,  "Cartridge03E0",  KB(8),   0, 0x0380, 0, 0, 10, 0, 0 } },
   { BS_0840,  { &ops_0840,  "Cartridge0840",  KB(8),   0, 0x0840, 0, 0, 12, 0, 0 } },
   { BS_0FA0,  { &ops_0fa0,  "Cartridge0FA0",  KB(8),   0, 0x06a0, 1, 0, 12, 0,
                 CART_FIXED_START_BANK } },
   { BS_2K,    { &ops_2k,    "Cartridge2K",    KB(2),   0, 0, 0, 0, 12, 0, 0 } },
   { BS_3E,    { &ops_3e,    "Cartridge3E",    CART_SIZE_2K_BANKS, KB(32), 0, 0, 0, 11, 32,
                 CART_RAM_WRITE_HIGH } },
   { BS_3EX,   { &ops_3ex,   "Cartridge3EX",   CART_SIZE_2K_BANKS, KB(32), 0, 0, 0, 11, 32,
                 CART_RAM_WRITE_HIGH } },
   { BS_3EP,   { &ops_3ep,   "Cartridge3E+",   CART_SIZE_1K_BANKS, KB(32), 0, 0, 0, 10, 64,
                 CART_RAM_WRITE_HIGH | CART_FIXED_START_BANK } },
   { BS_3F,    { &ops_3f,    "Cartridge3F",    CART_SIZE_POWER_OF_TWO, 0, 0x003f, 0, 0, 11, 0, 0 } },
   { BS_4K,    { &ops_plain, "Cartridge4K",    KB(4),   0, 0, 0, 0, 12, 0, 0 } },
   { BS_4KSC,  { &ops_plain, "Cartridge4KSC",  KB(4),   0x80, 0, 0, 0, 12, 0, 0 } },
   { BS_BF,    { &ops_plain, "CartridgeBF",    KB(256), 0, 0x1f80, 1, 64, 12, 0, 0 } },
   { BS_BFSC,  { &ops_plain, "CartridgeBFSC",  KB(256), 0x80, 0x1f80, 15, 64, 12, 0, 0 } },
   { BS_CV,    { &ops_cv,    "CartridgeCV",    KB(4),   KB(1), 0, 0, 0, 12, 0,
                 CART_RAM_WRITE_HIGH } },
   { BS_DF,    { &ops_plain, "CartridgeDF",    KB(128), 0, 0x1fc0, 15, 32, 12, 0, 0 } },
   { BS_DFSC,  { &ops_plain, "CartridgeDFSC",  KB(128), 0x80, 0x1fc0, 15, 32, 12, 0, 0 } },
   { BS_DPC,   { &ops_dpc,   "CartridgeDPC",   KB(10),  0, 0x1ff8, 1, 2, 12, 0, 0 } },
   { BS_E0,    { &ops_e0,    "CartridgeE0",    KB(8),   0, 0x1fe0, 0, 0, 10, 0, 0 } },
   { BS_EF,    { &ops_plain, "CartridgeEF",    KB(64),  0, 0x1fe0, 1, 16, 12, 0, 0 } },
   { BS_EFSC,  { &ops_plain, "CartridgeEFSC",  KB(64),  0x80, 0x1fe0, 15, 16, 12, 0, 0 } },
   { BS_F0,    { &ops_f0,    "CartridgeF0",    KB(64),  0, 0x1ff0, 15, 0, 12, 0, 0 } },
   { BS_F4,    { &ops_plain, "CartridgeF4",    KB(32),  0, 0x1ff4, 0, 8, 12, 0, 0 } },
   { BS_F4SC,  { &ops_plain, "CartridgeF4SC",  KB(32),  0x80, 0x1ff4, 0, 8, 12, 0,
                 CART_RAM_NO_CODE } },
   { BS_F6,    { &ops_plain, "CartridgeF6",    KB(16),  0, 0x1ff6, 0, 4, 12, 0, 0 } },
   { BS_F6SC,  { &ops_plain, "CartridgeF6SC",  KB(16),  0x80, 0x1ff6, 0, 4, 12, 0,
                 CART_RAM_NO_CODE } },
   { BS_F8,    { &ops_plain, "CartridgeF8",    KB(8),   0, 0x1ff8, 1, 2, 12, 0, 0 } },
   { BS_F8SC,  { &ops_plain, "CartridgeF8SC",  KB(8),   0x80, 0x1ff8, 1, 2, 12, 0,
                 CART_RAM_NO_CODE } },
   { BS_FA,    { &ops_plain, "CartridgeFA",    KB(12),  0x100, 0x1ff8, 2, 3, 12, 0, 0 } },
   { BS_FA2,   { &ops_fa2,   "CartridgeFA2",   KB(28),  0x100, 0x1ff5, 0, 7, 12, 0, 0 } },
   { BS_FC,    { &ops_fc,    "CartridgeFC",    CART_SIZE_POWER_OF_TWO, 0, 0x1ff8, 0, 0, 12, 0, 0 } },
   { BS_FE,    { &ops_fe,    "CartridgeFE",    CART_SIZE_IMAGE, 0, 0x01fe, 0, 0, 12, 0, 0 } },
   { BS_GL,    { &ops_gl,    "CartridgeGL",    KB(4),   KB(12), 0, 0, 0, 10, 12, 0 } },
   { BS_MDM,   { &ops_mdm,   "CartridgeMDM",   CART_SIZE_POWER_OF_TWO, 0, 0x0800, 0, 0, 12, 0,
                 CART_FIXED_START_BANK } },
   { BS_SB,    { &ops_sb,    "CartridgeSB",    CART_SIZE_POWER_OF_TWO, 0, 0x0800, 0xffff, 0, 12, 0, 0 } },
   { BS_TVBOY, { &ops_tvboy, "CartridgeTVBoy", KB(512), 0, 0x1800, 0, 0, 12, 0, 0 } },
   { BS_UA,    { &ops_ua,    "CartridgeUA",    KB(8),   0, 0x0220, 0, 0, 12, 0, 0 } },
   { BS_UASW,  { &ops_ua,    "CartridgeUASW",  KB(8),   0, 0x0220, 0, 0, 12, 0,
                 CART_SWAPPED_HOTSPOTS } },
   { BS_WD,    { &ops_wd,    "CartridgeWD",    KB(8),   0x40, 0x0030, 0, 0, 10, 0,
                 CART_RAM_WRITE_HIGH | CART_FIXED_START_BANK } },
   { BS_WDSW,  { &ops_wd,    "CartridgeWD",    KB(8),   0x40, 0x0030, 0, 0, 10, 0,
                 CART_RAM_WRITE_HIGH | CART_FIXED_START_BANK } },
   { BS_X07,   { &ops_x07,   "CartridgeX07",   KB(64),  0, 0, 0, 0, 12, 0, 0 } }
};

const cart_enhanced_type_t *cart_enhanced_type(enum bankswitch_type type)
{
   size_t i;

   for (i = 0; i < sizeof(types) / sizeof(types[0]); i++)
      if (types[i].type == type)
         return &types[i].info;

   return NULL;
}

static size_t rom_size(const cart_enhanced_type_t *type, size_t size)
{
   size_t next = 1;

   switch (type->size)
   {
      case CART_SIZE_IMAGE:
         return size;

      case CART_SIZE_POWER_OF_TWO:
         while (next < size)
            next <<= 1;
         return next;

      case CART_SIZE_2K_BANKS:
         return (size + KB(2) - 1) / KB(2) * KB(2);

      case CART_SIZE_1K_BANKS:
         return size < KB(4) ? KB(4) : (size + KB(1) - 1) / KB(1) * KB(1);
   }

   return type->size;
}

bool cart_enhanced_init(cart_enhanced_t *cart, enum bankswitch_type which,
                        const uint8_t *image, size_t size)
{
   const cart_enhanced_type_t *type = cart_enhanced_type(which);
   size_t capacity;

   cart->type             = type;
   cart->image            = NULL;
   cart->ram              = NULL;
   cart->initial_ram      = NULL;
   cart->flash_file       = NULL;
   cart->initial_ram_size = 0;
   cart->timeout          = 0;
   cart->bank_size        = KB(4);
   cart->bank_mask        = CARTRIDGE_ROM_MASK;
   cart->bank_segments    = 1;
   cart->ram_bank_shift   = 0;
   cart->ram_mask         = 0;
   cart->rom_offset       = 0;
   cart->write_offset     = 0;
   cart->read_offset      = 0;
   cart->pending_bank     = 0;
   cart->current_bank     = 0;
   cart->direct_peek      = true;
   cart->latch            = false;
   memset(cart->segment_offset, 0, sizeof(cart->segment_offset));
   memset(cart->hotspot_pages, 0, sizeof(cart->hotspot_pages));

   if (!type)
      return false;

   cart->size           = rom_size(type, size);
   if (cart->size < (size_t)1 << type->bank_shift)
      cart->size        = (size_t)1 << type->bank_shift;
   cart->ram_size       = type->ram_size;
   cart->bank_shift     = type->bank_shift;
   cart->ram_bank_count = type->ram_bank_count;
   cart->ram_write_high = (type->flags & CART_RAM_WRITE_HIGH) != 0;

   if (size != cart->size)
   {
      char text[128];

      if (size > cart->size)
         sprintf(text, "ROM larger than expected (%lu > %lu), truncating %lu bytes\n",
                 (unsigned long)size, (unsigned long)cart->size,
                 (unsigned long)(size - cart->size));
      else
         sprintf(text, "ROM smaller than expected (%lu < %lu), appending %lu bytes\n",
                 (unsigned long)size, (unsigned long)cart->size,
                 (unsigned long)(cart->size - size));
      logger_info(text);
   }

   /* Never less than a segment can show, zeros behind the ROM */
   capacity = cart->size < KB(4) ? KB(4) : cart->size;
   if (!(cart->image = (uint8_t*)calloc(capacity, 1)))
      return false;
   memcpy(cart->image, image, size < cart->size ? size : cart->size);

   plus_rom_initialize(&cart->base.plus_rom, cart->image, cart->size);

   if (type->ops->setup)
      type->ops->setup(cart, image, size);

   if (cart->ram_size > 0 && !(cart->ram = (uint8_t*)calloc(cart->ram_size, 1)))
      return false;

   return true;
}

void cart_enhanced_free(cart_enhanced_t *cart)
{
   free(cart->image);
   free(cart->ram);
   free(cart->initial_ram);
   free(cart->flash_file);
   cart->image       = NULL;
   cart->ram         = NULL;
   cart->initial_ram = NULL;
   cart->flash_file  = NULL;
}

void cart_enhanced_install(cart_enhanced_t *cart, system_t *system)
{
   cart->base.system = system;
   if (cart->type->ops->install)
      cart->type->ops->install(cart);
   else
      install(cart);
}

void cart_enhanced_reset(cart_enhanced_t *cart)
{
   if (cart->type->ops->reset)
      cart->type->ops->reset(cart);
   else
      reset(cart);
}

void cart_enhanced_console_changed(cart_enhanced_t *cart, unsigned timing)
{
   /* Of the CPU: NTSC, PAL and SECAM */
   static const double rates[3] = { 1193191.66666667, 1182298.0, 1187500.0 };

   if (timing < 3)
      cart->dpc.clock_rate = rates[timing];
}

uint8_t cart_enhanced_peek(cart_enhanced_t *cart, uint16_t address)
{
   return cart->type->ops->peek ? cart->type->ops->peek(cart, address) : peek(cart, address);
}

bool cart_enhanced_poke(cart_enhanced_t *cart, uint16_t address, uint8_t value)
{
   return cart->type->ops->poke ? cart->type->ops->poke(cart, address, value)
                                : poke(cart, address, value);
}

bool cart_enhanced_bank(cart_enhanced_t *cart, uint16_t which, uint16_t segment)
{
   return cart->type->ops->bank ? cart->type->ops->bank(cart, which, segment)
                                : bank(cart, which, segment);
}

uint16_t cart_enhanced_get_bank(const cart_enhanced_t *cart, uint16_t address)
{
   if (cart->type->ops == &ops_wd)
      return cart->current_bank;
   return (uint16_t)(cart->segment_offset[SEGMENT_OF(cart, address)] >> cart->bank_shift);
}

bool cart_enhanced_can_execute(const cart_enhanced_t *cart, uint16_t pc)
{
   return !(pc & 0x1000) || (pc & CARTRIDGE_ROM_MASK) >= cart->rom_offset
       || !(cart->type->flags & CART_RAM_NO_CODE);
}

bool cart_enhanced_patch(cart_enhanced_t *cart, uint16_t address, uint8_t value)
{
   /* The registers of the DPC */
   if (cart->type->ops == &ops_dpc
         && (address & CARTRIDGE_ADDRESS_MASK) < CARTRIDGE_ROM_OFFSET + cart->rom_offset)
      return false;

   if (is_ram_bank(cart, address))
      cart->ram[RAM_BANK_OFFSET(cart, address) + (address & cart->ram_mask)] = value;
   else if (cart->ram_size > 0 && (address & CARTRIDGE_ROM_MASK) < cart->rom_offset)
   {
      /* Unlike a write, this also changes RAM through its read port */
      cart->ram[address & cart->ram_mask] = value;
      system_poke(cart->base.system, address, value, 0);
   }
   else
      ROM_AT(cart, address) = value;

   return cart->base.bank_changed = true;
}

bool cart_enhanced_save(const cart_enhanced_t *cart, serializer_t *out)
{
   serializer_put_int_array(out, cart->segment_offset, cart->bank_segments);
   if (cart->ram_size > 0)
      serializer_put_byte_array(out, cart->ram, cart->ram_size);
   if (plus_rom_is_valid(&cart->base.plus_rom) && !plus_rom_save(&cart->base.plus_rom, out))
      return false;
   if (cart->type->ops->save)
      cart->type->ops->save(cart, out);

   return serializer_ok(out);
}

bool cart_enhanced_load(cart_enhanced_t *cart, serializer_t *in)
{
   uint16_t i;

   serializer_get_int_array(in, cart->segment_offset, cart->bank_segments);
   if (cart->ram_size > 0)
      serializer_get_byte_array(in, cart->ram, cart->ram_size);
   if (plus_rom_is_valid(&cart->base.plus_rom) && !plus_rom_load(&cart->base.plus_rom, in))
      return false;

   /* A lock on banking counts from here on, the bank has to come back first */
   if (cart->type->ops->bank)
      cart->latch = false;
   for (i = 0; i < cart->bank_segments; i++)
      cart_enhanced_bank(cart, cart_enhanced_segment_bank(cart, i), i);

   if (cart->type->ops->load)
      cart->type->ops->load(cart, in);

   return serializer_ok(in);
}

void cart_enhanced_save_carried(const cart_enhanced_t *cart, serializer_t *out)
{
   if (cart->type->ops == &ops_fa2)
      serializer_put_long(out, cart->timeout);
}

void cart_enhanced_load_carried(cart_enhanced_t *cart, serializer_t *in)
{
   if (cart->type->ops == &ops_fa2)
      cart->timeout = serializer_get_long(in);
}

static uint8_t device_peek(void *data, uint16_t address)
{
   return cart_enhanced_peek((cart_enhanced_t*)data, address);
}

static bool device_poke(void *data, uint16_t address, uint8_t value)
{
   return cart_enhanced_poke((cart_enhanced_t*)data, address, value);
}

static void device_install(void *data, system_t *system)
{
   cart_enhanced_install((cart_enhanced_t*)data, system);
}

static void device_reset(void *data)
{
   cart_enhanced_reset((cart_enhanced_t*)data);
}

static void device_console_changed(void *data, unsigned timing)
{
   cart_enhanced_console_changed((cart_enhanced_t*)data, timing);
}

static bool device_save(void *data, serializer_t *out)
{
   return cart_enhanced_save((const cart_enhanced_t*)data, out);
}

static bool device_load(void *data, serializer_t *in)
{
   return cart_enhanced_load((cart_enhanced_t*)data, in);
}

void cart_enhanced_device(cart_enhanced_t *cart, system_device_t *device)
{
   device->data                    = cart;
   device->peek                    = device_peek;
   device->poke                    = device_poke;
   device->install                 = device_install;
   device->reset                   = device_reset;
   device->console_changed         = device_console_changed;
   device->save                    = device_save;
   device->load                    = device_load;
   device->get_access_flags        = NULL;
   device->set_access_flags        = NULL;
   device->increase_access_counter = NULL;
}
