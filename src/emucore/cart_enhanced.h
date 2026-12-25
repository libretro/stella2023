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

#ifndef CART_ENHANCED_H
#define CART_ENHANCED_H

#include <stddef.h>
#include <stdint.h>

#include <boolean.h>
#include <retro_common_api.h>

#include "bankswitch.h"
#include "cartridge.h"
#include "serializer.h"
#include "system.h"

/*
  The bankswitching schemes that map whole banks into one or more segments of
  the 4K window, with or without extra RAM. A table describes each one; what a
  table can't say is in functions of the scheme.

  The banks of RAM, if it has any, follow those of the ROM, and are usually
  half the size.
*/

RETRO_BEGIN_DECLS

#define CART_ENHANCED_MAX_SEGMENTS 4

struct cart_enhanced;

/* What can differ from scheme to scheme. NULL is the usual way */
typedef struct cart_enhanced_ops
{
   void (*setup)(struct cart_enhanced *cart, const uint8_t *image, size_t size);
   void (*install)(struct cart_enhanced *cart);
   void (*reset)(struct cart_enhanced *cart);
   /* Whether an access to 'address' switched a bank */
   bool (*check_switch)(struct cart_enhanced *cart, uint16_t address, uint8_t value);
   bool (*bank)(struct cart_enhanced *cart, uint16_t bank, uint16_t segment);
   uint8_t (*peek)(struct cart_enhanced *cart, uint16_t address);
   bool (*poke)(struct cart_enhanced *cart, uint16_t address, uint8_t value);
   void (*save)(const struct cart_enhanced *cart, serializer_t *out);
   void (*load)(struct cart_enhanced *cart, serializer_t *in);
} cart_enhanced_ops_t;

enum cart_enhanced_flags
{
   CART_RAM_WRITE_HIGH   = (1 << 0),  /* the write port is above the read port */
   CART_FIXED_START_BANK = (1 << 1),  /* never a random one */
   CART_RAM_NO_CODE      = (1 << 2),  /* code can't run from RAM */
   CART_SWAPPED_HOTSPOTS = (1 << 3)
};

/* ROM sizes that go by the image */
enum cart_enhanced_size
{
   CART_SIZE_IMAGE = 0,        /* as it is */
   CART_SIZE_POWER_OF_TWO,     /* the next one */
   CART_SIZE_2K_BANKS,         /* whole banks */
   CART_SIZE_1K_BANKS          /* whole banks, at least 4K */
};

typedef struct cart_enhanced_type
{
   const cart_enhanced_ops_t *ops;
   const char *name;
   uint32_t size;          /* of the ROM, or one of the rules below */
   uint32_t ram_size;
   uint16_t hotspot;       /* the first one */
   uint16_t start_bank;    /* the last one if there aren't as many */
   uint8_t hotspot_count;  /* where one access switches to the bank of that number */
   uint8_t bank_shift;     /* a segment has 2 ^ bank_shift bytes */
   uint8_t ram_bank_count; /* 0 for RAM that is always there */
   uint8_t flags;
} cart_enhanced_type_t;

/* The DPC chip of Pitfall II */
typedef struct cart_dpc
{
   double clock_rate;
   double fractional_clocks;
   double pitch;
   uint64_t audio_cycles;
   uint8_t *display_image;
   uint16_t counters[8];
   uint8_t tops[8];
   uint8_t bottoms[8];
   uint8_t flags[8];
   uint8_t random_number;     /* never zero */
   bool music_mode[3];
} cart_dpc_t;

