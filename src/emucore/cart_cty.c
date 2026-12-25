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

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cart_cty.h"
#include "logger.h"

/* The passing of an operation of the EEPROM, in cycles */
#define READ_CYCLES  596591    /* 0.5 s */
#define WRITE_CYCLES 1193182   /* 1 s */

#define EEPROM_SIZE  256       /* four score tables of 64 bytes */
#define TABLE_SIZE   60        /* what is kept of each, from its fifth byte on */

#define RANDOM_SEED  0x2b435044UL

#define NUM_NOTES    63

/* Of the notes; this is in the driver of the Harmony cartridge, not in the ROM */
static const uint32_t frequency_table[NUM_NOTES] = {
           0,  /* CONT 0 Continue Note */
           0,  /* REPEAT 1 Repeat Song */
           0,  /* REST 2 Note Rest */
    11811160,  /* A2 */
    12513387,  /* A2s */
    13257490,  /* B2 */
    14045832,  /* C2 */
    14881203,  /* C2s */
    15765966,  /* D2 */
    16703557,  /* D2s */
    17696768,  /* E2 */
    18749035,  /* F2 */
    19864009,  /* F2s */
    21045125,  /* G2 */
    22296464,  /* G2s */
    23622320,  /* A3 */
    25026989,  /* A3s */
    26515195,  /* B3 */
    28091878,  /* C3 */
    29762191,  /* C3s */
    31531932,  /* D3 */
    33406900,  /* D3s */
    35393537,  /* E3 */
    37498071,  /* F3 */
    39727803,  /* F3s */
    42090250,  /* G3 */
    44592927,  /* G3s */
    47244640,  /* A4 */
    50053978,  /* A4s */
    53030391,  /* B4 */
    56183756,  /* C4 (Middle C) */
    59524596,  /* C4s */
    63064079,  /* D4 */
    66814014,  /* D4s */
    70787074,  /* E4 */
    74996142,  /* F4 */
    79455606,  /* F4s */
    84180285,  /* G4 */
    89186069,  /* G4s */
    94489281,  /* A5 */
   100107957,  /* A5s */
   106060567,  /* B5 */
   112367297,  /* C5 */
   119048977,  /* C5s */
   126128157,  /* D5 */
   133628029,  /* D5s */
   141573933,  /* E5 */
   149992288,  /* F5 */
   158911428,  /* F5s */
   168360785,  /* G5 */
   178371925,  /* G5s */
   188978561,  /* A6 */
   200215913,  /* A6s */
   212121348,  /* B6 */
   224734593,  /* C6 */
   238098169,  /* C6s */
   252256099,  /* D6 */
   267256058,  /* D6s */
   283147866,  /* E6 */
   299984783,  /* F6 */
   317822855,  /* F6s */
   336721571,  /* G6 */
   356744064   /* G6s */
};

static bool bank(cartridge_t *base, uint16_t which, uint16_t segment)
{
   unsigned address;
   system_page_access_t page;
   cart_cty_t *cart = (cart_cty_t*)base;

   (void)segment;
   if (base->hotspots_locked)
      return false;

   cart->bank_offset = (which & 7) << 12;

   /* Every read has to be seen, for the LDA # that reads the music */
   cartridge_page_init(base, &page, SYSTEM_PAGE_READ);
   for (address = 0x1080; address < 0x2000; address += SYSTEM_PAGE_SIZE)
   {
      cartridge_page_records(base, &page, cart->bank_offset + (address & CARTRIDGE_ROM_MASK));
      system_set_page_access(base->system, address, &page);
   }

   return base->bank_changed = true;
}

static bool setup(cartridge_t *base, const uint8_t *image, size_t size)
{
   const size_t capacity = CART_CTY_IMAGE_SIZE + CART_CTY_TUNE_SIZE;
   cart_cty_t *cart      = (cart_cty_t*)base;

   cart->clock_rate    = cartridge_clock_rates[0];
   cart->random_number = RANDOM_SEED;
   /* No tunes if the ROM is an old one */
   cart->image = (uint8_t*)calloc(capacity, 1);
   if (!cart->image || !cartridge_create_access_arrays(base, CART_CTY_IMAGE_SIZE))
      return false;

   memcpy(cart->image, image, size < capacity ? size : capacity);
   return true;
}

