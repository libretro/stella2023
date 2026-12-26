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

#include "surface.h"

#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))

/* A character of all fonts */
#define ELLIPSIS "\x1d"

static const uint32_t *palette;

void surface_set_palette(const uint32_t *new_palette)
{
   palette = new_palette;
}

/* ---------------------------------------------------------------------- */
/* Fonts                                                                  */
/* ---------------------------------------------------------------------- */

#define has_char(font, c) ((c) >= (font)->firstchar && (c) < (font)->firstchar + (font)->size)

int font_char_width(const font_desc_t *font, uint8_t c)
{
   if (!font->width)
      return font->maxwidth;
   if (!has_char(font, c))
   {
      if (c == ' ')
         return font->maxwidth / 2;
      c = (uint8_t)font->defaultchar;
   }
   return font->width[c - font->firstchar];
}

int font_text_width(const font_desc_t *font, const char *text, size_t length)
{
   size_t i;
   int width = 0;

   if (!font->width)
      return font->maxwidth * (int)length;
   for (i = 0; i < length; i++)
      width += font_char_width(font, (uint8_t)text[i]);
   return width;
}

size_t font_split_text(const font_desc_t *font, const char *text, size_t length, int width,
      size_t *next)
{
   size_t i, end;

   for (end = 0; end < length; end++)
   {
      if (text[end] == '\n')
      {
         *next = end + 1;
         return end;
      }
      width -= font_char_width(font, (uint8_t)text[end]);
      if (width < 0)
         break;
   }
   if (end < length)
   {
      /* Between words, if there are some */
      for (i = end; i > 0; i--)
         if (text[i] && strchr(" ,.;:+-*/\\'([", text[i]))
         {
            *next = text[i] == ' ' ? i + 1 : i;
            return i;
         }
      /* But at least one character */
      if (!end)
         end = 1;
   }
   *next = end;
   return end;
}

/* ---------------------------------------------------------------------- */
/* Shapes                                                                 */
/* ---------------------------------------------------------------------- */

#define pixel_at(surface, x, y) ((surface)->pixels + (size_t)(y) * (surface)->width + (x))

bool surface_init(surface_t *surface, int width, int height)
{
   surface->pixels     = (uint32_t*)calloc((size_t)MAX(width, 1) * MAX(height, 1),
         sizeof(uint32_t));
   surface->width      = surface->pixels ? width : 0;
   surface->height     = surface->pixels ? height : 0;
   surface->is_changed = true;
   return surface->pixels != NULL;
}

void surface_free(surface_t *surface)
{
   free(surface->pixels);
   surface->pixels = NULL;
   surface->width  = 0;
   surface->height = 0;
}

void surface_draw_pixel(surface_t *surface, int x, int y, uint32_t color)
{
   if (x < 0 || y < 0 || x >= surface->width || y >= surface->height)
      return;
   *pixel_at(surface, x, y) = palette[color];
   surface->is_changed      = true;
}

void surface_draw_line(surface_t *surface, int x, int y, int x2, int y2, uint32_t color)
{
   const int dx     = abs(x2 - x);
   const int dy     = abs(y2 - y);
   const int count  = MAX(dx, dy);
   const int x_step = x2 > x ? 1 : -1;
   const int y_step = y2 > y ? 1 : -1;
   int i;
   int error        = count / 2;

   /* Bresenham's algorithm: one step along the longer side for each pixel */
   for (i = 0; i <= count; i++)
   {
      surface_draw_pixel(surface, x, y, color);
      error -= MIN(dx, dy);
      if (dx >= dy || error < 0)
         x += x_step;
      if (dx < dy || error < 0)
         y += y_step;
      if (error < 0)
         error += count;
   }
}

static void fill(surface_t *surface, int x, int y, int w, int h, uint32_t value)
{
   int i;
   uint32_t *first;
   const int x2 = MIN(x + w, surface->width);
   const int y2 = MIN(y + h, surface->height);

   x = MAX(x, 0);
   y = MAX(y, 0);
   if (x >= x2 || y >= y2)
      return;

   w     = x2 - x;
   first = pixel_at(surface, x, y);
   for (i = 0; i < w; i++)
      first[i] = value;
   for (i = y + 1; i < y2; i++)
      memcpy(pixel_at(surface, x, i), first, (size_t)w * sizeof(*first));
   surface->is_changed = true;
}