typedef struct cart_enhanced
{
   cartridge_t base;

   const cart_enhanced_type_t *type;
   uint8_t *image;
   uint8_t *ram;
   uint8_t *initial_ram;      /* what RAM starts with, or NULL */
   char *flash_file;          /* FA2 */

   size_t size;               /* of the ROM */
   size_t ram_size;
   size_t initial_ram_size;

   uint64_t timeout;          /* FA2: when the flash is done; WD: when the switch began */

   /* What was mapped where the hotspots are; accesses are passed on to it */
   system_page_access_t hotspot_pages[8];

   cart_dpc_t dpc;

   /* The offset into the ROM of the bank in each segment, beyond its end for RAM */
   uint32_t segment_offset[CART_ENHANCED_MAX_SEGMENTS];

   uint16_t bank_shift;
   uint16_t bank_size;
   uint16_t bank_mask;
   uint16_t bank_segments;
   uint16_t ram_bank_shift;
   uint16_t ram_bank_count;
   uint16_t ram_mask;

   /* Offsets into the window of ROM, and of the two ports of RAM */
   uint16_t rom_offset;
   uint16_t write_offset;
   uint16_t read_offset;

   uint16_t pending_bank;     /* FC, WD */
   uint16_t current_bank;     /* WD */

   bool ram_write_high;
   bool direct_peek;          /* the ROM is read without asking the cartridge */
   bool latch;                /* FE: the last access was the hotspot; MDM, TVBOY:
                                 banking is disabled; GL: the PROM is enabled */
} cart_enhanced_t;

/* WD: the 1K banks that its banks show in the four segments */
extern const uint8_t cart_wd_segments[8][4];

/* The description of a scheme, or NULL if it isn't one of these */
const cart_enhanced_type_t *cart_enhanced_type(enum bankswitch_type type);

/* 'cart->base' has to be initialised. The image is copied. False if there is
   no memory */
bool cart_enhanced_init(cart_enhanced_t *cart, enum bankswitch_type type,
                        const uint8_t *image, size_t size);
/* Doesn't free 'cart->base' */
void cart_enhanced_free(cart_enhanced_t *cart);

/* Fills in what the system calls */
void cart_enhanced_device(cart_enhanced_t *cart, system_device_t *device);

void cart_enhanced_install(cart_enhanced_t *cart, system_t *system);
void cart_enhanced_reset(cart_enhanced_t *cart);
void cart_enhanced_console_changed(cart_enhanced_t *cart, unsigned timing);
uint8_t cart_enhanced_peek(cart_enhanced_t *cart, uint16_t address);
bool cart_enhanced_poke(cart_enhanced_t *cart, uint16_t address, uint8_t value);
bool cart_enhanced_save(const cart_enhanced_t *cart, serializer_t *out);
bool cart_enhanced_load(cart_enhanced_t *cart, serializer_t *in);

/* What a frame that is undone doesn't take back by itself */
void cart_enhanced_save_carried(const cart_enhanced_t *cart, serializer_t *out);
void cart_enhanced_load_carried(cart_enhanced_t *cart, serializer_t *in);

/* Maps a bank into a segment. Whether that was allowed */
bool cart_enhanced_bank(cart_enhanced_t *cart, uint16_t bank, uint16_t segment);
uint16_t cart_enhanced_get_bank(const cart_enhanced_t *cart, uint16_t address);
#define cart_enhanced_segment_bank(cart, segment) \
   ((uint16_t)((cart)->segment_offset[(segment) % (cart)->bank_segments] >> (cart)->bank_shift))
#define cart_enhanced_bank_count(cart) ((uint16_t)((cart)->size >> (cart)->bank_shift))

bool cart_enhanced_can_execute(const cart_enhanced_t *cart, uint16_t pc);
/* Whether it could be patched */
bool cart_enhanced_patch(cart_enhanced_t *cart, uint16_t address, uint8_t value);

/* FA2: 'path' is what the name of the flash file starts with */
void cart_fa2_set_flash_file(cart_enhanced_t *cart, const char *path);
enum cart_fa2_flash
{
   CART_FA2_ERASE = 0,
   CART_FA2_READ,
   CART_FA2_WRITE
};
void cart_fa2_flash(cart_enhanced_t *cart, enum cart_fa2_flash operation);

RETRO_END_DECLS

#endif
