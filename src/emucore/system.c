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
#include <string.h>

#include "system.h"
#include "m6502.h"
#include "m6532.h"
#include "tia.h"

static uint8_t null_peek(void *data, uint16_t address)
{
   (void)data;
   (void)address;
   return 0;
}

static uint8_t tia_device_peek(void *data, uint16_t address)
{
   return tia_peek((tia_t*)data, address);
}

static bool tia_device_poke(void *data, uint16_t address, uint8_t value)
{
   tia_poke((tia_t*)data, address, value);
   return true;
}

static uint8_t riot_device_peek(void *data, uint16_t address)
{
   return m6532_peek((m6532_t*)data, address);
}

static bool riot_device_poke(void *data, uint16_t address, uint8_t value)
{
   return m6532_poke((m6532_t*)data, address, value);
}

#ifdef DEBUGGER_SUPPORT
static system_access_flags_t tia_device_get_access_flags(void *data, uint16_t address)
{
   return tia_get_access_flags((tia_t*)data, address);
}

static void tia_device_set_access_flags(void *data, uint16_t address,
                                        system_access_flags_t flags)
{
   tia_set_access_flags((tia_t*)data, address, flags);
}

static void tia_device_increase_access_counter(void *data, uint16_t address, bool is_write)
{
   tia_increase_access_counter((tia_t*)data, address, is_write);
}

static system_access_flags_t riot_device_get_access_flags(void *data, uint16_t address)
{
   return m6532_get_access_flags((m6532_t*)data, address);
}

static void riot_device_set_access_flags(void *data, uint16_t address,
                                         system_access_flags_t flags)
{
   m6532_set_access_flags((m6532_t*)data, address, flags);
}

static void riot_device_increase_access_counter(void *data, uint16_t address, bool is_write)
{
   m6532_increase_access_counter((m6532_t*)data, address, is_write);
}
#endif

void system_init(system_t *system, rng_t *rng, m6502_t *cpu, m6532_t *riot, tia_t *tia,
                 system_device_t *cart)
{
   unsigned page;

   memset(system, 0, sizeof(*system));

   system->rng  = rng;
   system->cpu  = cpu;
   system->riot = riot;
   system->tia  = tia;
   system->cart = cart;

   system->null_device.peek = null_peek;

   system->tia_device.data = tia;
   system->tia_device.peek = tia_device_peek;
   system->tia_device.poke = tia_device_poke;

   system->riot_device.data = riot;
   system->riot_device.peek = riot_device_peek;
   system->riot_device.poke = riot_device_poke;

#ifdef DEBUGGER_SUPPORT
   system->tia_device.get_access_flags        = tia_device_get_access_flags;
   system->tia_device.set_access_flags        = tia_device_set_access_flags;
   system->tia_device.increase_access_counter = tia_device_increase_access_counter;

   system->riot_device.get_access_flags        = riot_device_get_access_flags;
   system->riot_device.set_access_flags        = riot_device_set_access_flags;
   system->riot_device.increase_access_counter = riot_device_increase_access_counter;
#endif

   /* Nothing is on the bus yet */
   for (page = 0; page < SYSTEM_NUM_PAGES; ++page)
   {
      system->page_access_table[page].device = &system->null_device;
      system->page_access_table[page].type   = SYSTEM_PAGE_READ;
   }
}

void system_install_tia(system_t *system, system_device_t *device)
{
   uint16_t address;
   system_page_access_t access;

   memset(&access, 0, sizeof(access));
   access.device = device;
   access.type   = SYSTEM_PAGE_READWRITE;

   /* All mirrors of ($00 - $3F) in the lower 4K of the address space */
   for (address = 0; address < 0x1000; address += SYSTEM_PAGE_SIZE)
      if ((address & 0x0080) == 0x0000)
         system_set_page_access(system, address, &access);
}

void system_install_riot(system_t *system, system_device_t *device)
{
   uint16_t address;
   system_page_access_t access;

   memset(&access, 0, sizeof(access));
   access.device = device;
   access.type   = SYSTEM_PAGE_READWRITE;

   /* All mirrors of zero page RAM ($80 - $FF), the stack and the I/O
      registers */
   for (address = 0; address < 0x1000; address += SYSTEM_PAGE_SIZE)
      if ((address & 0x0080) == 0x0080)
         system_set_page_access(system, address, &access);
}

void system_initialize(system_t *system)
{
   /* Install all devices */
   m6532_install(system->riot, system);
   system_install_riot(system, &system->riot_device);

   tia_install(system->tia, system);
   system_install_tia(system, &system->tia_device);

   if (system->cart->install)
      system->cart->install(system->cart->data, system);

   m6502_install(system->cpu, system);  /* Must always be installed last */
}

void system_reset(system_t *system, bool autodetect)
{
   /* Provide hint to devices that autodetection is active (or not) */
   system->autodetect = autodetect;

   /* Reset all devices */
   system->cycles = 0;     /* Must be done first (the resets may use its value) */
   m6532_reset(system->riot);
   tia_reset(system->tia, !autodetect);
   if (system->cart->reset)
      system->cart->reset(system->cart->data);
   m6502_reset(system->cpu);  /* Must always be reset last */

   /* There are no dirty pages upon startup */
   system_clear_dirty_pages(system);
}

void system_console_changed(system_t *system, unsigned timing)
{
   if (system->cart->console_changed)
      system->cart->console_changed(system->cart->data, timing);
}

