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

static void tia_device_poke(void *data, uint16_t address, uint8_t value)
{
   tia_poke((tia_t*)data, address, value);
}

static uint8_t riot_device_peek(void *data, uint16_t address)
{
   return m6532_peek((m6532_t*)data, address);
}

static void riot_device_poke(void *data, uint16_t address, uint8_t value)
{
   m6532_poke((m6532_t*)data, address, value);
}

void system_init(system_t *system, rng_t *rng, m6502_t *cpu, m6532_t *riot, tia_t *tia,
                 system_device_t *cart, const system_host_t *host)
{
   unsigned page;

   memset(system, 0, sizeof(*system));

   system->rng  = rng;
   system->cpu  = cpu;
   system->riot = riot;
   system->tia  = tia;
   system->cart = cart;
   system->host = *host;

   cpu->system  = system;
   riot->system = system;

   system->null_device.peek = null_peek;

   system->tia_device.data = tia;
   system->tia_device.peek = tia_device_peek;
   system->tia_device.poke = tia_device_poke;

   system->riot_device.data = riot;
   system->riot_device.peek = riot_device_peek;
   system->riot_device.poke = riot_device_poke;

   /* Nothing is on the bus yet */
   for (page = 0; page < SYSTEM_NUM_PAGES; ++page)
      system->page_access_table[page].device = &system->null_device;
}

void system_install_tia(system_t *system, system_device_t *device)
{
   uint16_t address;
   system_page_access_t access;

   memset(&access, 0, sizeof(access));
   access.device = device;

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

   /* All mirrors of zero page RAM ($80 - $FF), the stack and the I/O
      registers */
   for (address = 0; address < 0x1000; address += SYSTEM_PAGE_SIZE)
      if ((address & 0x0080) == 0x0080)
      {
         /* The RAM needs no device, unless the cartridge wants to know */
         const bool is_ram = device == &system->riot_device && !(address & 0x0200);

         access.direct_peek_base = is_ram ? &system->riot->ram[address & 0x007f] : NULL;
         access.direct_poke_base = access.direct_peek_base;
         system_set_page_access(system, address, &access);
      }
}

void system_initialize(system_t *system)
{
   /* Install all devices */
   system_install_riot(system, &system->riot_device);
   system_install_tia(system, &system->tia_device);

   if (system->cart->install)
      system->cart->install(system->cart->data, system);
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
}

void system_console_changed(system_t *system, enum console_timing timing)
{
   system->timing = timing;
   if (system->cart->console_changed)
      system->cart->console_changed(system->cart->data, timing);
}

uint8_t system_peek(system_t *system, uint16_t address)
{
   const system_page_access_t *access = system_get_page_access(system, address);
   /* See if this page uses direct accessing or not */
   const uint8_t result = access->direct_peek_base
      ? access->direct_peek_base[address & SYSTEM_PAGE_MASK]
      : access->device->peek(access->device->data, address);

   system->data_bus_state = result;

   return result;
}

void system_poke(system_t *system, uint16_t address, uint8_t value)
{
   const system_page_access_t *access = system_get_page_access(system, address);

   /* See if this page uses direct accessing or not */
   if (access->direct_poke_base)
      access->direct_poke_base[address & SYSTEM_PAGE_MASK] = value;
   else if (access->device->poke)
      access->device->poke(access->device->data, address, value);

   system->data_bus_state = value;
}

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
