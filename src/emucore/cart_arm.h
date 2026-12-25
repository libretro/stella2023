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

#ifndef CART_ARM_H
#define CART_ARM_H

#include <stddef.h>
#include <stdint.h>

#include <boolean.h>
#include <retro_common_api.h>

#include "cartridge.h"
#include "thumbulator.h"

/*
  What the cartridges with an ARM have in common: BUS, CDF and DPC+. The 6507
  sees 4K banks of a program, below which a window of registers is laid over
  the ROM. A driver, that starts out in ROM and runs from RAM, gives it streams
  of display data and three voices of music, and it can have the ARM run a
  program of its own.
*/

RETRO_BEGIN_DECLS

/* As much as the ARM can reach, whatever the cartridge has */
#define CART_ARM_RAM_SIZE (32 * 1024)

typedef struct cart_arm
{
   cartridge_t base;

   thumbulator_t *thumb;
   uint8_t *image;             /* followed by CART_ARM_IMAGE_SPARE zeros */
   const uint8_t *shown_image; /* 'shown_size' bytes that were given */
   uint8_t *program;           /* the first bank, in the image */
   uint8_t *display;           /* in RAM */
   size_t shown_size;

   uint64_t audio_cycles;      /* when the music was last brought up to date */
   uint64_t arm_cycles;        /* when the ARM last ran */
   double clock_rate;
   double fractional_clocks;   /* of the music, not used yet */
   uint32_t music_counters[3];
   uint32_t music_frequencies[3];

   uint32_t ram_size;          /* of the cartridge, and in a state */
   uint16_t bank_offset;
   uint16_t bank_count;
   uint16_t window;            /* size of the registers at the start of a bank */
   uint8_t waveform_sizes[3];
   bool inc_cycles;            /* the ARM takes time of the 6507 */

#ifdef DEBUGGER_SUPPORT
   /* Of the last run of the ARM, and the one before */
   thumb_stats_t stats;
   thumb_stats_t prev_stats;
   uint32_t cycles;
   uint32_t prev_cycles;
#endif

   union
   {
      uint16_t half_words[CART_ARM_RAM_SIZE / 2];
      uint8_t bytes[CART_ARM_RAM_SIZE];
   } ram;
} cart_arm_t;

/* The two operands of an instruction at the very end can be looked at */
#define CART_ARM_IMAGE_SPARE 4

/* Little endian, as the ARM has them */
#define cart_arm_get32(p) \
   ((uint32_t)(p)[0] | ((uint32_t)(p)[1] << 8) | ((uint32_t)(p)[2] << 16) | ((uint32_t)(p)[3] << 24))
#define cart_arm_put32(p, value) \
   ((p)[0] = (uint8_t)(value),         (p)[1] = (uint8_t)((value) >> 8), \
    (p)[2] = (uint8_t)((value) >> 16), (p)[3] = (uint8_t)((value) >> 24))

/* An image of 'size' bytes at 'offset' of one of 'room' bytes. False if there
   is no memory. */
bool cart_arm_set_image(cart_arm_t *cart, const uint8_t *image, size_t size,
                        size_t offset, size_t room);
/* Once the image, the program and the number of banks are known */
bool cart_arm_start(cart_arm_t *cart, size_t room, uint32_t c_base, uint32_t c_start,
                    uint32_t c_stack, enum thumb_configure configure_for);

/* The settings of the ARM, back to what the user wants */
void cart_arm_initial_state(cart_arm_t *cart);
/* For the end of a reset: goes to the first bank */
void cart_arm_reset(cart_arm_t *cart, uint16_t start_bank);
/* What the program calls with 254, or 255 without interrupts for the music */
void cart_arm_call(cart_arm_t *cart, uint8_t function);
/* Has the counters of the music catch up with the CPU */
void cart_arm_update_music(cart_arm_t *cart);
/* The sum of the three voices, that play waveforms at these places of the
   display data */
uint8_t cart_arm_mix(const cart_arm_t *cart, const uint32_t waveforms[3]);

/* The end of a state */
bool cart_arm_save(const cart_arm_t *cart, serializer_t *out);
bool cart_arm_load(cart_arm_t *cart, serializer_t *in);

/* What isn't in a state, so that the timer of the ARM doesn't run on during a
   frame that is undone */
void cart_arm_save_carried(const cartridge_t *base, serializer_t *out);
void cart_arm_load_carried(cartridge_t *base, serializer_t *in);

/* For the operations of a cartridge */
void cart_arm_free(cartridge_t *base);
void cart_arm_install(cartridge_t *base);
void cart_arm_console_changed(cartridge_t *base, unsigned timing);
uint16_t cart_arm_bank_count(const cartridge_t *base);
bool cart_arm_bank(cartridge_t *base, uint16_t which, uint16_t segment);
uint16_t cart_arm_get_bank(const cartridge_t *base, uint16_t address);
bool cart_arm_patch(cartridge_t *base, uint16_t address, uint8_t value);
const uint8_t *cart_arm_image(const cartridge_t *base, size_t *size);
const uint8_t *cart_arm_ram(const cartridge_t *base, size_t *size);

RETRO_END_DECLS

#endif
