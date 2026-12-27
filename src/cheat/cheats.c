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

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

#include "machine.h"
#include "system.h"
#include "cheats.h"

static char *copy_text(const char *text, size_t length)
{
   char *copy = (char*)malloc(length + 1);

   if (copy)
   {
      memcpy(copy, text, length);
      copy[length] = '\0';
   }
   return copy;
}

/* Makes room for one more. */
static bool grow(void **items, size_t *capacity, size_t count, size_t size)
{
   size_t wanted = *capacity ? *capacity * 2 : 16;
   void *larger;

   if (count < *capacity)
      return true;
   if (!(larger = realloc(*items, wanted * size)))
      return false;
   *items    = larger;
   *capacity = wanted;
   return true;
}

/* ---------------------------------------------------------------------- */
/* What they do                                                           */
/* ---------------------------------------------------------------------- */

static unsigned from_hex(const char *digits, int count)
{
   unsigned number = 0;

   for (; count--; digits++)
      number = number * 16 + (unsigned)(isdigit((unsigned char)*digits) ? *digits - '0'
            : toupper((unsigned char)*digits) - 'A' + 10);
   return number;
}

bool cheat_is_valid(const char *code)
{
   size_t length = 0;

   for (; code[length]; length++)
      if (!isxdigit((unsigned char)code[length]))
         return false;
   return length == 4 || (length >= 6 && length <= 8);
}

static bool parse_code(cheat_t *cheat, const char *code)
{
   size_t length = strlen(code);

   memset(cheat, 0, sizeof(*cheat));
   if (!cheat_is_valid(code))
      return false;
   /* The bank may be a single digit. */
   if (length == 7)
      cheat->code[0] = '0';
   strcat(cheat->code, code);
   code = cheat->code;

   if (length == 4)
   {
      cheat->type    = CHEAT_RAM;
      cheat->address = (uint16_t)from_hex(code, 2);
      cheat->value   = (uint8_t)from_hex(code + 2, 2);
      return true;
   }
   cheat->type = CHEAT_ROM;
   if (length > 6)
   {
      cheat->type = CHEAT_BANK_ROM;
      cheat->bank = (uint8_t)from_hex(code, 2);
      code       += 2;
   }
   cheat->address = (uint16_t)(0xf000 + from_hex(code, 3));
   cheat->value   = (uint8_t)from_hex(code + 3, 2);
   cheat->count   = (uint8_t)(from_hex(code + 5, 1) + 1);
   return true;
}

static void poke_ram(const cheats_t *cheats, const cheat_t *cheat)
{
   system_poke(&cheats->console->machine->system, cheat->address, cheat->value,
         SYSTEM_ACCESS_NONE);
}

/* Puts the value into the ROM, or what was there before. */
static void patch_rom(const cheats_t *cheats, cheat_t *cheat, bool enable)
{
   cartridge_t *cart = cheats->console->config.cart;
   uint16_t bank     = 0;
   bool was_locked   = cart->hotspots_locked;
   int i;

   if (cheat->type == CHEAT_BANK_ROM)
   {
      bank = cart->ops->get_bank(cart, cheat->address);
      cart->ops->bank(cart, cheat->bank, 0);
   }
   if (enable)
   {
      /* To look at an address must not switch the bank. */
      cart->hotspots_locked = true;
      for (i = 0; i < cheat->count; i++)
         cheat->saved[i] = cart->ops->peek(cart, (uint16_t)(cheat->address + i));
      cart->hotspots_locked = was_locked;
   }
   for (i = 0; i < cheat->count; i++)
      cart->ops->patch(cart, (uint16_t)(cheat->address + i),
            enable ? cheat->value : cheat->saved[i]);
   if (cheat->type == CHEAT_BANK_ROM)
      cart->ops->bank(cart, bank, 0);
}

static void enable_cheat(const cheats_t *cheats, cheat_t *cheat, bool enable)
{
   if (cheat->is_enabled == enable)
      return;
   cheat->is_enabled = enable;
   if (cheat->type != CHEAT_RAM && cheats->console)
      patch_rom(cheats, cheat, enable);
}

void cheats_update(const cheats_t *cheats)
{
   size_t i;

   if (!cheats->console)
      return;
   for (i = 0; i < cheats->count; i++)
      if (cheats->cheats[i].is_enabled && cheats->cheats[i].type == CHEAT_RAM)
         poke_ram(cheats, &cheats->cheats[i]);
}

/* ---------------------------------------------------------------------- */
/* The list                                                               */
/* ---------------------------------------------------------------------- */

void cheats_remove(cheats_t *cheats, size_t index)
{
   if (index >= cheats->count)
      return;
   enable_cheat(cheats, &cheats->cheats[index], false);
   free(cheats->cheats[index].name);
   cheats->count--;
   memmove(&cheats->cheats[index], &cheats->cheats[index + 1],
         (cheats->count - index) * sizeof(*cheats->cheats));
}

static void remove_all(cheats_t *cheats)
{
   while (cheats->count)
      free(cheats->cheats[--cheats->count].name);
}

bool cheats_add(cheats_t *cheats, const char *name, const char *code, bool enable, int index)
{
   size_t position;
   cheat_t cheat;
   size_t i;

   if (!parse_code(&cheat, code)
         || !grow((void**)&cheats->cheats, &cheats->capacity, cheats->count, sizeof(cheat)))
      return false;
   if (!*name)
      name = code;
   if (!(cheat.name = copy_text(name, strlen(name))))
      return false;
   position = index < 0 ? cheats->count : (size_t)index;
   if (index >= 0)
      cheats_remove(cheats, position);
   for (i = cheats->count; i--;)
      if (!strcmp(cheats->cheats[i].name, cheat.name)
            || !strcmp(cheats->cheats[i].code, cheat.code))
      {
         cheats_remove(cheats, i);
         if (i < position)
            position--;
      }

   if (position > cheats->count)
      position = cheats->count;
   memmove(&cheats->cheats[position + 1], &cheats->cheats[position],
         (cheats->count - position) * sizeof(cheat));
   cheats->cheats[position] = cheat;
   cheats->count++;
   enable_cheat(cheats, &cheats->cheats[position], enable);
   return true;
}

void cheats_enable(cheats_t *cheats, size_t index, bool enable)
{
   if (index < cheats->count)
      enable_cheat(cheats, &cheats->cheats[index], enable);
}

void cheats_use_once(cheats_t *cheats, const char *code)
{
   cheat_t cheat;

   if (!cheats->console || !parse_code(&cheat, code))
      return;
   if (cheat.type == CHEAT_RAM)
      poke_ram(cheats, &cheat);
   else
      enable_cheat(cheats, &cheat, true);
}

void cheats_free(cheats_t *cheats)
{
   remove_all(cheats);
   free(cheats->cheats);
   memset(cheats, 0, sizeof(*cheats));
}

void cheats_open(cheats_t *cheats, console_t *console)
{
   remove_all(cheats);
   cheats->console = console;
}

void cheats_close(cheats_t *cheats)
{
   remove_all(cheats);
   cheats->console = NULL;
}
