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

#include "cart_bus.h"
#include "m6532.h"
#include "tia.h"

#define IMAGE_SIZE   (32 * 1024)

#define COMM_STREAM  0x10
#define JUMP_STREAM  0x11

#define NO_OVERDRIVE 0xff

#define STUFF_ON(cart)         (((cart)->mode & 0x0f) == 0)
#define DIGITAL_AUDIO_ON(cart) (((cart)->mode & 0xf0) == 0)

/* Pointers are PPPFF--- and increments ----IIFF, with F the fraction */
#define POINTER_SHIFT 20
#define POINTER_ONE   ((uint32_t)1 << POINTER_SHIFT)

#define POINTER(cart, stream) (&(cart)->arm.ram.bytes[(cart)->pointers + (stream) * 4])

static uint8_t read_stream(cart_bus_t *cart, unsigned stream)
{
   uint8_t *p             = POINTER(cart, stream);
   const uint32_t pointer = cart_arm_get32(p);
   const uint32_t next    = pointer + ((cart_bus_increment(cart, stream) & 0xffff) << 12);

   cart_arm_put32(p, next);
   return cart->arm.display[pointer >> POINTER_SHIFT];
}

static void write_stream(cart_bus_t *cart, unsigned stream, uint8_t value)
{
   uint8_t *p             = POINTER(cart, stream);
   const uint32_t pointer = cart_arm_get32(p);
   const uint32_t next    = pointer + POINTER_ONE;

   cart->arm.display[pointer >> POINTER_SHIFT] = value;
   cart_arm_put32(p, next);
}

/* The high byte comes first, and is moved up by the low one */
static void set_pointer(cart_bus_t *cart, unsigned stream, uint8_t value)
{
   uint8_t *p          = POINTER(cart, stream);
   const uint32_t next = ((cart_arm_get32(p) << 8) & 0xf0000000)
                       | ((uint32_t)value << POINTER_SHIFT);

   cart_arm_put32(p, next);
}

/* The same way, and the pointer starts at a whole byte again */
static void set_increment(cart_bus_t *cart, unsigned stream, uint8_t value)
{
   uint8_t *p             = &cart->arm.ram.bytes[cart->increments + stream * 4];
   uint8_t *q             = POINTER(cart, stream);
   const uint32_t next    = ((cart_arm_get32(p) << 8) | value) & 0xffff;
   const uint32_t pointer = cart_arm_get32(q) & ~(uint32_t)0xff000;

   cart_arm_put32(p, next);
   cart_arm_put32(q, pointer);
}

/* The first driver keeps the map that is being set in front of them. A byte
   is moved into it, or takes all of it. */
#define CURRENT_MAP(cart) ((cart)->arm.ram.bytes[(cart)->maps - 4])

static void set_map(cart_bus_t *cart, uint8_t value, bool fill)
{
   const unsigned which = CURRENT_MAP(cart);

   if (which < CART_BUS_NUM_MAPS)
   {
      uint8_t *p          = &cart->arm.ram.bytes[cart->maps + which * 4];
      const uint32_t next = fill ? value * (uint32_t)0x01010101
                                 : (cart_arm_get32(p) << 8) | value;

      cart_arm_put32(p, next);
   }
}

uint32_t cart_bus_waveform(const cart_bus_t *cart, unsigned voice)
{
   const uint32_t at = cart_arm_get32(&cart->arm.ram.bytes[cart->waveforms + voice * 4])
                     - 0x40000800;

   return at < 4096 ? at : 0;
}

static uint8_t amplitude(cart_bus_t *cart)
{
   unsigned i;
   uint32_t waveforms[3];
   cart_arm_t *arm = &cart->arm;

   cart_arm_update_music(arm);
   if (cart->type == CART_BUS3 && DIGITAL_AUDIO_ON(cart))
   {
      uint8_t value;
      const uint32_t count = arm->music_counters[0];
      const uint32_t at    = cart_bus_sample(cart) + (count >> 21);

      if (at < IMAGE_SIZE)
         value = arm->image[at];
      else if (at - 0x40000000 < CART_BUS_RAM_SIZE)
         value = arm->ram.bytes[at - 0x40000000];
      else
         value = 0;

      /* Two samples to a byte, the high one first */
      return (count >> 20) & 1 ? value & 0x0f : value >> 4;
   }

   for (i = 0; i < 3; i++)
      waveforms[i] = cart_bus_waveform(cart, i);
   return cart_arm_mix(arm, waveforms);
}

