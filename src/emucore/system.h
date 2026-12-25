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

RETRO_BEGIN_DECLS

/**
  The 2600 as its CPU sees it: 13 address lines, cut into pages of 64 bytes
  that each belong to one device (TIA, RIOT or the cartridge), the data bus
  and the count of CPU cycles since reset.
*/

struct m6502;
struct m6502_config;
struct m6532;
struct tia;
struct tia_config;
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
  The settings that the chips ask for, all but the first when they are reset,
  and the TIA also when a state is loaded.
*/
typedef struct system_host
{
   void *data;
   void *phosphor_data;

   /* The picture started or stopped to flicker. May be NULL, and gets
      'phosphor_data'. */
   void (*phosphor)(void *data, bool enable);
   void (*cpu_config)(void *data, struct m6502_config *config);
   void (*tia_config)(void *data, struct tia_config *config);
   /* Whether the RAM starts as a 7800 leaves it, or else with random
      contents. */
   void (*ram_config)(void *data, bool *console_7800, bool *ram_random);
} system_host_t;

#define SYSTEM_ADDRESS_MASK ((1 << 13) - 1)
#define SYSTEM_PAGE_SHIFT   6
#define SYSTEM_PAGE_SIZE    (1 << SYSTEM_PAGE_SHIFT)
#define SYSTEM_PAGE_MASK    (SYSTEM_PAGE_SIZE - 1)
#define SYSTEM_NUM_PAGES    (1 << (13 - SYSTEM_PAGE_SHIFT))

/* What an address has been used for; kept for the disassembler. */
enum system_access_type
{
   SYSTEM_ACCESS_NONE        = 0,
   /* code somewhere in the program references it, i.e. LDA $F372
      referenced $F372 */
   SYSTEM_ACCESS_REFERENCED  = 1 << 0,
   /* addresses that can have a label placed in front of it. A good
      counterexample would be "FF00: LDA $FE00"; $FF01 would be in the middle
      of a multi-byte instruction, and therefore cannot be labelled. */
   SYSTEM_ACCESS_VALID_ENTRY = 1 << 1,
   SYSTEM_ACCESS_ROW   = 1 << 2,  /* all other addresses */
   SYSTEM_ACCESS_DATA  = 1 << 3,  /* loaded into registers other than the ones below */
   SYSTEM_ACCESS_AUD   = 1 << 4,  /* loaded into audio registers */
   SYSTEM_ACCESS_BCOL  = 1 << 5,  /* loaded into COLUBK */
   SYSTEM_ACCESS_PCOL  = 1 << 6,  /* loaded into COLUPF */
   SYSTEM_ACCESS_COL   = 1 << 7,  /* loaded into COLUPx */
   SYSTEM_ACCESS_PGFX  = 1 << 8,  /* loaded into PFx */
   SYSTEM_ACCESS_GFX   = 1 << 9,  /* loaded into GRPx */
   SYSTEM_ACCESS_TCODE = 1 << 10, /* (tentative) disassemble-able code segments */
   SYSTEM_ACCESS_CODE  = 1 << 11, /* disassemble-able code segments */
   SYSTEM_ACCESS_HADDR = 1 << 13 | 1 << 14 | 1 << 15, /* highest 3 address bits */
   SYSTEM_ACCESS_WRITE = 1 << 10  /* address written to */
};

typedef uint16_t system_access_flags_t;
typedef uint32_t system_access_counter_t;

/**
  Something on the bus. peek is all a device has to have; the rest may be
  NULL.
*/
typedef struct system_device
{
   void *data;

   uint8_t (*peek)(void *data, uint16_t address);
   /* Returns whether the write changed what peek sees. */
   bool (*poke)(void *data, uint16_t address, uint8_t value);

   void (*install)(void *data, struct system *system);
   void (*reset)(void *data);
   /* enum console_timing */
   void (*console_changed)(void *data, unsigned timing);
   bool (*save)(void *data, serializer_t *out);
   bool (*load)(void *data, serializer_t *in);

   /* For the debugger. */
   system_access_flags_t (*get_access_flags)(void *data, uint16_t address);
   void (*set_access_flags)(void *data, uint16_t address, system_access_flags_t flags);
   void (*increase_access_counter)(void *data, uint16_t address, bool is_write);
} system_device_t;

#define SYSTEM_PAGE_READ      (1 << 0)
#define SYSTEM_PAGE_WRITE     (1 << 1)
#define SYSTEM_PAGE_READWRITE (SYSTEM_PAGE_READ | SYSTEM_PAGE_WRITE)

/* How the 64 bytes of a page are reached. */
typedef struct system_page_access
{
   /* Memory to read from and write to without asking the device, or NULL. */
   uint8_t *direct_peek_base;
   uint8_t *direct_poke_base;

   /* Where the access flags and counters of the page are kept, or NULL if
      the device keeps them. */
   system_access_flags_t *rom_access_base;
   system_access_counter_t *rom_peek_counter;
   system_access_counter_t *rom_poke_counter;

   system_device_t *device;

   /* SYSTEM_PAGE_READ and the like; what the cartridge maps there. */
   uint8_t type;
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
   bool page_is_dirty_table[SYSTEM_NUM_PAGES];

   enum console_timing timing;

   /* The last value on the data bus; what undriven bits read as. */
   uint8_t data_bus_state;
   /* The debugger peeks around without disturbing the bus. */
   bool data_bus_locked;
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

uint8_t system_peek(system_t *system, uint16_t address, system_access_flags_t flags);
void system_poke(system_t *system, uint16_t address, uint8_t value,
                 system_access_flags_t flags);

#define system_page_of(address) (((address) & SYSTEM_ADDRESS_MASK) >> SYSTEM_PAGE_SHIFT)

#define system_set_page_access(system, address, access) \
   ((void)((system)->page_access_table[system_page_of(address)] = *(access)))
#define system_get_page_access(system, address) \
   (&(system)->page_access_table[system_page_of(address)])
#define system_set_dirty_page(system, address) \
   ((void)((system)->page_is_dirty_table[system_page_of(address)] = true))
#define system_lock_data_bus(system)   ((void)((system)->data_bus_locked = true))
#define system_unlock_data_bus(system) ((void)((system)->data_bus_locked = false))

bool system_is_page_dirty(const system_t *system, uint16_t start_address,
                          uint16_t end_address);
void system_clear_dirty_pages(system_t *system);

#ifdef DEBUGGER_SUPPORT
system_access_flags_t system_get_access_flags(const system_t *system, uint16_t address);
void system_set_access_flags(const system_t *system, uint16_t address,
                             system_access_flags_t flags);
void system_increase_access_counter(const system_t *system, uint16_t address,
                                    bool is_write);
#endif

bool system_save(system_t *system, serializer_t *out);
bool system_load(system_t *system, serializer_t *in);

RETRO_END_DECLS

#endif /* SYSTEM_H */
