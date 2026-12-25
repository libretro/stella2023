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

#include "cart_cdf.h"

#define DRIVER_SIZE     (2 * 1024)
#define MIN_SIZE        (32 * 1024)
#define MAX_SIZE        (512 * 1024)
#define NUM_BANKS       7

#define COMM_STREAM     0x20
#define JUMP_STREAM     0x21

#define DISPLAY_SIZE    (CART_ARM_RAM_SIZE - DRIVER_SIZE)

#define IS_PLUS(cart)          ((cart)->type == CART_CDFJ_PLUS)
#define FAST_FETCH_ON(cart)    (((cart)->mode & 0x0f) == 0)
#define DIGITAL_AUDIO_ON(cart) (((cart)->mode & 0xf0) == 0)

/* Pointers are PPPFF--- and increments ----IIFF, with F the fraction. CDFJ+ has
   pointers of PPPPFF--. */
#define POINTER_SHIFT(cart)    (IS_PLUS(cart) ? 16 : 20)

#define POINTER(cart, stream)  (&(cart)->arm.ram.bytes[(cart)->pointers + (stream) * 4])

static uint8_t read_stream(cart_cdf_t *cart, unsigned stream)
{
   uint8_t *p               = POINTER(cart, stream);
   const uint32_t pointer   = cart_arm_get32(p);
   const uint32_t increment = cart_cdf_increment(cart, stream) & 0xffff;
   const unsigned shift     = POINTER_SHIFT(cart);
   const uint32_t at        = pointer >> shift;
   const uint32_t next      = pointer + (increment << (shift - 8));

   cart_arm_put32(p, next);
   return at < DISPLAY_SIZE ? cart->arm.display[at] : 0;
}

uint32_t cart_cdf_waveform(const cart_cdf_t *cart, unsigned voice)
{
   const uint32_t at = cart_arm_get32(&cart->arm.ram.bytes[cart->waveforms + voice * 4])
                     - (0x40000000 + DRIVER_SIZE);

   return IS_PLUS(cart) ? at : at & 0x0fff;
}

static uint8_t amplitude(cart_cdf_t *cart)
{
   unsigned i;
   uint32_t waveforms[3];
   cart_arm_t *arm = &cart->arm;

   cart_arm_update_music(arm);
   if (DIGITAL_AUDIO_ON(cart))
   {
      uint8_t value;
      const unsigned shift = IS_PLUS(cart) ? 12 : 20;
      const uint32_t count = arm->music_counters[0];
      const uint32_t at    = cart_cdf_sample(cart) + (count >> (shift + 1));

      if (at < arm->shown_size)
         value = arm->shown_image[at];
      else if (at - 0x40000000 < CART_ARM_RAM_SIZE)
         value = arm->ram.bytes[at - 0x40000000];
      else
         value = 0;

      /* Two samples to a byte, the high one first */
      return (count >> shift) & 1 ? value & 0x0f : value >> 4;
   }

   for (i = 0; i < 3; i++)
      waveforms[i] = cart_cdf_waveform(cart, i);
   return cart_arm_mix(arm, waveforms);
}

/* $FFF5 to $FFFB for banks 0 to 6, or $FFF4 to $FFFA with CDFJ+. What is left
   does the same as the other end. */
static void check_switch(cart_cdf_t *cart, uint16_t address)
{
   const unsigned which = address - 0x0ff4u;

   if (which < 8)
      cart_arm_bank(&cart->arm.base,
            (uint16_t)((which + (IS_PLUS(cart) ? 0 : NUM_BANKS - 1)) % NUM_BANKS), 0);
}

static uint8_t peek(cartridge_t *base, uint16_t address)
{
   uint8_t value;
   const uint8_t *rom;
   cart_cdf_t *cart = (cart_cdf_t*)base;

   if (plus_rom_is_valid(&base->plus_rom)
         && plus_rom_peek_hotspot(&base->plus_rom, address, &value))
      return value;

   address &= CARTRIDGE_ROM_MASK;
   rom      = &cart->arm.program[cart->arm.bank_offset + address];
   value    = rom[0];

   /* Nothing changes when it's the debugger that reads */
   if (base->hotspots_locked)
      return value;

   if (cart->jump_active && cart->jump_address == address)
   {
      uint8_t *p             = POINTER(cart, cart->jump_stream);
      const uint32_t pointer = cart_arm_get32(p);
      const unsigned shift   = POINTER_SHIFT(cart);
      const uint32_t at      = pointer >> shift;
      const uint32_t next    = pointer + ((uint32_t)1 << shift);

      cart->jump_active--;
      cart->jump_address++;
      cart_arm_put32(p, next);
      return at < DISPLAY_SIZE ? cart->arm.display[at] : 0;
   }

   if (!FAST_FETCH_ON(cart))
   {
      cart->jump_address    = 0;
      cart->operand_address = CART_CDF_NO_OPERAND;
      check_switch(cart, address);
      return value;
   }

   /* JMP $0000, or also $0001 for the second stream */
   if (value == 0x4c && !(rom[1] & cart->jump_mask) && !rom[2])
   {
      cart->jump_active  = 2;
      cart->jump_address = address + 1;
      cart->jump_stream  = rom[1] + JUMP_STREAM;
      return value;
   }
   cart->jump_address = 0;

   if (cart->operand_address == address)
   {
      const unsigned first  = cart->fetch_offset ? cart->arm.ram.bytes[cart->fetch_offset] : 0;
      const unsigned stream = value - first;

      cart->operand_address = CART_CDF_NO_OPERAND;
      if (stream < cart->amplitude_stream)
         return read_stream(cart, stream);
      if (stream == cart->amplitude_stream)
         return amplitude(cart);
   }

   cart->operand_address = CART_CDF_NO_OPERAND;
   check_switch(cart, address);

   if (value == 0xa9 || (value == 0xa2 && cart->ldx_enabled)
         || (value == 0xa0 && cart->ldy_enabled))
      cart->operand_address = address + 1;

   return value;
}

