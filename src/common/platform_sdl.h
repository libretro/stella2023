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

#ifndef PLATFORM_SDL_H
#define PLATFORM_SDL_H

#include <stddef.h>
#include <stdint.h>

#include <boolean.h>
#include <retro_common_api.h>

RETRO_BEGIN_DECLS

/* As "SDL 2.0.14" */
void platform_describe(char *text, size_t size);
/* After everything that uses SDL */
void platform_quit(void);

bool platform_can_open_url(void);
/* In the browser of the user */
bool platform_open_url(const char *url);

/* Microseconds, which only ever go forward, and which aren't the same in another
   run: for the dialogs, and to make names and seeds that differ. For the first
   call there may be no other thread. */
uint64_t platform_ticks(void);

RETRO_END_DECLS

#endif /* PLATFORM_SDL_H */
