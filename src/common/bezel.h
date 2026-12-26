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

#ifndef BEZEL_H
#define BEZEL_H

#include <stddef.h>

#include <boolean.h>
#include <retro_common_api.h>

#include "properties.h"
#include "video_sdl.h"

RETRO_BEGIN_DECLS

#define BEZEL_NAME_SIZE 512

/**
  A picture around that of the TIA, which has a transparent window for it
  anywhere.
*/
typedef struct bezel
{
   video_surface_t surface;
   bool has_surface;
   char path[1024 + BEZEL_NAME_SIZE];     /* of the image that it has */
   bool is_shown;
   /* 1 x 1 pixel each if it isn't shown */
   int width;
   int height;
   video_rect_t window;
} bezel_t;

/* How much larger it is than its window */
#define bezel_ratio_x(bezel) ((double)(bezel)->width / (bezel)->window.w)
#define bezel_ratio_y(bezel) ((double)(bezel)->height / (bezel)->window.h)

/* The file for a ROM, without ".png". By the property if 'use_property' and if
   there is one, or else by the name of the ROM. False if there is no such file;
   then the name is "default". */
bool bezel_find(const properties_t *properties, const char *directory, bool use_property,
      char name[BEZEL_NAME_SIZE]);

struct display;

void bezel_init(bezel_t *bezel);
void bezel_free(bezel_t *bezel);
/* By the settings; false if there is nothing to show. */
bool bezel_load(struct display *display);
/* Around the picture in the current mode */
void bezel_place(struct display *display);

RETRO_END_DECLS

#endif /* BEZEL_H */