static bool poke(cartridge_t *base, uint16_t address, uint8_t value)
{
   cart_cdf_t *cart = (cart_cdf_t*)base;

   if (plus_rom_is_valid(&base->plus_rom)
         && plus_rom_poke_hotspot(&base->plus_rom, address, value))
      return true;

   address &= CARTRIDGE_ROM_MASK;
   switch (address)
   {
      case 0x0ff0:
      {
         uint8_t *p             = POINTER(cart, COMM_STREAM);
         const uint32_t pointer = cart_arm_get32(p);
         const unsigned shift   = POINTER_SHIFT(cart);
         const uint32_t at      = pointer >> shift;
         const uint32_t next    = pointer + ((uint32_t)1 << shift);

         if (at < DISPLAY_SIZE)
            cart->arm.display[at] = value;
         cart_arm_put32(p, next);
         break;
      }
      case 0x0ff1:
      {
         uint8_t *p             = POINTER(cart, COMM_STREAM);
         const uint32_t pointer = cart_arm_get32(p) << 8;
         const uint32_t next    = (pointer & (IS_PLUS(cart) ? 0xff000000 : 0xf0000000))
                                | ((uint32_t)value << POINTER_SHIFT(cart));

         cart_arm_put32(p, next);
         break;
      }
      case 0x0ff2:
         cart->mode = value;
         break;
      case 0x0ff3:
         cart_arm_call(&cart->arm, value);
         break;
      default:
         check_switch(cart, address);
         break;
   }

   return false;
}

static void find_driver(cart_cdf_t *cart)
{
   unsigned i;
   const uint8_t *image = cart->arm.image;
   uint8_t version      = 0;

   cart->pointers         = 0x0098;
   cart->increments       = 0x0124;
   cart->waveforms        = 0x01b0;
   cart->amplitude_stream = 0x23;
   cart->jump_mask        = 0xfe;

   /* "PLUSCDFJ" and version 1 */
   for (i = 0; i < DRIVER_SIZE; i += 4)
      if (cart_arm_get32(&image[i]) == 0x53554c50)
      {
         if (cart_arm_get32(&image[i + 4]) == 0x4a464443
               && cart_arm_get32(&image[i + 8]) == 1)
            cart->type = CART_CDFJ_PLUS;
         break;
      }

   if (IS_PLUS(cart))
   {
      /* What the driver compares the opcode to, and what it subtracts */
      for (i = 0; i < DRIVER_SIZE; i += 4)
      {
         const uint32_t code = cart_arm_get32(&image[i]);

         if (code == 0x135200a2)
            cart->ldx_enabled = true;
         if (code == 0x135200a0)
            cart->ldy_enabled = true;
         if ((code & 0xffffff00) == 0xe2422000)
            cart->fetch_offset = (uint16_t)i;
      }
      cart->arm.base.name = "CartridgeCDFJ+";
      return;
   }

   /* "CDF" three times, each with the version */
   for (i = 0; i < DRIVER_SIZE; i += 4)
      if (!memcmp(&image[i], "CDF", 3) && !memcmp(&image[i + 4], "CDF", 3)
            && !memcmp(&image[i + 8], "CDF", 3))
      {
         version = image[i + 3];
         break;
      }

   if (version == 'J')
   {
      cart->type          = CART_CDFJ;
      cart->arm.base.name = "CartridgeCDFJ";
      return;
   }

   cart->amplitude_stream = 0x22;
   cart->jump_mask        = 0xff;
   if (version)
   {
      cart->type          = CART_CDF1;
      cart->pointers      = 0x00a0;
      cart->increments    = 0x0128;
      cart->arm.base.name = "CartridgeCDF1";
   }
   else
   {
      cart->type          = CART_CDF0;
      cart->pointers      = 0x06e0;
      cart->increments    = 0x0768;
      cart->waveforms     = 0x07f0;
      cart->arm.base.name = "CartridgeCDF0";
   }
}

static void initial_state(cart_cdf_t *cart)
{
   memcpy(cart->arm.ram.bytes, cart->arm.image, DRIVER_SIZE);

   /* No reading from streams, and three voices */
   cart->mode            = 0xff;
   cart->jump_address    = 0;
   cart->jump_active     = 0;
   cart->jump_stream     = 0;
   cart->operand_address = CART_CDF_NO_OPERAND;
   cart_arm_initial_state(&cart->arm);
}

