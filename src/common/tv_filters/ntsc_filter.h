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
/*
 * Atari TIA NTSC video filter
 * Based on nes_ntsc 0.2.2. http://www.slack.net/~ant
 *
 * Copyright (C) 2006-2009 Shay Green. This module is free software; you
 * can redistribute it and/or modify it under the terms of the GNU Lesser
 * General Public License as published by the Free Software Foundation; either
 * version 2.1 of the License, or (at your option) any later version. This
 * module is distributed in the hope that it will be useful, but WITHOUT ANY
 * WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS
 * FOR A PARTICULAR PURPOSE. See the GNU Lesser General Public License for more
 * details. You should have received a copy of the GNU Lesser General Public
 * License along with this module; if not, write to the Free Software Foundation,
 * Inc., 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA
 */

#ifndef NTSC_FILTER_H
#define NTSC_FILTER_H

#include <stdint.h>

#include <boolean.h>
#include <retro_common_api.h>

#include "settings.h"

RETRO_BEGIN_DECLS

#define NTSC_FILTER_COLORS     256
#define NTSC_FILTER_ENTRY_SIZE 28
#define NTSC_FILTER_THREADS    4

/* The pixels of a filtered row, for an even number of them in it */
#define NTSC_FILTER_WIDTH(width) ((((width) - 1) / 2 + 1) * 7 + 8)

enum ntsc_preset
{
   NTSC_PRESET_OFF = 0,
   NTSC_PRESET_RGB,
   NTSC_PRESET_SVIDEO,
   NTSC_PRESET_COMPOSITE,
   NTSC_PRESET_BAD,
   NTSC_PRESET_CUSTOM,
   NTSC_NUM_PRESETS
};

/* From -1 to 1 each */
typedef struct ntsc_setup
{
   float sharpness;     /* edge contrast enhancement/blurring */
   float resolution;    /* image resolution */
   float artifacts;     /* artifacts caused by color changes */
   float fringing;      /* color artifacts caused by brightness changes */
   float bleed;         /* color bleed (color resolution reduction) */
} ntsc_setup_t;

struct ntsc_filter;

typedef struct ntsc_slice
{
   struct ntsc_filter *filter;
   const uint8_t *in;
   uint32_t *out;
   uint32_t *previous;
   uint32_t width;
   uint32_t height;
   uint32_t pitch;
   uint32_t index;
   uint16_t glow;
} ntsc_slice_t;

/**
  Makes a picture look like that of a TV of the time, with the signal that a
  2600 has sent to it.
*/
typedef struct ntsc_filter
{
   uint32_t kernels[NTSC_FILTER_COLORS][NTSC_FILTER_ENTRY_SIZE];
   uint32_t palette[NTSC_FILTER_COLORS];
   enum ntsc_preset preset;
   ntsc_setup_t custom;

   struct tpool *pool;           /* or NULL */
   uint32_t threads;             /* with the one that calls */
   ntsc_slice_t slices[NTSC_FILTER_THREADS];
} ntsc_filter_t;

/* Off, and with a black palette */
void ntsc_filter_init(ntsc_filter_t *filter);
void ntsc_filter_free(ntsc_filter_t *filter);

/* What the presets are, but for the custom one */
extern const ntsc_setup_t ntsc_setups[NTSC_NUM_PRESETS];
const char *ntsc_preset_name(enum ntsc_preset preset);

/* The custom preset is what 'custom' says at this time. */
void ntsc_filter_set_preset(ntsc_filter_t *filter, enum ntsc_preset preset);
void ntsc_filter_load_custom(ntsc_filter_t *filter, const settings_t *settings);
/* 0x00RRGGBB for each color */
void ntsc_filter_set_palette(ntsc_filter_t *filter, const uint32_t *palette);
/* Share the work between the cores, if there are any that have nothing to do */
void ntsc_filter_enable_threads(ntsc_filter_t *filter, bool enable);

/**
  Filter a picture of 'width' pixels a row into 'out', whose rows are 'pitch'
  pixels apart.

  With 'previous', the last picture without any space between its rows, it
  afterglows as 'glow' says (see phosphor.h). The result is kept there for the
  next picture.
*/
void ntsc_filter_render(ntsc_filter_t *filter, const uint8_t *in, uint32_t width,
      uint32_t height, uint32_t *out, uint32_t pitch, uint32_t *previous,
      uint16_t glow);

RETRO_END_DECLS

#endif /* NTSC_FILTER_H */
