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

#include <stdlib.h>
#include <string.h>

#include "cheats.h"
#include "logger.h"
#include "machine.h"

/* ---------------------------------------------------------------------- */
/* Codes                                                                  */
/* ---------------------------------------------------------------------- */

#define is_separator(c) ((c) == '+' || (c) == ',' || (c) == ';' || (c) == ' ' || \
      (c) == '\t' || (c) == '\r' || (c) == '\n')

static int hex_digit(char c)
{
   if (c >= '0' && c <= '9')
      return c - '0';
   if (c >= 'a' && c <= 'f')
      return c - 'a' + 10;
   return c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
}

/* Reads up to the end of the code. False if it isn't one. */
static bool parse_code(cheat_t *cheat, const char **text)
{
   uint32_t number = 0;
   int length      = 0;
   bool is_valid   = true;
   const char *c   = *text;

   for (; *c && !is_separator(*c); c++)
   {
      const int digit = hex_digit(*c);

      if (*c == ':')
         continue;
      if (digit < 0)
         is_valid = false;
      number = (number << 4) | (uint32_t)(digit & 0x0f);
      length++;
   }
   *text = c;

   memset(cheat, 0, sizeof(*cheat));
   cheat->bank = -1;
   if (length == 4)
   {
      cheat->address = (uint16_t)(number >> 8);
      cheat->value   = (uint8_t)number;
      return is_valid;
   }
   if (length > 6)
      cheat->bank = (int)(number >> 24);
   cheat->address = (uint16_t)((number >> 12) & CARTRIDGE_ROM_MASK);
   cheat->value   = (uint8_t)(number >> 4);
   cheat->count   = (uint8_t)((number & 0x0f) + 1);
   return is_valid && length >= 6 && length <= 8;
}

/* ---------------------------------------------------------------------- */
/* What they do                                                           */
/* ---------------------------------------------------------------------- */

/* The addresses of a cheat, which don't leave the segment that is at 'base' */
#define address_of(cart, cheat, base, i) \
   ((uint16_t)((base) | (((cheat)->address + (i)) & ((cart)->segment_size - 1))))

/* Makes a bank visible, and answers where. Some are always at their own address,
   and can't be anywhere else; the others get to the first segment. 0 if there is
   no way. */
static uint16_t show_bank(cartridge_t *cart, const cheat_t *cheat, uint16_t bank)
{
   const uint16_t base = (uint16_t)(0xf000 | (cheat->address & ~(cart->segment_size - 1)));

   if (cart->ops->get_bank(cart, base) == bank)
      return base;
   return cart->ops->bank(cart, bank, 0) ? 0xf000 : 0;
}

/* As the CPU reads it, but nothing is switched by that */
static uint8_t look_at(cartridge_t *cart, uint16_t address)
{
   uint8_t value;
   const uint8_t *page = system_get_page_access(cart->system, address)->direct_peek_base;

   if (page)
      return page[address & SYSTEM_PAGE_MASK];

   cart->hotspots_locked = true;
   value                 = cart->ops->peek(cart, address);
   cart->hotspots_locked = false;
   return value;
}

static bool apply(const cheats_t *cheats, cheat_t *cheat)
{
   int i;
   uint16_t base;
   uint16_t current;
   bool ok                    = true;
   cartridge_t *cart          = cheats->console->config.cart;
   const cartridge_ops_t *ops = cart->ops;
   const int bank             = cheat->bank >= 0 ? cheat->bank :
      cart->segment_size < CARTRIDGE_ROM_OFFSET ?
      ops->get_bank(cart, (uint16_t)(0xf000 | cheat->address)) : cart->start_bank;

   if (bank >= ops->bank_count(cart))
      return false;

   current = ops->get_bank(cart, 0xf000);
   if (!(base = show_bank(cart, cheat, (uint16_t)bank)))
      return false;

   for (i = 0; i < cheat->count; i++)
      cheat->saved[i] = look_at(cart, address_of(cart, cheat, base, i));

   cheat->patched_bank = (uint16_t)bank;
   cheat->is_applied   = true;
   for (i = 0; i < cheat->count; i++)
      if (!ops->patch(cart, address_of(cart, cheat, base, i), cheat->value))
         ok = false;

   ops->bank(cart, current, 0);
   return ok;
}

static void undo(const cheats_t *cheats, cheat_t *cheat)
{
   int i;
   uint16_t base;
   uint16_t current;
   cartridge_t *cart          = cheats->console->config.cart;
   const cartridge_ops_t *ops = cart->ops;

   if (!cheat->is_applied)
      return;
   cheat->is_applied = false;

   current = ops->get_bank(cart, 0xf000);
   base    = show_bank(cart, cheat, cheat->patched_bank);
   for (i = 0; i < cheat->count; i++)
      ops->patch(cart, address_of(cart, cheat, base, i), cheat->saved[i]);
   ops->bank(cart, current, 0);
}

static bool apply_all(const cheats_t *cheats)
{
   size_t i;
   bool ok = true;

   for (i = 0; i < cheats->count && cheats->console; i++)
      if (cheats->cheats[i].count && !apply(cheats, &cheats->cheats[i]))
         ok = false;
   if (!ok)
      logger_error("A cheat can't be used with this cartridge.");
   return ok;
}

/* The last one first, as several of them may change the same address */
static void undo_all(const cheats_t *cheats)
{
   size_t i;

   for (i = cheats->count; i-- && cheats->console;)
      undo(cheats, &cheats->cheats[i]);
}

void cheats_update(const cheats_t *cheats)
{
   size_t i;

   for (i = 0; i < cheats->count; i++)
      if (!cheats->cheats[i].count)
         system_poke(&cheats->console->machine->system, cheats->cheats[i].address,
               cheats->cheats[i].value);
}

/* ---------------------------------------------------------------------- */
/* The list                                                               */
/* ---------------------------------------------------------------------- */

static bool add(cheats_t *cheats, const cheat_t *cheat)
{
   if (cheats->count == cheats->capacity)
   {
      const size_t capacity = cheats->capacity ? cheats->capacity * 2 : 16;
      cheat_t *list         = (cheat_t*)realloc(cheats->cheats, capacity * sizeof(*list));

      if (!list)
         return false;
      cheats->cheats   = list;
      cheats->capacity = capacity;
   }
   cheats->cheats[cheats->count++] = *cheat;
   return true;
}

bool cheats_set(cheats_t *cheats, unsigned index, const char *codes)
{
   size_t i;
   size_t kept = 0;
   bool ok     = true;

   undo_all(cheats);
   for (i = 0; i < cheats->count; i++)
      if (cheats->cheats[i].index != index)
         cheats->cheats[kept++] = cheats->cheats[i];
   cheats->count = kept;

   while (codes && *codes)
   {
      cheat_t cheat;

      if (is_separator(*codes))
      {
         codes++;
         continue;
      }
      if (!parse_code(&cheat, &codes))
      {
         logger_error("A cheat has a code that isn't known.");
         ok = false;
         continue;
      }
      cheat.index = index;
      if (!add(cheats, &cheat))
         ok = false;
   }
   return apply_all(cheats) && ok;
}

void cheats_clear(cheats_t *cheats)
{
   undo_all(cheats);
   cheats->count = 0;
}

void cheats_set_console(cheats_t *cheats, console_t *console)
{
   size_t i;

   for (i = 0; i < cheats->count; i++)
      cheats->cheats[i].is_applied = false;
   cheats->console = console;
   apply_all(cheats);
}

void cheats_free(cheats_t *cheats)
{
   free(cheats->cheats);
   memset(cheats, 0, sizeof(*cheats));
}