void surface_fill(surface_t *surface, int x, int y, int w, int h, uint32_t color)
{
   fill(surface, x, y, w, h, palette[color]);
}

void surface_clear(surface_t *surface, int x, int y, int w, int h)
{
   fill(surface, x, y, w, h, 0);
}

void surface_draw_hline(surface_t *surface, int x, int y, int x2, uint32_t color)
{
   fill(surface, x, y, x2 - x + 1, 1, palette[color]);
}

void surface_draw_vline(surface_t *surface, int x, int y, int y2, uint32_t color)
{
   uint32_t *pixel;
   const uint32_t value = palette[color];

   y  = MAX(y, 0);
   y2 = MIN(y2, surface->height - 1);
   if (x < 0 || x >= surface->width || y > y2)
      return;
   for (pixel = pixel_at(surface, x, y); y <= y2; y++, pixel += surface->width)
      *pixel = value;
   surface->is_changed = true;
}

void surface_draw_box(surface_t *surface, int x, int y, int w, int h, uint32_t light,
      uint32_t dark)
{
   const int x2 = x + w - 1;
   const int y2 = y + h - 1;

   surface_draw_hline(surface, x + 1,  y,      x2 - 1, light);
   surface_draw_hline(surface, x,      y + 1,  x2,     light);
   surface_draw_vline(surface, x,      y + 1,  y2 - 1, light);
   surface_draw_vline(surface, x + 1,  y,      y2,     light);

   surface_draw_hline(surface, x + 1,  y2 - 1, x2,     dark);
   surface_draw_hline(surface, x + 1,  y2,     x2 - 1, dark);
   surface_draw_vline(surface, x2,     y + 1,  y2 - 1, dark);
   surface_draw_vline(surface, x2 - 1, y + 1,  y2,     dark);
}

void surface_draw_frame(surface_t *surface, int x, int y, int w, int h, uint32_t color,
      bool is_dashed)
{
   int i;
   const int x2 = x + w - 1;
   const int y2 = y + h - 1;

   if (!is_dashed)
   {
      surface_draw_hline(surface, x,  y,  x2, color);
      surface_draw_hline(surface, x,  y2, x2, color);
      surface_draw_vline(surface, x,  y,  y2, color);
      surface_draw_vline(surface, x2, y,  y2, color);
      return;
   }
   for (i = x; i <= x2; i += 2)
   {
      surface_draw_pixel(surface, i, y, color);
      surface_draw_pixel(surface, i, y2, color);
   }
   for (i = y; i <= y2; i += 2)
   {
      surface_draw_pixel(surface, x, i, color);
      surface_draw_pixel(surface, x2, i, color);
   }
}

void surface_draw_bitmap(surface_t *surface, const uint32_t *bitmap, int x, int y,
      uint32_t color, int w, int h)
{
   int i, j;
   const uint32_t value = palette[color];
   const int first      = MAX(-x, 0);
   const int last       = MIN(w, surface->width - x);

   for (i = MAX(-y, 0); i < MIN(h, surface->height - y); i++)
   {
      uint32_t *pixels = surface->pixels + (ptrdiff_t)(y + i) * surface->width + x;

      for (j = first; j < last; j++)
         if (bitmap[i] >> (w - 1 - j) & 1)
            pixels[j] = value;
   }
   surface->is_changed = true;
}

void surface_draw_pixels(surface_t *surface, const uint32_t *pixels, int x, int y, int count)
{
   const int first = MAX(-x, 0);

   count = MIN(count, surface->width - x);
   if (y < 0 || y >= surface->height || first >= count)
      return;
   memcpy(pixel_at(surface, x + first, y), pixels + first,
         (size_t)(count - first) * sizeof(*pixels));
   surface->is_changed = true;
}

/* ---------------------------------------------------------------------- */
/* Text                                                                   */
/* ---------------------------------------------------------------------- */

