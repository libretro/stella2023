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

#include "file_lend.h"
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
   char *c;

   if (!parse_code(&cheat, code)
         || !grow((void**)&cheats->cheats, &cheats->capacity, cheats->count, sizeof(cheat)))
      return false;
   if (!*name)
      name = code;
   if (!(cheat.name = copy_text(name, strlen(name))))
      return false;
   /* These have a meaning in the file. */
   for (c = cheat.name; *c; c++)
      if (*c == ':' || *c == ',' || *c == '"')
         *c = ' ';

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

/* ---------------------------------------------------------------------- */
/* The file                                                               */
/* ---------------------------------------------------------------------- */

/* Where it is, or has to be */
static bool find_game(const cheats_t *cheats, const char *md5, size_t *index)
{
   size_t first = 0;
   size_t last  = cheats->num_games;

   while (first < last)
   {
      size_t middle = (first + last) / 2;
      int order     = strcmp(cheats->games[middle].md5, md5);

      if (!order)
      {
         *index = middle;
         return true;
      }
      if (order < 0)
         first = middle + 1;
      else
         last = middle;
   }
   *index = first;
   return false;
}

static void add_game(cheats_t *cheats, size_t index, const char *md5, size_t md5_length,
      const char *text, size_t length)
{
   cheat_game_t game;

   if (!grow((void**)&cheats->games, &cheats->games_capacity, cheats->num_games, sizeof(game))
         || !(game.md5 = (char*)malloc(md5_length + length + 2)))
      return;
   game.cheats = game.md5 + md5_length + 1;
   memcpy(game.md5, md5, md5_length);
   game.md5[md5_length] = '\0';
   memcpy(game.cheats, text, length);
   game.cheats[length] = '\0';

   memmove(&cheats->games[index + 1], &cheats->games[index],
         (cheats->num_games - index) * sizeof(game));
   cheats->games[index] = game;
   cheats->num_games++;
}

static void remove_game(cheats_t *cheats, size_t index)
{
   free(cheats->games[index].md5);
   cheats->num_games--;
   memmove(&cheats->games[index], &cheats->games[index + 1],
         (cheats->num_games - index) * sizeof(*cheats->games));
}

void cheats_free(cheats_t *cheats)
{
   remove_all(cheats);
   while (cheats->num_games)
      free(cheats->games[--cheats->num_games].md5);
   free(cheats->cheats);
   free(cheats->games);
   memset(cheats, 0, sizeof(*cheats));
}

void cheats_read_file(cheats_t *cheats, const char *path)
{
   struct file_lend file;
   const char *line;
   const char *end;

   if (!file_lend_open(&file, path))
      return;
   line = (const char*)file.data;
   end  = line + file.size;
   while (line < end)
   {
      const char *next = (const char*)memchr(line, '\n', (size_t)(end - line));
      const char *quotes[4];
      int count = 0;

      if (!next)
         next = end;
      if (next > line && *line != '\r')
      {
         for (; line < next && count < 4; line++)
            if (*line == '"')
               quotes[count++] = line;
         if (count < 4)
            break;
         else
         {
            size_t length = (size_t)(quotes[1] - quotes[0] - 1);
            char md5[64];
            size_t index;

            if (length < sizeof(md5))
            {
               memcpy(md5, quotes[0] + 1, length);
               md5[length] = '\0';
               if (!find_game(cheats, md5, &index))
                  add_game(cheats, index, md5, length, quotes[2] + 1,
                        (size_t)(quotes[3] - quotes[2] - 1));
            }
         }
      }
      line = next + 1;
   }
   file_lend_close(&file);
}

void cheats_write_file(const cheats_t *cheats, const char *path)
{
   intfstream_t *out;
   size_t i;

   if (!cheats->is_changed || !(out = file_create(path)))
      return;
   for (i = 0; i < cheats->num_games; i++)
   {
      const cheat_game_t *game = &cheats->games[i];

      intfstream_write(out, "\"", 1);
      intfstream_write(out, game->md5, strlen(game->md5));
      intfstream_write(out, "\" \"", 3);
      intfstream_write(out, game->cheats, strlen(game->cheats));
      intfstream_write(out, "\"\n", 2);
   }
   intfstream_close(out);
   free(out);
}

/* Adds what a line of the file has. */
static void add_text(cheats_t *cheats, const char *text)
{
   while (*text)
   {
      size_t length = strcspn(text, ",");
      char *cheat   = copy_text(text, length);

      if (cheat)
      {
         char *parts[3];
         int count = 0;
         char *part;

         for (part = cheat; *part && count < 3;)
         {
            size_t end = strcspn(part, ":");
            bool more  = part[end] != '\0';

            part[end] = '\0';
            if (end)
               parts[count++] = part;
            part += end + (more ? 1 : 0);
         }
         /* More than these make no sense. */
         if (count && !*part)
            cheats_add(cheats, parts[0], parts[count > 1 ? 1 : 0],
                  count < 3 || !strcmp(parts[2], "1"), -1);
         free(cheat);
      }
      text += length + (text[length] ? 1 : 0);
   }
}

void cheats_open(cheats_t *cheats, console_t *console, const char *md5, const char *more)
{
   size_t index;

   remove_all(cheats);
   cheats->console = console;
   if (find_game(cheats, md5, &index))
      add_text(cheats, cheats->games[index].cheats);
   add_text(cheats, more);
}

void cheats_close(cheats_t *cheats, const char *md5)
{
   size_t length = 0;
   const char *old;
   char *text;
   size_t index;
   bool is_known;
   size_t i;

   if (!cheats->console)
      return;
   for (i = 0; i < cheats->count; i++)
      length += strlen(cheats->cheats[i].name) + sizeof(cheats->cheats[i].code) + 4;
   if ((text = (char*)malloc(length + 1)))
   {
      char *end = text;

      *end = '\0';
      for (i = 0; i < cheats->count; i++)
      {
         const cheat_t *cheat = &cheats->cheats[i];

         if (i)
            *end++ = ',';
         strcpy(end, cheat->name);
         strcat(end, ":");
         strcat(end, cheat->code);
         strcat(end, cheat->is_enabled ? ":1" : ":0");
         end += strlen(end);
      }

      is_known = find_game(cheats, md5, &index);
      old      = is_known ? cheats->games[index].cheats : "";
      if (strcmp(old, text) != 0)
      {
         if (is_known)
            remove_game(cheats, index);
         if (*text)
            add_game(cheats, index, md5, strlen(md5), text, strlen(text));
         cheats->is_changed = true;
      }
      free(text);
   }
   remove_all(cheats);
   cheats->console = NULL;
}
