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
  Checks the cartridges by themselves: switching, the two ports of extra RAM,
  patching and states, and the playing of a film.

  Build and run, from the top of the tree:

    cc -std=c89 -D_GNU_SOURCE -Isrc/emucore -Isrc/emucore/tia -Isrc/common \
       -Ilibretro-common/include test/libretro/cart_test.c \
       src/emucore/cart_enhanced.c src/emucore/cartridge.c \
       src/emucore/cart_4a50.c src/emucore/cart_ar.c src/emucore/cart_cm.c \
       src/emucore/cart_cty.c src/emucore/cart_e7.c src/emucore/cart_mvc.c \
       src/emucore/plus_rom.c src/emucore/serializer.c \
       src/emucore/bankswitch.c src/common/logger.c \
       libretro-common/string/stdstring.c libretro-common/compat/compat_strl.c \
       libretro-common/encodings/encoding_utf.c -o cart_test && ./cart_test
*/
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cart_ar.h"
#include "cart_cm.h"
#include "cart_e7.h"
#include "cart_enhanced.h"
#include "cart_mvc.h"
#include "logger.h"
#include "m6502.h"
#include "m6532.h"
#include "tia/tia.h"

#define FILM_NAME "cart_test.mvc"

static int failures;
static system_t sys;
static system_device_t device;
static system_device_t other;
static rng_t rng;
static m6502_t cpu;
static m6532_t riot;
static tia_t tia;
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

uint8_t tia_peek(tia_t *chip, uint16_t address)
{
   (void)chip;
   return (uint8_t)address;
}

void tia_poke(tia_t *chip, uint16_t address, uint8_t value)
{
   (void)chip;
   (void)address;
   (void)value;
}

uint8_t m6532_peek(m6532_t *chip, uint16_t address)
{
   (void)chip;
   return (uint8_t)address;
}

bool m6532_poke(m6532_t *chip, uint16_t address, uint8_t value)
{
   (void)chip;
   (void)address;
   (void)value;
   return true;
}

static void claim(system_t *system, system_device_t *owner, unsigned mask, unsigned value)
{
   unsigned address;

   for (address = 0; address < 0x1000; address += SYSTEM_PAGE_SIZE)
      if ((address & mask) == value)
         system->page_access_table[system_page_of(address)].device = owner;
}

void system_install_tia(system_t *system, system_device_t *owner)
{
   claim(system, owner, 0x1080, 0x0000);
}

