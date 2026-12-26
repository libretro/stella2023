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

#ifndef CHEATS_H
#define CHEATS_H

#include <stddef.h>
#include <stdint.h>

#include <boolean.h>
#include <retro_common_api.h>

#include "console.h"

RETRO_BEGIN_DECLS

/**
  Cheats, by their codes, which are hexadecimal digits:

    aavv        RAM at aa is vv, set anew for every frame
    aaavvc      ROM at aaa, and at c more addresses, is vv (from the Cheetah)
    [b]baaavvc  the same for bank bb

  Those of all ROMs are kept in one text file, with a line for each ROM:

    "<MD5>" "<name>:<code>:<1 if enabled>,<...>"
*/

enum cheat_type
{
   CHEAT_RAM,
   CHEAT_ROM,
   CHEAT_BANK_ROM
};

typedef struct cheat
{
   char *name;
   char code[9];
   uint8_t type;
   uint8_t value;
   uint8_t count;
   uint8_t bank;
   uint16_t address;
   bool is_enabled;
   uint8_t saved[16];         /* what was in the ROM */
} cheat_t;

typedef struct cheat_game
{
   char *md5;
   char *cheats;              /* in the same memory */
} cheat_game_t;

typedef struct cheats
{
   console_t *console;        /* lent; NULL if there is none */
   cheat_t *cheats;
   size_t count;
   size_t capacity;

   cheat_game_t *games;       /* by their MD5 */
   size_t num_games;
   size_t games_capacity;
   bool is_changed;
} cheats_t;

/* All zero has none. */
void cheats_free(cheats_t *cheats);

/* The file with those of all ROMs. It is only written if there is a change. */
void cheats_read_file(cheats_t *cheats, const char *path);
void cheats_write_file(const cheats_t *cheats, const char *path);

/* There is another console, with the cheats for its ROM. 'more' are further ones,
   as in the file. */
void cheats_open(cheats_t *cheats, console_t *console, const char *md5, const char *more);
/* Keep the cheats, for the file as well, and forget the console. */
void cheats_close(cheats_t *cheats, const char *md5);

bool cheat_is_valid(const char *code);
/* An older one with the same name or code is replaced, and so is the one at
   'index' if that isn't -1. False if it can't be used. */
bool cheats_add(cheats_t *cheats, const char *name, const char *code, bool enable, int index);
void cheats_remove(cheats_t *cheats, size_t index);
void cheats_enable(cheats_t *cheats, size_t index, bool enable);
/* Use it just once. */
void cheats_use_once(cheats_t *cheats, const char *code);

/* To be called for every frame */
void cheats_update(const cheats_t *cheats);

RETRO_END_DECLS

#endif /* CHEATS_H */
