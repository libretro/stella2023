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

#include "cart_dpcp.h"

#define IMAGE_SIZE     (32 * 1024)
#define DRIVER_SIZE    (3 * 1024)
#define NUM_BANKS      6
#define PROGRAM_SIZE   (NUM_BANKS * 4096)
#define NOTES_SIZE     1024              /* after the display data */

#define FIRST_RANDOM   0x2b435044        /* "DPC+" */
#define RANDOM_BITS    0x10adab1e

static void check_switch(cart_dpcp_t *cart, uint16_t address)
{
   const unsigned which = address - 0x0ff6u;

   if (which < NUM_BANKS)
      cart_arm_bank(&cart->arm.base, (uint16_t)which, 0);
}

static void call(cart_dpcp_t *cart, uint8_t function)
{
   unsigned i;
   const uint8_t *parameters = cart->parameters;
   uint8_t *to               = &cart->arm.display[cart->counters[parameters[2] & 7]];

   switch (function)
   {
      case 0:
         cart->parameter_pointer = 0;
         break;
      case 1:  /* fill a fetcher from the ROM */
      {
         const unsigned from = parameters[0] | (parameters[1] << 8);

         for (i = 0; i < parameters[3]; i++)
            to[i] = from + i < IMAGE_SIZE - DRIVER_SIZE ? cart->arm.program[from + i] : 0;
         cart->parameter_pointer = 0;
         break;
      }
      case 2:  /* or with a value */
         memset(to, parameters[0], parameters[3]);
         cart->parameter_pointer = 0;
         break;
      default:
         cart_arm_call(&cart->arm, function);
         break;
   }
}

static uint8_t peek_register(cart_dpcp_t *cart, unsigned address)
{
   uint8_t value;
   const unsigned i = address & 7;
   cart_arm_t *arm  = &cart->arm;

   /* Set while a fetcher is in its window */
#define FLAG() ((uint8_t)(cart->tops[i] - cart->counters[i]) \
      > (uint8_t)(cart->tops[i] - cart->bottoms[i]) ? 0xff : 0)

   switch (address >> 3)
   {
      case 0:
         switch (i)
         {
            case 0:  /* on to the next number */
               cart->random = (cart->random & (1 << 10) ? RANDOM_BITS : 0)
                            ^ ((cart->random >> 11) | (cart->random << 21));
               return (uint8_t)cart->random;
            case 1:  /* back to the last one */
               if (cart->random & 0x80000000)
                  cart->random ^= RANDOM_BITS;
               cart->random = (cart->random << 11) | (cart->random >> 21);
               return (uint8_t)cart->random;
            case 2:
               return (uint8_t)(cart->random >> 8);
            case 3:
               return (uint8_t)(cart->random >> 16);
            case 4:
               return (uint8_t)(cart->random >> 24);
            case 5:
            {
               const uint8_t *display = arm->display;

               /* Waveforms of 32 bytes */
               cart_arm_update_music(arm);
               return (uint8_t)(
                     display[(cart->music_waveforms[0] << 5) + (arm->music_counters[0] >> 27)]
                   + display[(cart->music_waveforms[1] << 5) + (arm->music_counters[1] >> 27)]
                   + display[(cart->music_waveforms[2] << 5) + (arm->music_counters[2] >> 27)]);
            }
         }
         return 0;
      case 1:
         value             = arm->display[cart->counters[i]];
         cart->counters[i] = (cart->counters[i] + 1) & 0x0fff;
         return value;
      case 2:
         value             = arm->display[cart->counters[i]] & FLAG();
         cart->counters[i] = (cart->counters[i] + 1) & 0x0fff;
         return value;
      case 3:
         value                        = arm->display[cart->fractional_counters[i] >> 8];
         cart->fractional_counters[i] = (cart->fractional_counters[i]
                                       + cart->fractional_increments[i]) & 0x0fffff;
         return value;
      case 4:
         return i < 4 ? FLAG() : 0;
   }
#undef FLAG
   return 0;
}

static uint8_t peek(cartridge_t *base, uint16_t address)
{
   uint8_t value;
   cart_dpcp_t *cart = (cart_dpcp_t*)base;

   if (plus_rom_is_valid(&base->plus_rom)
         && plus_rom_peek_hotspot(&base->plus_rom, address, &value))
      return value;

   address &= CARTRIDGE_ROM_MASK;
   value    = cart->arm.program[cart->arm.bank_offset + address];

   /* Nothing changes when a cheat looks at the ROM */
   if (base->hotspots_locked)
      return value;

   /* Most of the program is nothing special */
   if (address >= 0x28 && address < 0x0fc0 && value != 0xa9 && !cart->lda_immediate)
      return value;

   if (cart->lda_immediate)
   {
      cart->lda_immediate = false;
      if (cart->fast_fetch && value < 0x28)
         return peek_register(cart, value);
   }
   if (address < 0x28)
      return peek_register(cart, address);

   check_switch(cart, address);
   cart->lda_immediate = cart->fast_fetch && value == 0xa9;

   return value;
}

