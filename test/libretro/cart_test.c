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

/*
  Checks the cartridges with whole banks by themselves: switching, the two
  ports of extra RAM, patching and states.

  Build and run, from the top of the tree:

    cc -std=c89 -D_GNU_SOURCE -Isrc/emucore -Isrc/emucore/tia -Isrc/common \
       -Ilibretro-common/include test/libretro/cart_test.c \
       src/emucore/cart_enhanced.c src/emucore/cartridge.c \
       src/emucore/plus_rom.c src/emucore/serializer.c \
       src/emucore/bankswitch.c src/common/logger.c \
       libretro-common/string/stdstring.c libretro-common/compat/compat_strl.c \
       libretro-common/encodings/encoding_utf.c -o cart_test && ./cart_test
*/
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cart_enhanced.h"
#include "logger.h"

struct tia;
struct m6532;

static int failures;
static system_t sys;
static system_device_t device;
static system_device_t other;
static rng_t rng;
static uint8_t image[512 * 1024];

static void check(int ok, const char *name, const char *what)
{
   if (!ok)
   {
      printf("FAIL: %s: %s\n", name, what);
      failures++;
   }
}

/* What the cartridges pass accesses on to */

uint8_t tia_peek(struct tia *tia, uint16_t address)
{
   (void)tia;
   return (uint8_t)address;
}

void tia_poke(struct tia *tia, uint16_t address, uint8_t value)
{
   (void)tia;
   (void)address;
   (void)value;
}

uint8_t m6532_peek(struct m6532 *riot, uint16_t address)
{
   (void)riot;
   return (uint8_t)address;
}

bool m6532_poke(struct m6532 *riot, uint16_t address, uint8_t value)
{
   (void)riot;
   (void)address;
   (void)value;
   return true;
}

static uint8_t other_peek(void *data, uint16_t address)
{
   (void)data;
   return (uint8_t)address;
}

static bool other_poke(void *data, uint16_t address, uint8_t value)
{
   (void)data;
   (void)address;
   (void)value;
   return true;
}

static int config(void *data, enum cartridge_config which)
{
   (void)data;
   return which == CARTRIDGE_START_BANK ? -1 : 0;
}

static bool hotspots_locked(void *data)
{
   (void)data;
   return false;
}

/* As the CPU does it */
static uint8_t cpu_read(uint16_t address)
{
   const system_page_access_t *page = system_get_page_access(&sys, address);

   if (page->direct_peek_base)
      return page->direct_peek_base[address & SYSTEM_PAGE_MASK];
   return page->device->peek(page->device->data, address);
}

static void cpu_write(uint16_t address, uint8_t value)
{
   const system_page_access_t *page = system_get_page_access(&sys, address);

   page->device->poke(page->device->data, address, value);
}

void system_poke(system_t *system, uint16_t address, uint8_t value,
                 system_access_flags_t flags)
{
   (void)system;
   (void)flags;
   cpu_write(address, value);
}

static void insert(cart_enhanced_t *cart, enum bankswitch_type type, size_t size)
{
   int i;
   cartridge_host_t host;
   plus_rom_host_t plus_host;

   memset(&sys, 0, sizeof(sys));
   memset(&host, 0, sizeof(host));
   memset(&plus_host, 0, sizeof(plus_host));
   host.config               = config;
   plus_host.hotspots_locked = hotspots_locked;

   memset(&other, 0, sizeof(other));
   other.peek     = other_peek;
   other.poke     = other_poke;
   sys.tia_device = other;
   sys.rng        = &rng;
   for (i = 0; i < SYSTEM_NUM_PAGES; i++)
      sys.page_access_table[i].device = &other;

   cartridge_init(&cart->base, 1, &device, &host, &plus_host);
   if (!cart_enhanced_init(cart, type, image, size))
      exit(1);
   cart_enhanced_device(cart, &device);
   device.install(device.data, &sys);
   device.reset(device.data);
}

static void eject(cart_enhanced_t *cart)
{
   cart_enhanced_free(cart);
   cartridge_free(&cart->base);
}

/* Every 1K has its number in it */
static uint8_t rom_number(uint16_t address)
{
   return cpu_read(0x1000 | (address & 0x0c00) | 0x0200);
}