void system_install_riot(system_t *system, system_device_t *owner)
{
   claim(system, owner, 0x1080, 0x0080);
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

uint8_t system_peek(system_t *system, uint16_t address, system_access_flags_t flags)
{
   (void)system;
   (void)flags;
   return cpu_read(address);
}

void system_poke(system_t *system, uint16_t address, uint8_t value,
                 system_access_flags_t flags)
{
   (void)system;
   (void)flags;
   cpu_write(address, value);
}

static void message(void *data, const char *text)
{
   (void)data;
   (void)text;
}

/* An empty console, and the cartridge ready to be set up */
static void prepare(cartridge_t *cart)
{
   int i;
   cartridge_host_t host;
   plus_rom_host_t plus_host;

   memset(&sys, 0, sizeof(sys));
   memset(&host, 0, sizeof(host));
   memset(&plus_host, 0, sizeof(plus_host));
   host.config               = config;
   plus_host.hotspots_locked = hotspots_locked;
   plus_host.message         = message;

   memset(&other, 0, sizeof(other));
   other.peek     = other_peek;
   other.poke     = other_poke;
   sys.tia_device = other;
   sys.rng        = &rng;
   sys.cpu        = &cpu;
   sys.riot       = &riot;
   sys.tia        = &tia;
   for (i = 0; i < SYSTEM_NUM_PAGES; i++)
      sys.page_access_table[i].device = &other;

   cartridge_init(cart, 1, &device, &host, &plus_host);
}

static void insert(cart_enhanced_t *cart, enum bankswitch_type type, size_t size)
{
   prepare(&cart->base);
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

static cartridge_t *insert_kind(enum bankswitch_type type, size_t size)
{
   cartridge_t *cart = cartridge_new(cartridge_ops_for(type));

   if (!cart)
      exit(1);
   prepare(cart);
   if (!cart->ops->setup(cart, image, size))
      exit(1);
   cartridge_device(cart, &device);
   device.install(cart, &sys);
   device.reset(cart);
   return cart;
}

static void eject_kind(cartridge_t *cart)
{
   cartridge_free(cart);
   cartridge_delete(cart);
}

/* Accesses all over the place, and a state in the middle */
static void test_kinds(void)
{
   static uint8_t before[100000];
   static uint8_t after[100000];
   static const struct
   {
      enum bankswitch_type type;
      size_t size;
   } kinds[] = {
      { BS_4A50, 1000 }, { BS_4A50, 65536 }, { BS_4A50, 200000 },
      { BS_AR, 6144 }, { BS_AR, 8448 * 3 },
      { BS_CM, 1000 }, { BS_CM, 16384 },
      { BS_CTY, 1000 }, { BS_CTY, 32768 }, { BS_CTY, 100000 },
      { BS_E7, 1000 }, { BS_E7, 8192 }, { BS_E7, 12288 }, { BS_E7, 50000 },
      { BS_MVC, 8192 }
   };
   size_t n;

   for (n = 0; n < sizeof(kinds) / sizeof(kinds[0]); n++)
   {
      serializer_t s;
      size_t size;
      size_t size_after;
      cartridge_t *cart = insert_kind(kinds[n].type, kinds[n].size);
      int i;

      for (i = 0; i < 100000; i++)
      {
         const uint16_t address = (uint16_t)rng_next(&rng) & 0x1fff;

         cpu.number_of_distinct_accesses++;
         sys.cycles += 4;
         if (rng_next(&rng) & 1)
            cpu_write(address, (uint8_t)rng_next(&rng));
         else
            cpu_read(address);
         if (i % 10 == 0)
            cart->ops->patch(cart, address | 0xf000, (uint8_t)i);
      }

      serializer_init_write(&s, before, sizeof(before));
      check(device.save(cart, &s), cart->ops->name, "a state can be saved");
      size = serializer_size(&s);

      device.reset(cart);
      for (i = 0; i < 1000; i++)
         cpu_read((uint16_t)rng_next(&rng) & 0x1fff);
      serializer_init_read(&s, before, size);
      check(device.load(cart, &s), cart->ops->name, "and loaded");
      serializer_init_write(&s, after, sizeof(after));
      device.save(cart, &s);
      size_after = serializer_size(&s);
      check(size == size_after && !memcmp(before, after, size), cart->ops->name,
            "after which it is the same");

      eject_kind(cart);
   }
}

static void test_e7(void)
{
   cartridge_t *cart = insert_kind(BS_E7, 16384);

   cpu_read(0x1fe3);
   check(cpu_read(0x1200) == 3 * 2 && cpu_read(0x1a00) == 7 * 2, "E7", "a bank of ROM");
   cpu_read(0x1fe7);
   cpu_write(0x1010, 0x5a);
   check(cpu_read(0x1410) == 0x5a, "E7", "RAM in its place");
   cpu_read(0x1fe9);
   cpu_write(0x1810, 0x5b);
   cpu_read(0x1fea);
   check(cpu_read(0x1910) == 0, "E7", "the small RAM has banks too");
   cpu_read(0x1fe9);
   check(cpu_read(0x1910) == 0x5b, "E7", "and keeps them");
   check(cart->ops->patch(cart, 0x1910, 0x5c) && cpu_read(0x1910) == 0x5c, "E7",
         "the debugger can change it through its read port");
   eject_kind(cart);
}

static void test_cm(void)
{
   cart_cm_t *cart;
   int i;

   cart = (cart_cm_t*)insert_kind(BS_CM, 16384);
   cpu_write(0x0280, 0x02);
   check(cpu_read(0x1000) == 8 && cpu_read(0x1800) == 0, "CM", "a bank, with RAM above it");
   check(cart->base.ops->patch(&cart->base, 0xf900, 0x5a) && cpu_read(0x1900) == 0x5a, "CM",
         "the debugger can change RAM");
   check(cart->base.ops->patch(&cart->base, 0xf000, 0x5b) && cpu_read(0x1000) == 0x5b, "CM",
         "and the ROM");
   cpu_write(0x0280, 0x12);
   check(cpu_read(0x1800) == 10, "CM", "no RAM");
   cpu_write(0x0280, 0x20);
   for (i = 0; i < 13; i++)
      cpu_write(0x0280, 0x40);
   check(cart->column == 3, "CM", "the keyboard has ten columns");
   eject_kind(&cart->base);
}

/* Two fields that are shown again and again, with 'held' as the state of the
   joystick and the switches */
static void play(cart_mvc_t *cart, unsigned held, int num_fields)
{
   while (num_fields--)
   {
      int i;
      const bool index = cart->buffer_index;

      for (i = 0; (unsigned)i < (~held & 0x1f); i++)
      {
         cpu_read(0x1000);
         cpu_read(0x1400);
      }
      for (i = 0; i < 2000 && cart->buffer_index == index; i++)
         cpu_read(0x1800 | ((i & 1) << 7));
   }
}

static void test_film(void)
{
   int i;
   FILE *film;
   cart_mvc_t *cart;
   cartridge_t *base = insert_kind(BS_MVC, 8192);

   cart = (cart_mvc_t*)base;
   film = fopen(FILM_NAME, "wb");
   if (!film)
      return;
   for (i = 0; i < 8; i++)
   {
      static uint8_t field[CART_MVC_FIELD_SIZE];

      memset(field, i + 1, sizeof(field));
      memcpy(field, "MVC", 4);
      field[4]  = 0x80;
      field[8]  = (uint8_t)i;
      field[9]  = 3;
      field[10] = 37;
      field[11] = 30;
      field[12] = 192;
      fwrite(field, 1, sizeof(field), film);
   }
   fclose(film);

   cart_mvc_set_path(cart, FILM_NAME);
   device.reset(base);
   for (i = 0; i < 1000002; i++)
      cpu_read(0x1880);
   play(cart, 0, 4);
   check(cart->frame_number > 0, "MVC", "the film plays after the title");
   play(cart, 0, 20);
   check(cart->frame_number <= 8, "MVC", "and stops at its end");

   play(cart, 0x10, 40);
   check(cart->volume > 6 && cart->draw_level_bars > 0, "MVC", "right makes it louder");
   play(cart, 0, 400);
   check(cart->draw_level_bars == 0 && !cart->graph_override, "MVC",
         "what is drawn over the picture goes away");
   play(cart, 0x04, 6);
   play(cart, 0, 6);
   check(cart->mode == 1, "MVC", "down goes on to the brightness");

   eject_kind(base);
   remove(FILM_NAME);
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
   test_kinds();
   test_e7();
   test_cm();
   test_film();

   printf("%d failure(s)\n", failures);
   return failures != 0;
}