static void poke_register(cart_dpcp_t *cart, unsigned address, uint8_t value)
{
   const unsigned i = address & 7;

   switch (address >> 3)
   {
      case 0x5:
         cart->fractional_counters[i] = (cart->fractional_counters[i] & cart->fractional_low_mask)
                                      | ((uint32_t)value << 8);
         break;
      case 0x6:
         cart->fractional_counters[i] = (cart->fractional_counters[i] & 0x00ffff)
                                      | ((uint32_t)(value & 0x0f) << 16);
         break;
      case 0x7:
         cart->fractional_increments[i] = value;
         cart->fractional_counters[i]  &= 0x0fff00;
         break;
      case 0x8:
         cart->tops[i] = value;
         break;
      case 0x9:
         cart->bottoms[i] = value;
         break;
      case 0xa:
         cart->counters[i] = (cart->counters[i] & 0x0f00) | value;
         break;
      case 0xb:
         if (i == 0)
            cart->fast_fetch = value == 0;
         else if (i == 1)
         {
            if (cart->parameter_pointer < 8)
               cart->parameters[cart->parameter_pointer++] = value;
         }
         else if (i == 2)
            call(cart, value);
         else if (i >= 5)
            cart->music_waveforms[i - 5] = value & 0x7f;
         break;
      case 0xc:  /* in front of what is there */
         cart->counters[i] = (cart->counters[i] - 1) & 0x0fff;
         cart->arm.display[cart->counters[i]] = value;
         break;
      case 0xd:
         cart->counters[i] = (uint16_t)((value & 0x0f) << 8) | (cart->counters[i] & 0x00ff);
         break;
      case 0xe:
         if (i == 0)
            cart->random = FIRST_RANDOM;
         else if (i < 5)
         {
            const unsigned shift = (i - 1) * 8;

            cart->random = (cart->random & ~((uint32_t)0xff << shift))
                         | ((uint32_t)value << shift);
         }
         else
            cart->arm.music_frequencies[i - 5] =
               cart_arm_get32(&cart->arm.display[CART_DPCP_DISPLAY_SIZE + value * 4]);
         break;
      case 0xf:
         cart->arm.display[cart->counters[i]] = value;
         cart->counters[i] = (cart->counters[i] + 1) & 0x0fff;
         break;
   }
}

static void poke(cartridge_t *base, uint16_t address, uint8_t value)
{
   cart_dpcp_t *cart = (cart_dpcp_t*)base;

   if (plus_rom_is_valid(&base->plus_rom)
         && plus_rom_poke_hotspot(&base->plus_rom, address, value))
      return;

   address &= CARTRIDGE_ROM_MASK;
   if (address >= 0x28 && address < 0x80)
      poke_register(cart, address, value);
   else
      check_switch(cart, address);
}

static void initial_state(cart_dpcp_t *cart)
{
   cart_arm_t *arm = &cart->arm;

   memset(arm->ram.bytes, 0, sizeof(arm->ram.bytes));
   memcpy(arm->display, arm->program + PROGRAM_SIZE, CART_DPCP_DISPLAY_SIZE + NOTES_SIZE);

   memset(cart->tops, 0, sizeof(cart->tops));
   memset(cart->bottoms, 0, sizeof(cart->bottoms));
   memset(cart->counters, 0, sizeof(cart->counters));
   memset(cart->fractional_counters, 0, sizeof(cart->fractional_counters));
   memset(cart->fractional_increments, 0, sizeof(cart->fractional_increments));
   memset(cart->music_waveforms, 0, sizeof(cart->music_waveforms));
   cart->random        = FIRST_RANDOM;
   cart->fast_fetch    = false;
   cart->lda_immediate = false;
   cart_arm_initial_state(arm);
}

static bool setup(cartridge_t *base, const uint8_t *image, size_t size)
{
   cart_dpcp_t *cart = (cart_dpcp_t*)base;
   cart_arm_t *arm   = &cart->arm;

   if (size > IMAGE_SIZE)
      size = IMAGE_SIZE;
   /* A smaller one lacks the start, which is the driver */
   if (!cart_arm_set_image(arm, image, size, IMAGE_SIZE - size, IMAGE_SIZE))
      return false;

   arm->program    = arm->image + DRIVER_SIZE;
   arm->display    = arm->ram.bytes + DRIVER_SIZE;
   arm->ram_size   = CART_DPCP_RAM_SIZE;
   arm->bank_count = NUM_BANKS;
   arm->window     = 0x80;
   if (!cart_arm_start(arm, IMAGE_SIZE, 0x0c00, 0x0c08, 0x40001ffc, THUMB_CONFIGURE_DPCPLUS))
      return false;

   /* With some drivers the playfield of a bB game jitters, if the increments
      aren't set again before every drawscreen:

        17884ec14f9b1d06fe8d617a1fbdcf47  jitters
        b328dbdf787400c0f0e2b88b425872a5  jitters
        5f80b5a5adbe483addc3f6e6f1b472f8  stable
        8dd73b44fd11c488326ce507cbeb19d1  stable, but not on a Harmony Encore */
   md5_text(image, size < DRIVER_SIZE ? size : DRIVER_SIZE, cart->driver_md5);
   cart->fractional_low_mask = 0x0f00ff;
   if (!strcmp(cart->driver_md5, "5f80b5a5adbe483addc3f6e6f1b472f8")
         || !strcmp(cart->driver_md5, "8dd73b44fd11c488326ce507cbeb19d1"))
      cart->fractional_low_mask = 0x0f0000;

   initial_state(cart);
   return true;
}