/* The last ones before $FFFC */
static void check_switch(cart_bus_t *cart, uint16_t address)
{
   const unsigned which = address - (0x0ffcu - cart->arm.bank_count);

   if (which < cart->arm.bank_count)
      cart_arm_bank(&cart->arm.base, (uint16_t)which, 0);
}

static uint8_t peek(cartridge_t *base, uint16_t address)
{
   uint8_t value;
   const uint8_t *rom;
   cart_bus_t *cart = (cart_bus_t*)base;

   if (plus_rom_is_valid(&base->plus_rom)
         && plus_rom_peek_hotspot(&base->plus_rom, address, &value))
      return value;

   if (!(address & 0x1000))
   {
      if (address & 0x0080)
         return m6532_peek(base->system->riot, address);
      if (!(address & 0x0200))
         return tia_peek(base->system->tia, address);
      return 0;
   }

   address &= CARTRIDGE_ROM_MASK;
   rom      = &cart->arm.program[cart->arm.bank_offset + address];
   value    = rom[0];

   /* Nothing changes when a cheat looks at the ROM */
   if (base->hotspots_locked)
      return value;

   /* Most of the program is nothing special */
   if (address >= 0x0020 && address < 0x0fc0 && value != 0x84 && value != 0x4c
         && !cart->sty_address && !cart->jump_active)
   {
      if (cart->type == CART_BUS3)
         cart->jump_address = 0;
      return value;
   }

   if (cart->type == CART_BUS3)
   {
      if (cart->jump_active && cart->jump_address == address)
      {
         uint8_t *p             = POINTER(cart, JUMP_STREAM);
         const uint32_t pointer = cart_arm_get32(p);
         const uint32_t next    = pointer + POINTER_ONE;

         cart->jump_active--;
         cart->jump_address++;
         cart_arm_put32(p, next);
         return cart->arm.display[pointer >> POINTER_SHIFT];
      }

      /* JMP $0000 */
      if (STUFF_ON(cart) && value == 0x4c && !rom[1] && !rom[2])
      {
         cart->jump_active  = 2;
         cart->jump_address = address + 1;
         return value;
      }
      cart->jump_address = 0;
   }

   if (STUFF_ON(cart) && cart->sty_address == address)
      cart->overdrive_address = value;
   cart->sty_address = 0;

   switch (cart->type)
   {
      case CART_BUS0:
         if (address < 0x10)
            value = read_stream(cart, address);
         else
            check_switch(cart, address);
         break;
      case CART_BUS3:
         if (address == 0x0fee)
            value = amplitude(cart);
         else if (address == 0x0fef)
            value = read_stream(cart, COMM_STREAM);
         else
            check_switch(cart, address);
         break;
      default:
         if (address < 0x10)
            return read_stream(cart, address);
         if (address < 0x20)
            return address == 0x18 ? amplitude(cart) : 0;
         check_switch(cart, address);
         break;
   }

   /* STY in the zero page */
   if (value == 0x84 && STUFF_ON(cart))
      cart->sty_address = address + 1;

   return value;
}

/* What is left of a byte that is written, when a stream pulls at the bus */
static uint8_t overdrive(cart_bus_t *cart, uint16_t address)
{
   uint8_t mask = 0xff;

   if (address == cart->overdrive_address && (address & 0x7f) < CART_BUS_NUM_MAPS)
   {
      /* The lowest digit is the stream, and goes to the back */
      uint8_t *p             = &cart->arm.ram.bytes[cart->maps + (address & 0x7f) * 4];
      const uint32_t streams = cart_arm_get32(p);
      const uint32_t next    = (streams >> 4) | (streams << 28);

      mask = read_stream(cart, streams & 0x0f);
      cart_arm_put32(p, next);
   }
   cart->overdrive_address = NO_OVERDRIVE;

   return mask;
}