static bool setup(cartridge_t *base, const uint8_t *image, size_t size)
{
   static const uint8_t configurations[] = {
      THUMB_CONFIGURE_CDF, THUMB_CONFIGURE_CDF1, THUMB_CONFIGURE_CDFJ, THUMB_CONFIGURE_CDFJPLUS
   };
   size_t room;
   uint32_t c_base  = 0x0800;
   uint32_t c_start = 0x0808;      /* after an ARM header */
   uint32_t c_stack = 0x40001ffc;
   cart_cdf_t *cart = (cart_cdf_t*)base;
   cart_arm_t *arm  = &cart->arm;

   if (size > MAX_SIZE)
      size = MAX_SIZE;
   room = size < MIN_SIZE ? MIN_SIZE : size;
   if (!cart_arm_set_image(arm, image, size, 0, room))
      return false;

   find_driver(cart);
   arm->display    = arm->ram.bytes + DRIVER_SIZE;
   arm->ram_size   = CART_ARM_RAM_SIZE;
   arm->bank_count = NUM_BANKS;
   arm->window     = 0x40;
   if (IS_PLUS(cart))
   {
      arm->program = arm->image + DRIVER_SIZE;
      c_base       = cart_arm_get32(&arm->image[0x17f8]) & 0xfffffffe;
      c_start      = c_base;
      c_stack      = cart_arm_get32(&arm->image[0x17f4]);
   }
   else  /* it is followed by 2K for the ARM */
      arm->program = arm->image + 2 * DRIVER_SIZE;

   if (!cartridge_create_access_arrays(base, room - (arm->program - arm->image))
         || !cart_arm_start(arm, room, c_base, c_start, c_stack,
               (enum thumb_configure)configurations[cart->type]))
      return false;

   initial_state(cart);
   return true;
}

static void reset(cartridge_t *base)
{
   cart_cdf_t *cart = (cart_cdf_t*)base;

   cartridge_initialize_ram(base, cart->arm.display, DISPLAY_SIZE, 0);
   initial_state(cart);
   cart_arm_reset(&cart->arm, IS_PLUS(cart) ? 0 : NUM_BANKS - 1);
}

static bool save(const cartridge_t *base, serializer_t *out)
{
   const cart_cdf_t *cart = (const cart_cdf_t*)base;
   const cart_arm_t *arm  = &cart->arm;

   serializer_put_short(out, arm->bank_offset);
   serializer_put_byte(out, cart->mode);
   serializer_put_byte(out, cart->jump_active);
   serializer_put_short(out, cart->operand_address);
   serializer_put_short(out, cart->jump_address);
   serializer_put_byte_array(out, arm->ram.bytes, arm->ram_size);
   serializer_put_int_array(out, arm->music_counters, 3);
   serializer_put_int_array(out, arm->music_frequencies, 3);
   serializer_put_byte_array(out, arm->waveform_sizes, 3);
   serializer_put_long(out, arm->audio_cycles);
   serializer_put_double(out, arm->fractional_clocks);
   serializer_put_long(out, arm->arm_cycles);

   return cart_arm_save(arm, out);
}

static bool load(cartridge_t *base, serializer_t *in)
{
   cart_cdf_t *cart = (cart_cdf_t*)base;
   cart_arm_t *arm  = &cart->arm;

   arm->bank_offset      = serializer_get_short(in);
   cart->mode            = serializer_get_byte(in);
   cart->jump_active     = serializer_get_byte(in);
   cart->operand_address = serializer_get_short(in);
   cart->jump_address    = serializer_get_short(in);
   serializer_get_byte_array(in, arm->ram.bytes, arm->ram_size);
   serializer_get_int_array(in, arm->music_counters, 3);
   serializer_get_int_array(in, arm->music_frequencies, 3);
   serializer_get_byte_array(in, arm->waveform_sizes, 3);
   arm->audio_cycles      = serializer_get_long(in);
   arm->fractional_clocks = serializer_get_double(in);
   arm->arm_cycles        = serializer_get_long(in);

   return cart_arm_load(arm, in);
}

static void save_carried(const cartridge_t *base, serializer_t *out)
{
   serializer_put_byte(out, ((const cart_cdf_t*)base)->jump_stream);
   cart_arm_save_carried(base, out);
}

static void load_carried(cartridge_t *base, serializer_t *in)
{
   ((cart_cdf_t*)base)->jump_stream = serializer_get_byte(in);
   cart_arm_load_carried(base, in);
}

const cartridge_ops_t cart_cdf_ops = {
   "CartridgeCDF", sizeof(cart_cdf_t), setup, cart_arm_free, cart_arm_install, reset,
   cart_arm_console_changed, peek, poke, save, load, cart_arm_bank_count, cart_arm_bank,
   cart_arm_get_bank, cart_arm_patch, cart_arm_image, cart_arm_ram, NULL, save_carried,
   load_carried, NULL, NULL,
   NULL
};
