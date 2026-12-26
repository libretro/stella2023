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

#include "ui_palette.h"

static const uint32_t palettes[][UI_NUM_OWN_COLORS] = {
   {  /* standard */
      0x686868, 0x000000, 0xa38c61, 0xdccfa5, 0x404040,            /* base */
      0x000000, 0xac3410, 0x9f0000, 0xf0f0cf, 0xac3410,            /* text */
      0xc9af7c, 0xf0f0cf, 0xd55941, 0xc80000,                      /* UI */
      0xac3410, 0xd55941, 0x686868, 0xdccfa5, 0xf0f0cf, 0xf0f0cf,  /* buttons */
      0xac3410,                                                    /* checkbox */
      0xac3410, 0xd55941,                                          /* scrollbar */
      0xc80000, 0xffff80, 0xc8c8ff, 0xc80000,                      /* debugger */
      0xac3410, 0xd55941, 0xdccfa5, 0xf0f0cf, 0xa38c61,            /* slider */
      0xffffff, 0xac3410, 0xf0f0cf                                 /* other */
   },
   {  /* classic */
      0x686868, 0x000000, 0x404040, 0x404040, 0x404040,            /* base */
      0x20a020, 0x00ff00, 0xc80000, 0x000000, 0x00ff00,            /* text */
      0x000000, 0x000000, 0x00ff00, 0xc80000,                      /* UI */
      0x000000, 0x000000, 0x686868, 0x00ff00, 0x20a020, 0x00ff00,  /* buttons */
      0x20a020,                                                    /* checkbox */
      0x20a020, 0x00ff00,                                          /* scrollbar */
      0xc80000, 0x00ff00, 0xc8c8ff, 0xc80000,                      /* debugger */
      0x20a020, 0x00ff00, 0x404040, 0x686868, 0x404040,            /* slider */
      0x00ff00, 0x20a020, 0x000000                                 /* other */
   },
   {  /* light */
      0x808080, 0x000000, 0xc0c0c0, 0xe1e1e1, 0x333333,            /* base */
      0x000000, 0xBDDEF9, 0x0078d7, 0x000000, 0x005aa1,            /* text */
      0xf0f0f0, 0xffffff, 0x0078d7, 0x0f0f0f,                      /* UI */
      0xe1e1e1, 0xe5f1fb, 0x808080, 0x0078d7, 0x000000, 0x000000,  /* buttons */
      0x333333,                                                    /* checkbox */
      0xc0c0c0, 0x808080,                                          /* scrollbar */
      0xffc0c0, 0x000000, 0xe00000, 0xc00000,                      /* debugger */
      0x333333, 0x0078d7, 0xc0c0c0, 0xffffff, 0xc0c0c0,            /* slider */
      0xffffff, 0x333333, 0xf0f0f0                                 /* other */
   },
   {  /* dark */
      0x646464, 0xc0c0c0, 0x3c3c3c, 0x282828, 0x989898,            /* base */
      0xc0c0c0, 0x1567a5, 0x0064b7, 0xc0c0c0, 0x1d92e0,            /* text */
      0x202020, 0x000000, 0x0059a3, 0xb0b0b0,                      /* UI */
      0x282828, 0x00467f, 0x646464, 0x0059a3, 0xc0c0c0, 0xc0c0c0,  /* buttons */
      0x989898,                                                    /* checkbox */
      0x3c3c3c, 0x646464,                                          /* scrollbar */
      0x7f2020, 0xc0c0c0, 0xe00000, 0xc00000,                      /* debugger */
      0x989898, 0x0059a3, 0x3c3c3c, 0x000000, 0x3c3c3c,            /* slider */
      0x000000, 0x404040, 0xc0c0c0                                 /* other */
   }
};

const uint32_t *ui_palette_get(const char *name)
{
   return palettes[!strcmp(name, "classic") ? 1 : !strcmp(name, "light") ? 2 :
      !strcmp(name, "dark") ? 3 : 0];
}
