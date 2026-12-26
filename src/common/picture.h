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

#ifndef PICTURE_H
#define PICTURE_H

#include <stdint.h>

#include <boolean.h>
#include <retro_common_api.h>

#include "ntsc_filter.h"

RETRO_BEGIN_DECLS

/* The most pixels of a row, with the filter, and of all rows */
#define PICTURE_MAX_WIDTH  NTSC_FILTER_WIDTH(160)
#define PICTURE_MAX_HEIGHT 320

/* The settings of the phosphor effect */
#define PHOSPHOR_SETTING_MODE  "tv.phosphor"
#define PHOSPHOR_SETTING_BLEND "tv.phosblend"
#define PHOSPHOR_BY_ROM        "byrom"
#define PHOSPHOR_ALWAYS        "always"
#define PHOSPHOR_AUTO_ON       "autoon"
#define PHOSPHOR_AUTO          "auto"

/**
  Turns the colors that the TIA puts out into pixels, the way a TV would.
*/
typedef struct picture
{
   uint32_t palette[256];
   /* The last picture, without any space between the rows. There from the
      first time on that it has to afterglow. */
   uint32_t *previous;
   int blend;           /* percent that are left after a frame */
   bool phosphor;       /* it afterglows */
   bool filtered;       /* with 'ntsc' */
   ntsc_filter_t ntsc;
} picture_t;

void picture_init(picture_t *picture);
void picture_free(picture_t *picture);

/* 'screen' are the same colors in the format of the pixels, if that isn't
   0x00RRGGBB too */
void picture_set_palette(picture_t *picture, const uint32_t *colors, const uint32_t *screen);

/* Both forget the last picture. 'blend' is -1 for no change of it. The last one
   returns false if there wasn't anything to do. */
void picture_enable_filter(picture_t *picture, bool enable);
bool picture_enable_phosphor(picture_t *picture, bool enable, int blend);

#define picture_width(picture, width) \
   ((picture)->filtered ? NTSC_FILTER_WIDTH(width) : (width))

/* 'width' is even, and 'pitch' in pixels. Nothing is read from 'out'. */
void picture_render(picture_t *picture, const uint8_t *in, uint32_t width,
      uint32_t height, uint32_t *out, uint32_t pitch);

RETRO_END_DECLS

#endif /* PICTURE_H */
