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

#include "bankswitch.h"
#include "plus_rom.h"
#include "serializer.h"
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
   CARTRIDGE_DPC_PITCH,
   CARTRIDGE_FAST_SC_BIOS,
   CARTRIDGE_DEV_SETTINGS,     /* whether those of the ARM count */
   CARTRIDGE_ARM_TRAP_FATAL,
   CARTRIDGE_ARM_CYCLE_FACTOR, /* in millionths */
   CARTRIDGE_ARM_INC_CYCLES,
   CARTRIDGE_ARM_CHIP,         /* enum thumb_chip */
   CARTRIDGE_ARM_MAM_MODE      /* enum thumb_mam */
};

typedef struct cartridge_host
{
   void *data;
   int (*config)(void *data, enum cartridge_config which);
} cartridge_host_t;

/* More reads than one instruction can make */
#define CARTRIDGE_MAX_RAM_READS 8

struct cartridge;

/* For those that show several banks at a time, or some of RAM */
typedef struct cartridge_segments
{
   uint16_t (*count)(const struct cartridge *cart);
   uint16_t (*bank)(const struct cartridge *cart, uint16_t segment);
   uint16_t (*ram_bank_count)(const struct cartridge *cart);
   bool (*can_execute)(const struct cartridge *cart, uint16_t pc);
} cartridge_segments_t;

/* A kind of cartridge. What is NULL has nothing to do, but only where that is
   said. 'struct cartridge' is the first member of its own type. */
typedef struct cartridge_ops
{
   const char *name;
   size_t struct_size;

   /* From a zeroed structure whose cartridge is initialised. False if there is
      no memory. The image is copied. */
   bool (*setup)(struct cartridge *cart, const uint8_t *image, size_t size);
   void (*free)(struct cartridge *cart);

   void (*install)(struct cartridge *cart);
   void (*reset)(struct cartridge *cart);
   void (*console_changed)(struct cartridge *cart, unsigned timing);  /* or NULL */
   uint8_t (*peek)(struct cartridge *cart, uint16_t address);
   bool (*poke)(struct cartridge *cart, uint16_t address, uint8_t value);
   bool (*save)(const struct cartridge *cart, serializer_t *out);
   bool (*load)(struct cartridge *cart, serializer_t *in);

   uint16_t (*bank_count)(const struct cartridge *cart);
   bool (*bank)(struct cartridge *cart, uint16_t bank, uint16_t segment);
   uint16_t (*get_bank)(const struct cartridge *cart, uint16_t address);
   bool (*patch)(struct cartridge *cart, uint16_t address, uint8_t value);
   const uint8_t *(*image)(const struct cartridge *cart, size_t *size);
   /* RAM that a high score can be kept in, or NULL */
   const uint8_t *(*ram)(const struct cartridge *cart, size_t *size);

   /* Where the flags of an address are, or NULL if the pages say it all */
   system_access_flags_t *(*access_flags)(struct cartridge *cart, uint16_t address);

   /* What a frame that is undone doesn't take back by itself, or NULL */
   void (*save_carried)(const struct cartridge *cart, serializer_t *out);
   void (*load_carried)(struct cartridge *cart, serializer_t *in);

   /* What the name of a file kept for it starts with, or NULL */
   void (*set_nvram_file)(struct cartridge *cart, const char *path);

   const cartridge_segments_t *segments;   /* or NULL */
   /* Has the system call something quicker than the operations, or NULL */
   void (*device)(struct cartridge *cart, system_device_t *device);
} cartridge_ops_t;

typedef struct cartridge
{
   const cartridge_ops_t *ops;
   const char *name;          /* that of 'ops', or of its version of it */
   system_t *system;
   system_device_t *device;   /* what the pages of the cartridge point to */

   /* One flag and two counters, of reads and of writes, for each ROM byte */
   system_access_flags_t *rom_access_base;
   system_access_counter_t *rom_access_counter;

   cartridge_host_t host;
   plus_rom_t plus_rom;

   uint32_t access_size;
   enum bankswitch_type scheme;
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

/* The kind for a bankswitch scheme, or NULL if it isn't one of these */
const cartridge_ops_t *cartridge_ops_for(enum bankswitch_type type);
/* A zeroed structure for it, to be given to cartridge_init, or NULL also if
   there is no memory */
cartridge_t *cartridge_new(enum bankswitch_type type);
/* Takes it back, with all it has */
void cartridge_delete(cartridge_t *cart);
/* Fills in what the system calls */
void cartridge_device(cartridge_t *cart, system_device_t *device);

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

/* A page that asks the cartridge for everything */
void cartridge_page_init(const cartridge_t *cart, system_page_access_t *page, uint8_t type);
/* Its accesses are recorded from 'offset' of the ROM on */
#define cartridge_page_records(cart, page, offset) \
   ((page)->rom_access_base  = (cart)->rom_access_base + (offset), \
    (page)->rom_peek_counter = (cart)->rom_access_counter + (offset), \
    (page)->rom_poke_counter = (page)->rom_peek_counter + (cart)->access_size)
/* Accesses from 'first' up to 'end' come to the cartridge */
void cartridge_claim_pages(cartridge_t *cart, unsigned first, unsigned end, uint8_t type);

/* The CPU clock of NTSC, PAL and SECAM */
extern const double cartridge_clock_rates[3];

/* A message for the player */
#define cartridge_message(cart, text) \
   ((cart)->plus_rom.host_interface.message((cart)->plus_rom.host_interface.data, text))

#define cartridge_config_bool(cart, which) \
   ((cart)->host.config((cart)->host.data, which) != 0)

RETRO_END_DECLS

#endif