static void cart_free(cartridge_t *base)
{
   cart_cty_t *cart = (cart_cty_t*)base;

   free(cart->image);
   free(cart->eeprom_file);
}

static void reset(cartridge_t *base)
{
   cart_cty_t *cart = (cart_cty_t*)base;

   cartridge_initialize_ram(base, cart->ram, CART_CTY_RAM_SIZE, 0);
   cartridge_initialize_start_bank(base, 1, 8, true);
   memset(cart->ram, 0xff, 4);

   cart->lda_immediate     = false;
   cart->random_number     = RANDOM_SEED;
   cart->timeout           = 0;
   cart->audio_cycles      = 0;
   cart->fractional_clocks = 0.0;

   bank(base, base->start_bank, 0);
}

static void console_changed(cartridge_t *base, unsigned timing)
{
   if (timing < 3)
      ((cart_cty_t*)base)->clock_rate = cartridge_clock_rates[timing];
}

static void install(cartridge_t *base)
{
   cartridge_claim_pages(base, 0x1000, 0x1080, SYSTEM_PAGE_READ);
   bank(base, base->start_bank, 0);
}

static void set_nvram_file(cartridge_t *base, const char *path)
{
   static const char suffix[] = "_eeprom.dat";
   const size_t len           = strlen(path);
   cart_cty_t *cart           = (cart_cty_t*)base;

   free(cart->eeprom_file);
   cart->eeprom_file = (char*)malloc(len + sizeof(suffix));
   if (cart->eeprom_file)
   {
      memcpy(cart->eeprom_file, path, len);
      memcpy(cart->eeprom_file + len, suffix, sizeof(suffix));
   }
}

static void load_score(cart_cty_t *cart, unsigned index)
{
   uint8_t scores[EEPROM_SIZE];
   serializer_t file;

   if (!cart->eeprom_file || !serializer_open(&file, cart->eeprom_file, SERIALIZER_READ_ONLY))
      return;

   /* Zeros when it can't be read */
   serializer_get_byte_array(&file, scores, EEPROM_SIZE);
   memcpy(cart->ram + 4, scores + (index << 6) + 4, TABLE_SIZE);
   serializer_free(&file);
}

/* All of them are erased with an index beyond the last one */
static void save_score(cart_cty_t *cart, unsigned index)
{
   uint8_t scores[EEPROM_SIZE];
   serializer_t file;

   if (!cart->eeprom_file || !serializer_open(&file, cart->eeprom_file, SERIALIZER_READ_WRITE))
      return;

   if (index < 4)
   {
      serializer_get_byte_array(&file, scores, EEPROM_SIZE);
      memcpy(scores + (index << 6) + 4, cart->ram + 4, TABLE_SIZE);
      serializer_rewind(&file);
   }
   else
      memset(scores, 0, EEPROM_SIZE);

   serializer_put_byte_array(&file, scores, EEPROM_SIZE);
   if (!serializer_ok(&file))
      logger_error("CartridgeCTY: ERROR saving score table");
   serializer_free(&file);
}

/* An access to $1FF4 starts the operation that was written to $1000, with an
   index in the upper four bits. Bit 6 is set for as long as that takes on the
   real thing; then the first byte of RAM is cleared, which means success. */