static void poke_bus0(cart_bus_t *cart, uint16_t address, uint8_t value)
{
   if (address >= 0x10 && address < 0x14)
      write_stream(cart, address & 3, value);
   else if (address == 0x1b)
      cart_arm_call(&cart->arm, value);
   else if (address == 0x1c)
      cart->mode = value ? 0x0f : 0x00;
   else if (address == 0x1d)
   {
      if ((value & 0x7f) < CART_BUS_NUM_MAPS)
         CURRENT_MAP(cart) = value & 0x7f;
   }
   else if (address == 0x1e || address == 0x1f)
      set_map(cart, value, address == 0x1f);
   else if (address >= 0x20 && address < 0x30)
      set_pointer(cart, address & 0x0f, value);
   else if (address >= 0x30 && address < 0x40)
      set_increment(cart, address & 0x0f, value);
}

static void poke_bus1(cart_bus_t *cart, uint16_t address, uint8_t value)
{
   if (address >= 0x10 && address < 0x14)
      write_stream(cart, address & 3, value);
   else if (address >= 0x14 && address < 0x18)
      set_pointer(cart, address & 3, value);
   else if (address == 0x19)
      cart->mode = value ? 0x0f : 0x00;
   else if (address == 0x1a)
      cart_arm_call(&cart->arm, value);
}

static void poke_bus3(cart_bus_t *cart, uint16_t address, uint8_t value)
{
   switch (address)
   {
      case 0x0ff0:
         write_stream(cart, COMM_STREAM, value);
         break;
      case 0x0ff1:
         set_pointer(cart, COMM_STREAM, value);
         break;
      case 0x0ff2:
         cart->mode = value;
         break;
      case 0x0ff3:
         cart_arm_call(&cart->arm, value);
         break;
   }
}

static void poke(cartridge_t *base, uint16_t address, uint8_t value)
{
   cart_bus_t *cart = (cart_bus_t*)base;

   if (plus_rom_is_valid(&base->plus_rom)
         && plus_rom_poke_hotspot(&base->plus_rom, address, value))
      return;

   if (!(address & 0x1000))
   {
      value &= overdrive(cart, address);
      if (address & 0x0080)
         m6532_poke(base->system->riot, address, value);
      else if (!(address & 0x0200))
         tia_poke(base->system->tia, address, value);
      return;
   }

   address &= CARTRIDGE_ROM_MASK;
   check_switch(cart, address);
   switch (cart->type)
   {
      case CART_BUS0:
         poke_bus0(cart, address, value);
         break;
      case CART_BUS3:
         poke_bus3(cart, address, value);
         break;
      default:
         poke_bus1(cart, address, value);
         break;
   }
}

/* "BUS" is in a different place in each version of the driver */
static void find_driver(cart_bus_t *cart)
{
   unsigned at;

   for (at = 0; at < 3 * 1024; at += 4)
      if (cart_arm_get32(&cart->arm.image[at]) == 0x00535542)
         break;

   cart->pointers   = 0x06e0;
   cart->increments = 0x0720;
   cart->maps       = 0x0760;
   cart->waveforms  = 0x07f4;
   switch (at)
   {
      case 0x07f4:
         cart->type          = CART_BUS1;
         cart->arm.base.name = "CartridgeBUS1";
         break;
      case 0x0778:
         cart->type          = CART_BUS2;
         cart->arm.base.name = "CartridgeBUS2";
         break;
      case 0x0770:
         cart->type          = CART_BUS3;
         cart->arm.base.name = "CartridgeBUS3";
         cart->pointers      = 0x06d8;
         break;
      default:   /* $0BF8 */
         cart->type          = CART_BUS0;
         cart->arm.base.name = "CartridgeBUS0";
         cart->pointers      = 0x0ae0;
         cart->increments    = 0x0b20;
         cart->maps          = 0x0b64;
         break;
   }
}

#define DRIVER_SIZE(cart) ((cart)->type == CART_BUS0 ? 3 * 1024 : 2 * 1024)

static void initial_state(cart_bus_t *cart)
{
   memcpy(cart->arm.ram.bytes, cart->arm.image, DRIVER_SIZE(cart));

   /* No overdrive, and three voices */
   cart->mode              = 0xff;
   cart->overdrive_address = 0;
   cart->sty_address       = 0;
   cart->jump_address      = 0;
   cart->jump_active       = 0;
   cart_arm_initial_state(&cart->arm);
}