void surface_draw_char(surface_t *surface, const font_desc_t *font, uint8_t c, int x, int y,
      uint32_t color, uint32_t shadow)
{
   int i, j, w, h, first, last;
   const uint16_t *bits;
   const uint32_t value = palette[color];

   if (shadow)
   {
      surface_draw_char(surface, font, c, x + 1, y,     shadow, 0);
      surface_draw_char(surface, font, c, x,     y + 1, shadow, 0);
      surface_draw_char(surface, font, c, x + 1, y + 1, shadow, 0);
   }

   if (!has_char(font, c))
   {
      if (c == ' ')
         return;
      c = (uint8_t)font->defaultchar;
   }
   c -= font->firstchar;

   if (font->bbx)
   {
      w  = font->bbx[c].w;
      h  = font->bbx[c].h;
      x += font->bbx[c].x;
      y += font->ascent - font->bbx[c].y - h;
   }
   else
   {
      w  = font->fbbw;
      h  = font->fbbh;
      x += font->fbbx;
      y += font->ascent - font->fbby - h;
   }

   bits  = font->bits + (font->offset ? font->offset[c] : (uint32_t)(c * font->fbbh));
   first = MAX(-x, 0);
   last  = MIN(w, surface->width - x);
   for (i = MAX(-y, 0); i < MIN(h, surface->height - y); i++)
   {
      uint32_t *pixels    = surface->pixels + (ptrdiff_t)(y + i) * surface->width + x;
      const unsigned line = bits[i];

      for (j = first; j < last; j++)
         if (line & (0x8000 >> j))
            pixels[j] = value;
   }
   surface->is_changed = true;
}

int surface_draw_text(surface_t *surface, const font_desc_t *font, const char *text,
      size_t length, int x, int y, int w, const text_style_t *style)
{
   size_t i;
   const int left        = x;
   const int right       = x + w;
   int link_x            = 0;
   int link_x2           = 0;
   bool has_ellipsis     = false;
   int width             = font_text_width(font, text, length);
   const size_t link_end = style->link_start == TEXT_NO_LINK ? 0 :
      style->link_start + style->link_length;

   if (style->has_ellipsis && width > w)
   {
      has_ellipsis = true;
      width        = font_text_width(font, ELLIPSIS, 1);
      for (i = 0; i < length; i++)
      {
         const int char_width = font_char_width(font, (uint8_t)text[i]);

         if (width + char_width > w)
            break;
         width += char_width;
      }
      length = i;
   }

   if (style->align == TEXT_CENTER)
      x += (w - width - 1) / 2;
   else if (style->align == TEXT_RIGHT)
      x += w - width;
   x += style->scroll;

   for (i = 0; i < length + has_ellipsis; i++)
   {
      const uint8_t c      = (uint8_t)(i < length ? text[i] : ELLIPSIS[0]);
      const int char_width = font_char_width(font, c);
      const bool is_link   = i >= style->link_start && i < link_end;

      if (x + char_width > right)
         break;
      if (x >= left)
      {
         if (is_link)
         {
            if (!link_x2)
               link_x = x;
            link_x2 = x + char_width;
         }
         surface_draw_char(surface, font, c, x, y, is_link ? style->link_color : style->color,
               style->shadow);
      }
      x += char_width;
   }
   if (style->is_underlined && link_x2)
      surface_draw_hline(surface, link_x, y + font->height - 1, link_x2, style->link_color);
   return x;
}

int surface_draw_lines(surface_t *surface, const font_desc_t *font, const char *text,
      size_t length, int x, int y, int w, int h, const text_style_t *style)
{
   int lines         = 0;
   text_style_t line = *style;

   for (; length; lines++)
   {
      size_t next, count;

      if (h < font->height * 2)
      {
         line.has_ellipsis = style->has_ellipsis;
         surface_draw_text(surface, font, text, length, x, y, w, &line);
         return lines + 1;
      }

      count             = font_split_text(font, text, length, w, &next);
      line.has_ellipsis = false;
      surface_draw_text(surface, font, text, count, x, y, w, &line);

      /* What of the link is on the next line */
      if (line.link_start != TEXT_NO_LINK)
      {
         if (line.link_start >= next)
            line.link_start -= next;
         else if (line.link_start + line.link_length > next)
         {
            line.link_length -= next - line.link_start;
            line.link_start   = 0;
         }
         else
            line.link_start = TEXT_NO_LINK;
      }
      text   += next;
      length -= next;
      y      += font->height;
      h      -= font->height;
   }
   return lines;
}