static void test_all(void)
{
   static uint8_t state[300000];
   static cart_enhanced_t cart;
   int type;

   for (type = 0; type < BS_NUM_SCHEMES; type++)
   {
      serializer_t s;
      size_t written;
      uint32_t offsets[CART_ENHANCED_MAX_SEGMENTS];
      const cart_enhanced_type_t *info = cart_enhanced_type((enum bankswitch_type)type);
      int i;

      if (!info)
         continue;

      insert(&cart, (enum bankswitch_type)type, info->size > 3 ? info->size : 8192);

      for (i = 0; i < 0x2000; i++)
      {
         const uint16_t address = (uint16_t)((i * 0x4a7) & 0x1fff);

         if (i & 1)
            cpu_write(address, (uint8_t)i);
         else
            cpu_read(address);
         sys.cycles += 4;
      }

      serializer_init_write(&s, state, sizeof(state));
      check(device.save(device.data, &s), info->name, "a state can be saved");
      written = serializer_size(&s);
      memcpy(offsets, cart.segment_offset, sizeof(offsets));

      device.reset(device.data);
      serializer_init_read(&s, state, written);
      check(device.load(device.data, &s), info->name, "and loaded");
      check(!memcmp(offsets, cart.segment_offset, sizeof(offsets)), info->name,
            "with the same banks");

      eject(&cart);
   }
}

static void test_hotspots(void)
{
   static const struct
   {
      enum bankswitch_type type;
      size_t size;
      uint16_t first;
      int count;
   } schemes[] = {
      { BS_F8,   8192,   0x1ff8, 2 },
      { BS_F6SC, 16384,  0x1ff6, 4 },
      { BS_F4,   32768,  0x1ff4, 8 },
      { BS_FA,   12288,  0x1ff8, 3 },
      { BS_EF,   65536,  0x1fe0, 16 },
      { BS_DF,   131072, 0x1fc0, 32 },
      { BS_BF,   262144, 0x1f80, 64 }
   };
   static cart_enhanced_t cart;
   size_t n;
   int i;

   for (n = 0; n < sizeof(schemes) / sizeof(schemes[0]); n++)
   {
      int ok = 1;

      insert(&cart, schemes[n].type, schemes[n].size);
      for (i = 0; i < schemes[n].count; i++)
      {
         cpu_read(schemes[n].first + i);
         ok &= cart_enhanced_get_bank(&cart, 0) == i && rom_number(0x0c00) == (uint8_t)(i * 4 + 3);
      }
      cpu_read(schemes[n].first - 1);
      ok &= cart_enhanced_get_bank(&cart, 0) == schemes[n].count - 1;
      check(ok, cart.type->name, "each hotspot has its bank");
      eject(&cart);
   }
}

static void test_ram(void)
{
   static cart_enhanced_t cart;

   insert(&cart, BS_F8SC, 8192);
   cpu_write(0x1010, 0x5a);
   check(cpu_read(0x1090) == 0x5a, "F8SC", "what goes into the write port comes out of the read port");
   cpu_write(0xf090, 0x11);
   check(cpu_read(0x1090) == 0x5a, "F8SC", "the read port can't be written to");
   cpu_write(0xf210, 0x22);
   cpu_write(0x1810, 0x33);
   check(cpu_read(0x1090) == 0x5a, "F8SC", "a write to the ROM leaves RAM alone");
   check(cart_enhanced_patch(&cart, 0x1090, 0x44) && cpu_read(0x1090) == 0x44, "F8SC",
         "the debugger can change RAM through its read port");
   check(cart_enhanced_patch(&cart, 0x1300, 0x45) && cpu_read(0x1300) == 0x45, "F8SC",
         "and the ROM");
   eject(&cart);

   insert(&cart, BS_3E, 8192);
   cpu_write(0x003e, 0);
   cpu_write(0x1410, 0x5a);
   check(cpu_read(0x1010) == 0x5a, "3E", "a RAM bank keeps what is written");
   cpu_write(0x003e, 1);
   check(cpu_read(0x1010) == 0, "3E", "another one doesn't have it");
   cpu_write(0x003f, 1);
   check(rom_number(0) == 2, "3E", "a ROM bank in its place");
   cpu_write(0xf410, 0x77);
   cpu_write(0xfc10, 0x78);
   check(cart_enhanced_patch(&cart, 0x1310, 0x79) && cpu_read(0x1310) == 0x79, "3E",
         "the debugger can change the ROM");
   check(device.peek(device.data, 0x1610) == cart.image[0x0e10], "3E",
         "the ROM is read, not RAM");
   cpu_write(0x003e, 0);
   check(cpu_read(0x1010) == 0x5a && cart.ram[0x310] == 0, "3E", "none of that went into RAM");
   eject(&cart);
}

int main(void)
{
   size_t i;

   logger_set_parameters(LOGGER_ERROR, false);
   for (i = 0; i < sizeof(image); i++)
      image[i] = (uint8_t)(i >> 10);

   test_all();
   test_hotspots();
   test_ram();

   printf("%d failure(s)\n", failures);
   return failures != 0;
}
