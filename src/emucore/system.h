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
#ifndef SYSTEM_H
#define SYSTEM_H

#include <stddef.h>
#include <stdint.h>

#include <boolean.h>
#include <retro_common_api.h>

#include "rng.h"
#include "serializer.h"
#include "settings.h"

RETRO_BEGIN_DECLS

/**
  The 2600 as its CPU sees it: 13 address lines, cut into pages of 64 bytes
  that each belong to one device (TIA, RIOT or the cartridge), the data bus
  and the count of CPU cycles since reset.
*/

struct m6502;
struct m6532;
struct tia;
struct controller;
struct switches;
struct system;

enum console_timing
{
   CONSOLE_NTSC,
   CONSOLE_PAL,
   CONSOLE_SECAM,
   CONSOLE_NUM_TIMINGS
};

/**
  What the machine needs from outside.
*/
typedef struct system_host
{
   /* Read whenever a chip is reset, and by the TIA also when a state is
      loaded. */
   const settings_t *settings;

   /* The picture started or stopped to flicker. May be NULL. */
   void (*phosphor)(void *data, bool enable);
   void *phosphor_data;
} system_host_t;

#define SYSTEM_ADDRESS_MASK ((1 << 13) - 1)
#define SYSTEM_PAGE_SHIFT   6
#define SYSTEM_PAGE_SIZE    (1 << SYSTEM_PAGE_SHIFT)
#define SYSTEM_PAGE_MASK    (SYSTEM_PAGE_SIZE - 1)
#define SYSTEM_NUM_PAGES    (1 << (13 - SYSTEM_PAGE_SHIFT))

/**
  Something on the bus. peek is all a device has to have; the rest may be
  NULL.
*/
typedef struct system_device
{
   void *data;

   uint8_t (*peek)(void *data, uint16_t address);
   void (*poke)(void *data, uint16_t address, uint8_t value);

   void (*install)(void *data, struct system *system);
   void (*reset)(void *data);
   /* enum console_timing */
   void (*console_changed)(void *data, unsigned timing);
   bool (*save)(void *data, serializer_t *out);
   bool (*load)(void *data, serializer_t *in);
} system_device_t;

/* How the 64 bytes of a page are reached. */
typedef struct system_page_access
{
   /* Memory to read from and write to without asking the device, or NULL. */
   uint8_t *direct_peek_base;
   uint8_t *direct_poke_base;

   system_device_t *device;
} system_page_access_t;

typedef struct system
{
   uint64_t cycles;

   rng_t *rng;
   struct m6502 *cpu;
   struct m6532 *riot;
   struct tia *tia;
   system_device_t *cart;

   /* What is plugged in, and the switches of the console. */
   struct controller *left;
   struct controller *right;
   struct switches *switches;

   system_host_t host;

   system_device_t tia_device;
   system_device_t riot_device;
   system_device_t null_device;

   system_page_access_t page_access_table[SYSTEM_NUM_PAGES];

   enum console_timing timing;

   /* The last value on the data bus; what undriven bits read as. */
   uint8_t data_bus_state;
   /* Being run only to find out what kind of program this is. */
   bool autodetect;
} system_t;

void system_init(system_t *system, rng_t *rng, struct m6502 *cpu, struct m6532 *riot,
                 struct tia *tia, system_device_t *cart, const system_host_t *host);

/* Put the devices on the bus. */
void system_initialize(system_t *system);

void system_reset(system_t *system, bool autodetect);

void system_console_changed(system_t *system, enum console_timing timing);

/* Put the TIA or the RIOT at their addresses, with 'device' answering. */
void system_install_tia(system_t *system, system_device_t *device);
void system_install_riot(system_t *system, system_device_t *device);

uint8_t system_peek(system_t *system, uint16_t address);
void system_poke(system_t *system, uint16_t address, uint8_t value);

#define system_page_of(address) (((address) & SYSTEM_ADDRESS_MASK) >> SYSTEM_PAGE_SHIFT)

#define system_set_page_access(system, address, access) \
   ((void)((system)->page_access_table[system_page_of(address)] = *(access)))
#define system_get_page_access(system, address) \
   (&(system)->page_access_table[system_page_of(address)])

bool system_save(system_t *system, serializer_t *out);
bool system_load(system_t *system, serializer_t *in);

RETRO_END_DECLS

#endif /* SYSTEM_H */