static void reset(cartridge_t *base)
{
   cart_dpcp_t *cart = (cart_dpcp_t*)base;

   initial_state(cart);
   cart_arm_reset(&cart->arm, NUM_BANKS - 1);
}

static bool save(const cartridge_t *base, serializer_t *out)
{
   const cart_dpcp_t *cart = (const cart_dpcp_t*)base;
   const cart_arm_t *arm   = &cart->arm;

   serializer_put_short(out, arm->bank_offset);
   serializer_put_byte_array(out, arm->ram.bytes, arm->ram_size);
   serializer_put_byte_array(out, cart->tops, 8);
   serializer_put_byte_array(out, cart->bottoms, 8);
   serializer_put_short_array(out, cart->counters, 8);
   serializer_put_int_array(out, cart->fractional_counters, 8);
   serializer_put_byte_array(out, cart->fractional_increments, 8);
   serializer_put_bool(out, cart->fast_fetch);
   serializer_put_bool(out, cart->lda_immediate);
   serializer_put_byte_array(out, cart->parameters, 8);
   serializer_put_int_array(out, arm->music_counters, 3);
   serializer_put_int_array(out, arm->music_frequencies, 3);
   serializer_put_short_array(out, cart->music_waveforms, 3);
   serializer_put_int(out, cart->random);
   serializer_put_long(out, arm->audio_cycles);
   serializer_put_double(out, arm->fractional_clocks);
   serializer_put_long(out, arm->arm_cycles);

   return cart_arm_save(arm, out);
}

static bool load(cartridge_t *base, serializer_t *in)
{
   int i;
   cart_dpcp_t *cart = (cart_dpcp_t*)base;
   cart_arm_t *arm   = &cart->arm;

   arm->bank_offset = serializer_get_short(in);
   serializer_get_byte_array(in, arm->ram.bytes, arm->ram_size);
   serializer_get_byte_array(in, cart->tops, 8);
   serializer_get_byte_array(in, cart->bottoms, 8);
   serializer_get_short_array(in, cart->counters, 8);
   serializer_get_int_array(in, cart->fractional_counters, 8);
   serializer_get_byte_array(in, cart->fractional_increments, 8);
   cart->fast_fetch    = serializer_get_bool(in);
   cart->lda_immediate = serializer_get_bool(in);
   serializer_get_byte_array(in, cart->parameters, 8);
   serializer_get_int_array(in, arm->music_counters, 3);
   serializer_get_int_array(in, arm->music_frequencies, 3);
   serializer_get_short_array(in, cart->music_waveforms, 3);
   cart->random           = serializer_get_int(in);
   arm->audio_cycles      = serializer_get_long(in);
   arm->fractional_clocks = serializer_get_double(in);
   arm->arm_cycles        = serializer_get_long(in);

   /* They are used as they are */
   for (i = 0; i < 8; i++)
   {
      cart->counters[i]            &= 0x0fff;
      cart->fractional_counters[i] &= 0x0fffff;
   }
   for (i = 0; i < 3; i++)
      cart->music_waveforms[i] &= 0x7f;

   return cart_arm_load(arm, in);
}

static void save_carried(const cartridge_t *base, serializer_t *out)
{
   serializer_put_byte(out, ((const cart_dpcp_t*)base)->parameter_pointer);
   cart_arm_save_carried(base, out);
}

static void load_carried(cartridge_t *base, serializer_t *in)
{
   ((cart_dpcp_t*)base)->parameter_pointer = serializer_get_byte(in);
   cart_arm_load_carried(base, in);
}

const cartridge_ops_t cart_dpcp_ops = {
   "CartridgeDPC+", sizeof(cart_dpcp_t), setup, cart_arm_free, cart_arm_install, reset,
   cart_arm_console_changed, peek, poke, save, load, cart_arm_bank_count, cart_arm_bank,
   cart_arm_get_bank, cart_arm_patch, cart_arm_image, save_carried, load_carried,
   NULL, NULL, cart_arm_ram
};