bool system_is_page_dirty(const system_t *system, uint16_t start_address,
                          uint16_t end_address)
{
   const uint16_t start_page = system_page_of(start_address);
   const uint16_t end_page   = system_page_of(end_address);
   uint16_t page;

   for (page = start_page; page <= end_page; ++page)
      if (system->page_is_dirty_table[page])
         return true;

   return false;
}

void system_clear_dirty_pages(system_t *system)
{
   memset(system->page_is_dirty_table, 0, sizeof(system->page_is_dirty_table));
}

#ifdef DEBUGGER_SUPPORT
/* Keep track of what the address is used for and how often. */
#define track_access(access, address, flags, counter, is_write) \
   do { \
      if ((access)->rom_access_base) \
         *((access)->rom_access_base + ((address) & SYSTEM_PAGE_MASK)) \
            |= ((flags) | ((address) & SYSTEM_ACCESS_HADDR)); \
      else if ((access)->device->set_access_flags) \
         (access)->device->set_access_flags((access)->device->data, address, flags); \
      if ((flags) != SYSTEM_ACCESS_NONE) \
      { \
         if ((access)->counter) \
            *((access)->counter + ((address) & SYSTEM_PAGE_MASK)) += 1; \
         else if ((access)->device->increase_access_counter) \
            (access)->device->increase_access_counter((access)->device->data, address, \
                                                      is_write); \
      } \
   } while (0)
#else
#define track_access(access, address, flags, counter, is_write) ((void)(flags))
#endif

uint8_t system_peek(system_t *system, uint16_t address, system_access_flags_t flags)
{
   const system_page_access_t *access = system_get_page_access(system, address);
   uint8_t result;

   track_access(access, address, flags, rom_peek_counter, false);

   /* See if this page uses direct accessing or not */
   result = access->direct_peek_base
      ? *(access->direct_peek_base + (address & SYSTEM_PAGE_MASK))
      : access->device->peek(access->device->data, address);

#ifdef DEBUGGER_SUPPORT
   if (!system->data_bus_locked)
#endif
      system->data_bus_state = result;

   return result;
}

void system_poke(system_t *system, uint16_t address, uint8_t value,
                 system_access_flags_t flags)
{
   const uint16_t page                = system_page_of(address);
   const system_page_access_t *access = &system->page_access_table[page];

   track_access(access, address, flags, rom_poke_counter, true);

   /* See if this page uses direct accessing or not */
   if (access->direct_poke_base)
   {
      /* Since we have direct access to this poke, we can dirty its page */
      *(access->direct_poke_base + (address & SYSTEM_PAGE_MASK)) = value;
      system->page_is_dirty_table[page] = true;
   }
   else
      /* The specific device informs us if the poke succeeded */
      system->page_is_dirty_table[page] = access->device->poke
         ? access->device->poke(access->device->data, address, value) : false;

#ifdef DEBUGGER_SUPPORT
   if (!system->data_bus_locked)
#endif
      system->data_bus_state = value;
}

#ifdef DEBUGGER_SUPPORT
system_access_flags_t system_get_access_flags(const system_t *system, uint16_t address)
{
   const system_page_access_t *access = system_get_page_access(system, address);

   if (access->rom_access_base)
      return *(access->rom_access_base + (address & SYSTEM_PAGE_MASK));
   if (access->device->get_access_flags)
      return access->device->get_access_flags(access->device->data, address);
   return SYSTEM_ACCESS_NONE;
}

void system_set_access_flags(const system_t *system, uint16_t address,
                             system_access_flags_t flags)
{
   const system_page_access_t *access = system_get_page_access(system, address);

   if (access->rom_access_base)
      *(access->rom_access_base + (address & SYSTEM_PAGE_MASK))
         |= (flags | (address & SYSTEM_ACCESS_HADDR));
   else if (access->device->set_access_flags)
      access->device->set_access_flags(access->device->data, address, flags);
}

void system_increase_access_counter(const system_t *system, uint16_t address,
                                    bool is_write)
{
   const system_page_access_t *access   = system_get_page_access(system, address);
   system_access_counter_t *rom_counter =
      is_write ? access->rom_poke_counter : access->rom_peek_counter;

   if (rom_counter)
      *(rom_counter + (address & SYSTEM_PAGE_MASK)) += 1;
   else if (access->device->increase_access_counter)
      access->device->increase_access_counter(access->device->data, address, is_write);
}
#endif

bool system_save(system_t *system, serializer_t *out)
{
   serializer_put_long(out, system->cycles);
   serializer_put_byte(out, system->data_bus_state);

   /* Save the state of each device */
   if (!m6502_save(system->cpu, out))
      return false;
   if (!m6532_save(system->riot, out))
      return false;
   if (!tia_save(system->tia, out))
      return false;
   if (!system->cart->save(system->cart->data, out))
      return false;
   serializer_put_int(out, system->rng->value);

   return serializer_ok(out);
}

bool system_load(system_t *system, serializer_t *in)
{
   system->cycles         = serializer_get_long(in);
   system->data_bus_state = serializer_get_byte(in);

   /* Load the state of each device */
   if (!m6502_load(system->cpu, in))
      return false;
   if (!m6532_load(system->riot, in))
      return false;
   if (!tia_load(system->tia, in))
      return false;
   if (!system->cart->load(system->cart->data, in))
      return false;
   system->rng->value = serializer_get_int(in);

   return serializer_ok(in);
}