static uint8_t eeprom_status(cart_cty_t *cart)
{
   const uint8_t value   = cart->image[cart->bank_offset + 0x0ff4];
   const uint64_t cycles = cart->base.system->cycles;
   const unsigned index  = cart->operation >> 4;

   if (cart->base.hotspots_locked)
      return 0xff;

   if (cart->timeout == 0)
   {
      switch (cart->operation & 0x0f)
      {
         case 1:  /* another tune, which there only have to be pointed to */
            if (index < 7)
            {
               cart->timeout       = cycles + READ_CYCLES;
               cart->tune_offset   = index << 12;
               cart->tune_position = 0;
            }
            break;

         case 2:
            if (index < 4)
            {
               cart->timeout = cycles + READ_CYCLES;
               load_score(cart, index);
            }
            break;

         case 3:
            if (index < 4)
            {
               cart->timeout = cycles + WRITE_CYCLES;
               save_score(cart, index);
            }
            break;

         case 4:
            cart->timeout = cycles + WRITE_CYCLES;
            save_score(cart, 4);
            break;
      }
      return value | 0x40;
   }

   /* A state of an earlier time may have been loaded meanwhile */
   if (cycles >= cart->timeout || cart->timeout - cycles > WRITE_CYCLES)
   {
      cart->timeout = 0;
      cart->ram[0]  = 0;
      return value & ~0x40;
   }

   return value | 0x40;
}

static uint8_t read_note(const cart_cty_t *cart, unsigned position)
{
   const uint32_t offset = cart->tune_offset + (uint16_t)position;
   const uint8_t note    = offset < CART_CTY_TUNE_SIZE
                         ? cart->image[CART_CTY_IMAGE_SIZE + offset] : 0;

   return note < NUM_NOTES ? note : 0;
}

/* Three notes: 0 goes on with the last one, 1 as the third one repeats all */
static void update_tune(cart_cty_t *cart)
{
   int i;
   const unsigned position = cart->tune_position * 3;

   cart->tune_position++;
   for (i = 0; i < 2; i++)
   {
      const uint8_t note = read_note(cart, position + i);

      if (note)
         cart->frequencies[i] = frequency_table[note];
   }

   if (read_note(cart, position + 2) == 1)
      cart->tune_position = 0;
   else
      cart->frequencies[2] = frequency_table[read_note(cart, position + 2)];
}

static void update_music(cart_cty_t *cart)
{
   int i;
   uint32_t whole;
   const uint64_t now    = cart->base.system->cycles;
   const uint32_t cycles = (uint32_t)(now - cart->audio_cycles);
   const double clocks   = ((20000.0 * cycles) / cart->clock_rate) + cart->fractional_clocks;

   whole                   = (uint32_t)clocks;
   cart->audio_cycles      = now;
   cart->fractional_clocks = clocks - (double)whole;

   for (i = 0; i < 3; i++)
      cart->counters[i] += cart->frequencies[i] * whole;
}

static uint8_t peek(cartridge_t *base, uint16_t address)
{
   cart_cty_t *cart      = (cart_cty_t*)base;
   const uint16_t offset = address & CARTRIDGE_ROM_MASK;
   const uint8_t value   = cart->image[cart->bank_offset + offset];
   const bool immediate  = cart->lda_immediate;

   /* The debugger must not change anything */
   if (base->hotspots_locked)
      return value;

   cart->lda_immediate = false;

   /* LDA #$F2 reads the sound: how many of the voices are up */
   if (immediate && value == 0xf2)
   {
      update_music(cart);
      return (uint8_t)(((cart->counters[0] >> 31) + (cart->counters[1] >> 31)
                      + (cart->counters[2] >> 31)) << 2);
   }

   if (offset < 0x0040)
      return cartridge_peek_ram(base, &cart->ram[offset], address);

   if (offset < 0x0080)
   {
      switch (offset)
      {
         case 0x0041:  /* the next random number */
            cart->random_number = (cart->random_number & (1UL << 10) ? 0x10adab1eUL : 0)
                                ^ ((cart->random_number >> 11) | (cart->random_number << 21));
            return (uint8_t)cart->random_number;
         case 0x0042:
            return (uint8_t)cart->tune_position;
         case 0x0043:
            return (uint8_t)(cart->tune_position >> 8);
      }
      return cart->ram[offset - 0x0040];
   }

   if (offset == 0x0ff4)
      return eeprom_status(cart);
   if (offset >= 0x0ff5 && offset <= 0x0ffb)
      bank(base, offset - 0x0ff4, 0);

   cart->lda_immediate = value == 0xa9;
   return value;
}

