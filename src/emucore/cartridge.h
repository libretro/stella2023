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
#include "settings.h"
#include "system.h"

/*
  What every cartridge has, whatever its bankswitching: the write port reads of
  its RAM, its startup bank, and the PlusROM it may be.
*/

RETRO_BEGIN_DECLS

/* Everything reads and writes in a 4K window */
#define CARTRIDGE_ADDRESS_MASK 0x1fff
#define CARTRIDGE_ROM_OFFSET   0x1000
#define CARTRIDGE_ROM_MASK     0x0fff

#define CARTRIDGE_NVRAM_SIZE 256

struct cartridge;

/* A kind of cartridge. What is NULL has nothing to do, but only where that is
   said. 'struct cartridge' is the first member of its own type. */
typedef struct cartridge_ops
{
   const char *name;
   size_t struct_size;

   /* From a zeroed structure whose cartridge is initialised. False if there is
      no memory. The image is copied, but that of a MovieCart has to stay. */
   bool (*setup)(struct cartridge *cart, const uint8_t *image, size_t size);
   void (*free)(struct cartridge *cart);                      /* may be NULL */

   void (*install)(struct cartridge *cart);
   void (*reset)(struct cartridge *cart);
   void (*console_changed)(struct cartridge *cart, unsigned timing);  /* or NULL */
   uint8_t (*peek)(struct cartridge *cart, uint16_t address);
   void (*poke)(struct cartridge *cart, uint16_t address, uint8_t value);
   bool (*save)(const struct cartridge *cart, serializer_t *out);
   bool (*load)(struct cartridge *cart, serializer_t *in);

   uint16_t (*bank_count)(const struct cartridge *cart);
   bool (*bank)(struct cartridge *cart, uint16_t bank, uint16_t segment);
   uint16_t (*get_bank)(const struct cartridge *cart, uint16_t address);
   bool (*patch)(struct cartridge *cart, uint16_t address, uint8_t value);
   const uint8_t *(*image)(const struct cartridge *cart, size_t *size);

   /* What a frame that is undone doesn't take back by itself, or NULL */
   void (*save_carried)(const struct cartridge *cart, serializer_t *out);
   void (*load_carried)(struct cartridge *cart, serializer_t *in);

   /* Lends it CARTRIDGE_NVRAM_SIZE bytes for the memory that it keeps without power,
      which start as zeros. False if it has none. Or NULL */
   bool (*lend_nvram)(struct cartridge *cart, uint8_t *data);

   /* Has the system call something quicker than the operations, or NULL */
   void (*device)(struct cartridge *cart);

   /* The RAM that a program has besides that of the console. No bytes if there is
      none. Or NULL */
   uint8_t *(*ram)(struct cartridge *cart, size_t *size);
} cartridge_ops_t;

/* Where cartridges are, one after the other, if the RAM of the same one has to stay
   in its place. Starts as zeros. */
typedef struct cartridge_memory
{
   void *cart;
   uint8_t *ram;
   size_t cart_size;
   size_t ram_size;
} cartridge_memory_t;

typedef struct cartridge
{
   const cartridge_ops_t *ops;
   const char *name;          /* that of 'ops', or of its version of it */
   cartridge_memory_t *memory;   /* or NULL */
   system_t *system;
   system_device_t device;    /* what the system and the pages of it call */

   const settings_t *settings;
   plus_rom_t plus_rom;

   enum bankswitch_type scheme;
   enum bankswitch_type image_type;   /* of the whole file, if that has several games */
   uint16_t start_bank;
   uint16_t segment_size;     /* what a bank shows, of the window of 4K */
   int wanted_bank;           /* to start with, by its ROM properties, or -1 */

   /* What a read from the write port of RAM gets */
   uint8_t write_port_values[256];

   char game[8];              /* which of them it is, for behind a name */
   char about[64];

   bool hotspots_locked;      /* a cheat looks around: nothing may change */
   bool random_hotspots;
} cartridge_t;

/* 'message' gets what is to be shown to the player, along with 'data'. */
void cartridge_init(cartridge_t *cart, uint32_t seed, const settings_t *settings,
                    void (*message)(void *data, const char *text), void *data);

/* The kind for a bankswitch scheme, or NULL if it isn't one of these */
const cartridge_ops_t *cartridge_ops_for(enum bankswitch_type type);
/* A zeroed structure for it, to be given to cartridge_init, or NULL also if
   there is no memory */
cartridge_t *cartridge_new(enum bankswitch_type type);
/* The same in 'memory', which has to be there for as long and is freed on its own */
cartridge_t *cartridge_new_in(cartridge_memory_t *memory, enum bankswitch_type type);
void cartridge_memory_free(cartridge_memory_t *memory);
/* For RAM that isn't in the structure: zeros, or NULL */
uint8_t *cartridge_new_ram(cartridge_t *cart, size_t size);
void cartridge_delete_ram(cartridge_t *cart, uint8_t *ram);
/* Takes it back, with all it has */
void cartridge_delete(cartridge_t *cart);

/* A read from the write port, which writes what it gets to 'dest'. */
uint8_t cartridge_peek_ram(cartridge_t *cart, uint8_t *dest, uint16_t address);

/* Fills RAM with 'value', or with random bytes if that is configured */
void cartridge_initialize_ram(cartridge_t *cart, uint8_t *ram, size_t size, uint8_t value);

/* To be called from a reset. Chooses the bank from the properties, by chance if
   'may_be_random' and configured, or takes the default. */
uint16_t cartridge_initialize_start_bank(cartridge_t *cart, uint16_t default_bank,
                                         uint16_t bank_count, bool may_be_random);

/* A page that asks the cartridge for everything */
void cartridge_page_init(cartridge_t *cart, system_page_access_t *page);
/* Accesses from 'first' up to 'end' come to the cartridge */
void cartridge_claim_pages(cartridge_t *cart, unsigned first, unsigned end);

/* The CPU clock of NTSC, PAL and SECAM */
extern const double cartridge_clock_rates[3];

/* A message for the player */
#define cartridge_message(cart, text) \
   ((cart)->plus_rom.message((cart)->plus_rom.message_data, text))

RETRO_END_DECLS

#endif
