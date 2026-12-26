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
#include <string.h>
#include <time.h>

#include <SDL.h>

#include <compat/strl.h>
#include <features/features_cpu.h>

#include "logger.h"
#include "platform_sdl.h"

void platform_describe(char *text, size_t size)
{
   SDL_version version;
   char all[48];

   SDL_GetVersion(&version);
   sprintf(all, "SDL %d.%d.%d", version.major, version.minor, version.patch);
   strlcpy(text, all, size);
}

void platform_quit(void)
{
   SDL_Quit();
}

bool platform_can_open_url(void)
{
   return SDL_VERSION_ATLEAST(2, 0, 14);
}

bool platform_open_url(const char *url)
{
#if SDL_VERSION_ATLEAST(2, 0, 14)
   return SDL_OpenURL(url) == 0;
#else
   (void)url;
   logger_error("OpenURL requires at least SDL 2.0.14");
   return false;
#endif
}

uint64_t platform_ticks(void)
{
   /* The date is only asked for once, so nothing happens if it is changed. */
   static uint64_t start;
   uint64_t now = (uint64_t)cpu_features_get_time_usec();

   if (!start)
      start = (uint64_t)time(NULL) * 1000000 - now;
   return start + now;
}