static bool poke(cartridge_t *base, uint16_t address, uint8_t value)
{
   cart_cty_t *cart      = (cart_cty_t*)base;
   const uint16_t offset = address & CARTRIDGE_ROM_MASK;

   if (offset < 0x0040)
   {
      switch (offset)
      {
         case 0x0000:
            cart->operation = value;
            break;
         case 0x0001:
            cart->random_number = RANDOM_SEED;
            break;
         case 0x0002:  /* back to the beginning of the tune */
            cart->tune_position = 0;
            memset(cart->counters, 0, sizeof(cart->counters));
            memset(cart->frequencies, 0, sizeof(cart->frequencies));
            break;
         case 0x0003:
            update_tune(cart);
            break;
         default:
            cartridge_poke_ram(base, &cart->ram[offset], address, value);
            break;
      }
   }
   else if (offset == 0x0ff4)
      eeprom_status(cart);
   else if (offset >= 0x0ff5 && offset <= 0x0ffb)
      bank(base, offset - 0x0ff4, 0);

   return false;
}

static uint16_t bank_count(const cartridge_t *base)
{
   (void)base;
   return 8;
}

static uint16_t get_bank(const cartridge_t *base, uint16_t address)
{
   (void)address;
   return ((const cart_cty_t*)base)->bank_offset >> 12;
}

static bool patch(cartridge_t *base, uint16_t address, uint8_t value)
{
   cart_cty_t *cart = (cart_cty_t*)base;

   address &= CARTRIDGE_ROM_MASK;
   if (address < 0x0080)
      cart->ram[address & (CART_CTY_RAM_SIZE - 1)] = value;
   else
      cart->image[cart->bank_offset + address] = value;

   return base->bank_changed = true;
}

static const uint8_t *image_of(const cartridge_t *base, size_t *size)
{
   *size = CART_CTY_IMAGE_SIZE;
   return ((const cart_cty_t*)base)->image;
}

static bool save(const cartridge_t *base, serializer_t *out)
{
   const cart_cty_t *cart = (const cart_cty_t*)base;

   serializer_put_short(out, cart->bank_offset >> 12);
   serializer_put_byte_array(out, cart->ram, CART_CTY_RAM_SIZE);
   serializer_put_byte(out, cart->operation);
   serializer_put_short(out, cart->tune_position);
   serializer_put_bool(out, cart->lda_immediate);
   serializer_put_int(out, cart->random_number);
   serializer_put_long(out, cart->audio_cycles);
   serializer_put_double(out, cart->fractional_clocks);
   serializer_put_int_array(out, cart->counters, 3);
   serializer_put_int_array(out, cart->frequencies, 3);
   serializer_put_long(out, cart->tune_offset);

   return serializer_ok(out);
}

static bool load(cartridge_t *base, serializer_t *in)
{
   cart_cty_t *cart = (cart_cty_t*)base;

   bank(base, serializer_get_short(in), 0);
   serializer_get_byte_array(in, cart->ram, CART_CTY_RAM_SIZE);
   cart->operation         = serializer_get_byte(in);
   cart->tune_position     = serializer_get_short(in);
   cart->lda_immediate     = serializer_get_bool(in);
   cart->random_number     = serializer_get_int(in);
   cart->audio_cycles      = serializer_get_long(in);
   cart->fractional_clocks = serializer_get_double(in);
   serializer_get_int_array(in, cart->counters, 3);
   serializer_get_int_array(in, cart->frequencies, 3);
   cart->tune_offset       = (uint32_t)serializer_get_long(in) & 0x7000;

   return serializer_ok(in);
}

static void save_carried(const cartridge_t *base, serializer_t *out)
{
   serializer_put_long(out, ((const cart_cty_t*)base)->timeout);
}

static void load_carried(cartridge_t *base, serializer_t *in)
{
   ((cart_cty_t*)base)->timeout = serializer_get_long(in);
}

const cartridge_ops_t cart_cty_ops = {
   "CartridgeCTY", sizeof(cart_cty_t), setup, cart_free, install, reset, console_changed,
   peek, poke, save, load, bank_count, bank, get_bank, patch, image_of, NULL, NULL, save_carried,
   load_carried, set_nvram_file, NULL,
   NULL
};
