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

#ifndef GUI_ICONS_H
#define GUI_ICONS_H

#include <stdint.h>

#include <retro_common_api.h>

RETRO_BEGIN_DECLS

typedef struct icon
{
   const uint32_t *bitmap;    /* a number for each line; lent */
   int w;
   int h;
} icon_t;

/* The small ones are for lines of less than 26 pixels. */
extern const icon_t icon_settings_small;
extern const icon_t icon_up_small;
extern const icon_t icon_prev_small;
extern const icon_t icon_next_small;
extern const icon_t icon_home_small;
extern const icon_t icon_reload_small;
extern const icon_t icon_subdirs_small_off;
extern const icon_t icon_subdirs_small_on;
extern const icon_t icon_random_small;
extern const icon_t icon_help_small;
extern const icon_t icon_settings_large;
extern const icon_t icon_up_large;
extern const icon_t icon_prev_large;
extern const icon_t icon_next_large;
extern const icon_t icon_home_large;
extern const icon_t icon_reload_large;
extern const icon_t icon_subdirs_large_off;
extern const icon_t icon_subdirs_large_on;
extern const icon_t icon_random_large;
extern const icon_t icon_help_large;

RETRO_END_DECLS

#endif /* GUI_ICONS_H */
