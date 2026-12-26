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

#include <stdlib.h>
#include <string.h>

#include "phosphor.h"
#include "picture.h"

#define PREVIOUS_SIZE ((size_t)PICTURE_MAX_WIDTH * PICTURE_MAX_HEIGHT * sizeof(uint32_t))

void picture_init(picture_t *picture)
{
   memset(picture, 0, sizeof(*picture));
   picture->blend = 50;
   ntsc_filter_init(&picture->ntsc);
}

void picture_free(picture_t *picture)
{
   ntsc_filter_free(&picture->ntsc);
   free(picture->previous);
   picture->previous = NULL;
}

void picture_set_palette(picture_t *picture, const uint32_t *colors, const uint32_t *screen)
{
   memcpy(picture->palette, screen ? screen : colors, sizeof(picture->palette));
   ntsc_filter_set_palette(&picture->ntsc, colors);
}

static void forget_previous(picture_t *picture)
{
   if (picture->previous)
      memset(picture->previous, 0, PREVIOUS_SIZE);
   else if (picture->phosphor)
      picture->previous = (uint32_t*)calloc(1, PREVIOUS_SIZE);
}

void picture_enable_filter(picture_t *picture, bool enable)
{
   picture->filtered = enable;
   forget_previous(picture);
}

bool picture_enable_phosphor(picture_t *picture, bool enable, int blend)
{
   if (picture->phosphor == enable && picture->blend == blend)
      return false;

   picture->phosphor = enable;
   if (blend >= 0 && blend <= 100)
      picture->blend = blend;
   forget_previous(picture);
   return true;
}

void picture_render(picture_t *picture, const uint8_t *in, uint32_t width,
      uint32_t height, uint32_t *out, uint32_t pitch)
{
   uint32_t x;
   const uint32_t *palette = picture->palette;
   uint32_t *previous      = picture->phosphor ? picture->previous : NULL;

   if (picture->filtered)
      ntsc_filter_render(&picture->ntsc, in, width, height, out, pitch, previous,
            phosphor_glow(picture->blend));
   else if (previous)
   {
      uint32_t row[PICTURE_MAX_WIDTH];
      const uint16_t glow = phosphor_glow(picture->blend);

      for (; height; height--, in += width, out += pitch, previous += width)
      {
         for (x = 0; x < width; x++)
            row[x] = palette[in[x]];
         phosphor_blend_row(glow, row, previous, out, width);
      }
   }
   else
      for (; height; height--, in += width, out += pitch)
         for (x = 0; x < width; x += 2)
         {
            out[x]     = palette[in[x]];
            out[x + 1] = palette[in[x + 1]];
         }
}
