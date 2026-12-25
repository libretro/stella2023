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

#ifndef CARTRIDGE_H
#define CARTRIDGE_H

#include <stddef.h>
#include <stdint.h>

#include <boolean.h>
#include <retro_common_api.h>

#include "plus_rom.h"
#include "system.h"

/*
  What every cartridge has, whatever its bankswitching: the access records of
  its ROM, the write port reads of its RAM, its startup bank, and the PlusROM
  it may be.
*/

RETRO_BEGIN_DECLS

/* Everything reads and writes in a 4K window */
#define CARTRIDGE_ADDRESS_MASK 0x1fff
#define CARTRIDGE_ROM_OFFSET   0x1000
#define CARTRIDGE_ROM_MASK     0x0fff

enum cartridge_config
{
   CARTRIDGE_RANDOM_RAM = 0,
   CARTRIDGE_RANDOM_BANK,
   CARTRIDGE_START_BANK,     /* of the ROM properties, negative if they have none */
   CARTRIDGE_DPC_PITCH
};

typedef struct cartridge_host
{
   void *data;
   int (*config)(void *data, enum cartridge_config which);
} cartridge_host_t;

/* More reads than one instruction can make */
#define CARTRIDGE_MAX_RAM_READS 8

typedef struct cartridge
{
   system_t *system;
   system_device_t *device;   /* what the pages of the cartridge point to */

   /* One flag and two counters, of reads and of writes, for each ROM byte */
   system_access_flags_t *rom_access_base;
   system_access_counter_t *rom_access_counter;

   cartridge_host_t host;
   plus_rom_t plus_rom;

   uint32_t access_size;
   uint16_t start_bank;

   /* Of the current instruction, 0 for none */
   uint16_t ram_write_access;
   uint16_t ram_reads[CARTRIDGE_MAX_RAM_READS];
   uint8_t ram_read_count;

   /* What a read from the write port of RAM gets */
   uint8_t write_port_values[256];

   bool bank_changed;
   bool hotspots_locked;
   bool random_hotspots;
} cartridge_t;

void cartridge_init(cartridge_t *cart, uint32_t seed, system_device_t *device,
                    const cartridge_host_t *host, const plus_rom_host_t *plus_host);
void cartridge_free(cartridge_t *cart);

/* False if there is no memory for them */
bool cartridge_create_access_arrays(cartridge_t *cart, size_t size);

/* A read from the write port, which writes what it gets to 'dest'. */
uint8_t cartridge_peek_ram(cartridge_t *cart, uint8_t *dest, uint16_t address);
/* A write to the write port. */
void cartridge_poke_ram(cartridge_t *cart, uint8_t *dest, uint16_t address, uint8_t value);

/* Fills RAM with 'value', or with random bytes if that is configured */
void cartridge_initialize_ram(cartridge_t *cart, uint8_t *ram, size_t size, uint8_t value);

/* To be called from a reset. Chooses the bank from the properties, by chance if
   'may_be_random' and configured, or takes the default. */
uint16_t cartridge_initialize_start_bank(cartridge_t *cart, uint16_t default_bank,
                                         uint16_t bank_count, bool may_be_random);

#define cartridge_config_bool(cart, which) \
   ((cart)->host.config((cart)->host.data, which) != 0)

RETRO_END_DECLS

#endif
