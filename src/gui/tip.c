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

#include "gui_dialog.h"

/* In frames; it is counted twice as fast while a tip is wanted as it is when none
   is, so that the next one is shown sooner. */
#define TIP_DELAY 90
#define TIP_SPEED 2

#define TIP_CURSOR_HEIGHT 18

#define tip_app(tip)      ((tip)->dialog->stack->app)
#define tip_border_x(tip) ((tip)->font->height < 24 ? 5 : 8)
#define tip_border_y(tip) ((tip)->font->height < 24 ? 2 : 3)

void tip_init(tip_t *tip, dialog_t *dialog, const font_desc_t *font)
{
   tip->dialog = dialog;
   tip->font   = font;
}

void tip_free(tip_t *tip)
{
   if (tip->has_surface)
      video_surface_free(&tip->surface);
   tip->has_surface = false;
   tip->is_shown    = false;
}

void tip_set_font(tip_t *tip, const font_desc_t *font)
{
   tip_free(tip);
   tip->font = font;
}

static void show(tip_t *tip, const char *text)
{
   const video_rect_t *window = &tip_app(tip)->display.mode.image;
   const video_rect_t *dialog = &tip->dialog->surface.dst;
   const font_desc_t *font    = tip->font;
   int scale                  = display_get_scale(&tip_app(tip)->display);
   int border_x               = tip_border_x(tip);
   int border_y               = tip_border_y(tip);
   size_t length              = strlen(text);
   int all_h                  = font->height * TIP_ROWS + border_y * 2;
   int max_w                  = font->maxwidth * TIP_COLUMNS;
   int text_w                 = font_text_width(font, text, length);
   int w                      = 0;
   int h;
   int x;
   int y;
   int lines;
   int i;
   surface_t *image;
   text_style_t style;

   if (!tip->has_surface)
   {
      if (!video_surface_init(&tip->surface, &tip_app(tip)->display.video,
               max_w + border_x * 2, all_h, VIDEO_NEAREST))
         return;
      tip->has_surface = true;
   }
   if (text_w < max_w)
      max_w = text_w;

   style.color         = UI_TEXT_COLOR;
   style.shadow        = 0;
   style.link_color    = UI_TEXT_COLOR_LINK;
   style.align         = TEXT_LEFT;
   style.scroll        = 0;
   style.has_ellipsis  = true;
   style.is_underlined = false;
   style.link_start    = TEXT_NO_LINK;
   style.link_length   = 0;
   image               = &tip->surface.image;
   surface_fill(image, 1, 1, max_w + border_x * 2 - 2, all_h - 2, UI_WID_COLOR);
   lines = surface_draw_lines(image, font, text, length, border_x, border_y, max_w,
         all_h - border_y * 2, &style);
   if (lines > TIP_ROWS)
      lines = TIP_ROWS;

   /* It is as wide as its longest line. */
   for (i = 0; i < lines; i++)
   {
      size_t next      = 0;
      size_t line      = font_split_text(font, text, length, max_w, &next);
      int line_w       = font_text_width(font, text, line);

      if (line_w > w)
         w = line_w;
      text   += next;
      length -= next;
   }
   w += border_x * 2;
   h  = font->height * lines + border_y * 2;
   if (h > all_h)
      h = all_h;

   /* Below the mouse, or above it if there is no room */
   tip->x = tip->mouse_x;
   tip->y = tip->mouse_y;
   x      = tip->x + dialog->x / scale;
   y      = tip->y + dialog->y / scale;
   if (x > window->w / scale - w)
      x = window->w / scale - w;
   if (y + h + TIP_CURSOR_HEIGHT > window->h / scale)
      y -= h + 1;
   else
      y += TIP_CURSOR_HEIGHT / scale + 1;
   if (x < 0)
   {
      x = 0;
      if (w > window->w / scale)
         w = window->w / scale;
   }
   tip->surface.src.w = w;
   tip->surface.src.h = h;
   tip->surface.dst.x = x * scale;
   tip->surface.dst.y = y * scale;
   tip->surface.dst.w = w * scale;
   tip->surface.dst.h = h * scale;
   surface_draw_frame(image, 0, 0, w, h, UI_COLOR, false);

   tip->is_shown = true;
   tip_app(tip)->display.is_pending = true;
}

void tip_request(tip_t *tip)
{
   char text[TIP_SIZE];

   if (!tip->hovered || tip->timer >= TIP_DELAY)
      return;
   widget_get_tip(tip->hovered, tip->mouse_x, tip->mouse_y, text, sizeof(text));
   if (!*text)
      return;
   tip->widget = tip->hovered;
   tip->timer += TIP_SPEED;
   if (tip->timer >= TIP_DELAY)
      show(tip, text);
}

/* The time for the next one begins to run down if there is none for this place. */
static void release(tip_t *tip, bool is_empty)
{
   if (tip->is_shown)
   {
      tip->is_shown = false;
      tip_app(tip)->display.is_pending = true;
   }
   if ((is_empty || tip->widget != tip->hovered) && tip->timer)
      tip->timer--;
}

void tip_move(tip_t *tip, const widget_t *hovered, int x, int y)
{
   const widget_t *widget = tip->widget;

   tip->mouse_x = x;
   tip->mouse_y = y;
   tip->hovered = hovered;
   if (widget != hovered)
      release(tip, false);
   if (!tip->is_shown)
      release(tip, true);
   else if (widget->ops->tip_changes && widget->ops->tip_changes(widget, tip->x, tip->y, x, y))
   {
      char text[TIP_SIZE];

      widget_get_tip(widget, x, y, text, sizeof(text));
      if (*text)
         show(tip, text);
      else
         release(tip, true);
   }
}

void tip_hide(tip_t *tip)
{
   if (!tip->is_shown)
      return;
   tip->timer    = 0;
   tip->widget   = NULL;
   tip->hovered  = NULL;
   tip->is_shown = false;
   tip_app(tip)->display.is_pending = true;
}

void tip_render(tip_t *tip)
{
   if (tip->is_shown)
      video_surface_render(&tip->surface);
}