static bool setup(cartridge_t *base, const uint8_t *image, size_t size)
{
   uint32_t code;
   cart_bus_t *cart = (cart_bus_t*)base;
   cart_arm_t *arm  = &cart->arm;

   if (!cart_arm_set_image(arm, image, size < IMAGE_SIZE ? size : IMAGE_SIZE, 0, IMAGE_SIZE))
      return false;
   arm->shown_size = IMAGE_SIZE;

   find_driver(cart);
   arm->ram_size = CART_BUS_RAM_SIZE;
   arm->window   = 0x40;
   arm->display  = arm->ram.bytes + DRIVER_SIZE(cart);
   if (cart->type == CART_BUS0)
   {
      code            = 0x0c00;
      arm->program    = arm->image + 0x0c00;
      arm->bank_count = 6;
   }
   else  /* the driver is followed by 2K for the ARM */
   {
      code            = 0x0800;
      arm->program    = arm->image + 0x1000;
      arm->bank_count = 7;
   }

   if (!cart_arm_start(arm, IMAGE_SIZE, code, code + 8, 0x40001ffc, THUMB_CONFIGURE_BUS))
      return false;

   initial_state(cart);
   return true;
}

static void install(cartridge_t *base)
{
   system_t *system = base->system;

   /* All that goes to the TIA and the RIOT comes by here */
   system_install_tia(system, &base->device);
   system_install_riot(system, &base->device);
   cart_arm_install(base);
}

static void reset(cartridge_t *base)
{
   cart_bus_t *cart = (cart_bus_t*)base;

   cartridge_initialize_ram(base, cart->arm.display, CART_BUS_RAM_SIZE - DRIVER_SIZE(cart), 0);
   initial_state(cart);
   /* The first driver starts with the display data that follows the program */
   if (cart->type == CART_BUS0)
      memcpy(cart->arm.display, cart->arm.program + 6 * 4096, 4096);
   cart_arm_reset(&cart->arm, cart->arm.bank_count - 1);
}

static bool save(const cartridge_t *base, serializer_t *out)
{
   const cart_bus_t *cart = (const cart_bus_t*)base;
   const cart_arm_t *arm  = &cart->arm;

   serializer_put_short(out, arm->bank_offset);
   serializer_put_byte_array(out, arm->ram.bytes, arm->ram_size);
   serializer_put_short(out, cart->overdrive_address);
   serializer_put_short(out, cart->sty_address);
   serializer_put_short(out, cart->jump_address);
   serializer_put_long(out, arm->audio_cycles);
   serializer_put_double(out, arm->fractional_clocks);
   serializer_put_long(out, arm->arm_cycles);
   serializer_put_int_array(out, arm->music_counters, 3);
   serializer_put_int_array(out, arm->music_frequencies, 3);
   serializer_put_byte_array(out, arm->waveform_sizes, 3);
   serializer_put_byte(out, cart->mode);
   serializer_put_byte(out, cart->jump_active);

   return cart_arm_save(arm, out);
}

static bool load(cartridge_t *base, serializer_t *in)
{
   cart_bus_t *cart = (cart_bus_t*)base;
   cart_arm_t *arm  = &cart->arm;

   arm->bank_offset = serializer_get_short(in);
   serializer_get_byte_array(in, arm->ram.bytes, arm->ram_size);
   cart->overdrive_address = serializer_get_short(in);
   cart->sty_address       = serializer_get_short(in);
   cart->jump_address      = serializer_get_short(in);
   arm->audio_cycles       = serializer_get_long(in);
   arm->fractional_clocks  = serializer_get_double(in);
   arm->arm_cycles         = serializer_get_long(in);
   serializer_get_int_array(in, arm->music_counters, 3);
   serializer_get_int_array(in, arm->music_frequencies, 3);
   serializer_get_byte_array(in, arm->waveform_sizes, 3);
   cart->mode        = serializer_get_byte(in);
   cart->jump_active = serializer_get_byte(in);

   return cart_arm_load(arm, in);
}

const cartridge_ops_t cart_bus_ops = {
   "CartridgeBUS", sizeof(cart_bus_t), setup, cart_arm_free, install, reset,
   cart_arm_console_changed, peek, poke, save, load, cart_arm_bank_count, cart_arm_bank,
   cart_arm_get_bank, cart_arm_patch, cart_arm_image, cart_arm_save_carried,
   cart_arm_load_carried, NULL, NULL, cart_arm_ram
};
