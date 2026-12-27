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

  Without a bank, it is the one that the program starts in. Colons don't count,
  and a cheat may have several codes, with a plus, a comma, a semicolon or a space
  between them.
*/
typedef struct cheat
{
   unsigned index;            /* that of the frontend */
   int bank;                  /* or -1 if the code has none */
   uint16_t address;
   uint8_t value;
   uint8_t count;             /* of addresses, 0 for RAM */

   /* What is in the ROM now, and what was there */
   bool is_applied;
   uint16_t patched_bank;
   uint8_t saved[16];
} cheat_t;

typedef struct cheats
{
   console_t *console;        /* lent; NULL if there is none */
   cheat_t *cheats;
   size_t count;
   size_t capacity;
} cheats_t;

/* All zero has none. */
void cheats_free(cheats_t *cheats);

/* There is another console, with a ROM without any changes. NULL if there is no
   console any more. The cheats stay. */
void cheats_set_console(cheats_t *cheats, console_t *console);

/* Replaces what this index had. NULL is no cheat. False if there is a code that
   can't be used; the others still are. */
bool cheats_set(cheats_t *cheats, unsigned index, const char *codes);
void cheats_clear(cheats_t *cheats);

/* To be called before every frame */
void cheats_update(const cheats_t *cheats);

RETRO_END_DECLS

#endif /* CHEATS_H */
