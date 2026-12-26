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

#ifndef SURFACE_H
#define SURFACE_H

#include <stddef.h>
#include <stdint.h>

#include <boolean.h>
#include <retro_common_api.h>

RETRO_BEGIN_DECLS

/* Where the pixels of a character are */
typedef struct font_box
{
   int8_t w;
   int8_t h;
   int8_t x;
   int8_t y;
} font_box_t;

/* Proportional or fixed; based on The Microwindows Project
   (http://microwindows.org) */
typedef struct font_desc
{
   const char *name;
   int maxwidth;              /* in pixels */
   int height;
   int fbbw, fbbh, fbbx, fbby;   /* the largest box */
   int ascent;                /* height of the baseline */
   int firstchar;
   int size;                  /* number of characters */
   const uint16_t *bits;      /* a line for each, from the left */
   const uint32_t *offset;    /* into them; NULL if all are as high */
   const uint8_t *width;      /* NULL if all are as wide */
   const font_box_t *bbx;     /* NULL if all are the same */
   int defaultchar;           /* for those which aren't there */
   long bits_size;
} font_desc_t;

int font_char_width(const font_desc_t *font, uint8_t c);
int font_text_width(const font_desc_t *font, const char *text, size_t length);
/* The length of the first line if there are 'width' pixels, and where the next
   one begins, which is 'length' after the last line */
size_t font_split_text(const font_desc_t *font, const char *text, size_t length, int width,
      size_t *next);

/**
  Pixels in memory, 0xAARRGGBB each, which can be drawn to. All colors are
  indices of one palette. Nothing is ever drawn outside.
*/
typedef struct surface
{
   uint32_t *pixels;          /* as wide as the surface */
   int width;
   int height;
   /* Since this was last reset; also to be set for other changes */
   bool is_changed;
} surface_t;

enum text_align
{
   TEXT_LEFT,
   TEXT_CENTER,
   TEXT_RIGHT
};

#define TEXT_NO_LINK ((size_t)-1)

typedef struct text_style
{
   uint32_t color;
   uint32_t shadow;           /* 0 for none */
   uint32_t link_color;
   enum text_align align;
   int scroll;                /* to the right */
   bool has_ellipsis;         /* instead of what doesn't fit */
   bool is_underlined;        /* the link */
   size_t link_start;         /* or TEXT_NO_LINK */
   size_t link_length;
} text_style_t;

/* Lent, for all surfaces */
void surface_set_palette(const uint32_t *palette);

/* False if there is no memory; then it has no size. It is empty (transparent). */
bool surface_init(surface_t *surface, int width, int height);
void surface_free(surface_t *surface);

void surface_draw_pixel(surface_t *surface, int x, int y, uint32_t color);
/* Both ends belong to a line */
void surface_draw_line(surface_t *surface, int x, int y, int x2, int y2, uint32_t color);
void surface_draw_hline(surface_t *surface, int x, int y, int x2, uint32_t color);
void surface_draw_vline(surface_t *surface, int x, int y, int y2, uint32_t color);
void surface_fill(surface_t *surface, int x, int y, int w, int h, uint32_t color);
void surface_clear(surface_t *surface, int x, int y, int w, int h);
/* 'light' is for the upper left */
void surface_draw_box(surface_t *surface, int x, int y, int w, int h, uint32_t light,
      uint32_t dark);
void surface_draw_frame(surface_t *surface, int x, int y, int w, int h, uint32_t color,
      bool is_dashed);
/* A bit for each pixel, the last one is on the right */
void surface_draw_bitmap(surface_t *surface, const uint32_t *bitmap, int x, int y,
      uint32_t color, int w, int h);
void surface_draw_pixels(surface_t *surface, const uint32_t *pixels, int x, int y, int count);

void surface_draw_char(surface_t *surface, const font_desc_t *font, uint8_t c, int x, int y,
      uint32_t color, uint32_t shadow);
/* One line; returns where it ends */
int surface_draw_text(surface_t *surface, const font_desc_t *font, const char *text,
      size_t length, int x, int y, int w, const text_style_t *style);
/* As many lines as there is room for; returns how many there are */
int surface_draw_lines(surface_t *surface, const font_desc_t *font, const char *text,
      size_t length, int x, int y, int w, int h, const text_style_t *style);

RETRO_END_DECLS

#endif /* SURFACE_H */
