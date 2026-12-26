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

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <compat/msvc.h>
#include <compat/strcasestr.h>

#include "app.h"
#include "gui_dialog.h"
#include "widgets.h"

#define TAB_SPACING 1
#define TAB_PADDING 4

static const uint32_t box_full[] = {
   0x3ff, 0x3ff, 0x3ff, 0x3ff, 0x3ff, 0x3ff, 0x3ff, 0x3ff,
   0x3ff, 0x3ff
};
static const uint32_t box_hollow[] = {
   0x3ff, 0x3ff, 0x3cf, 0x387, 0x303, 0x303, 0x387, 0x3cf,
   0x3ff, 0x3ff
};
static const uint32_t box_circle[] = {
   0x078, 0x1fe, 0x1fe, 0x3ff, 0x3ff, 0x3ff, 0x3ff, 0x1fe,
   0x1fe, 0x078
};
static const uint32_t box_full_large[] = {
   0x3ffff, 0x3ffff, 0x3ffff, 0x3ffff, 0x3ffff, 0x3ffff, 0x3ffff, 0x3ffff,
   0x3ffff, 0x3ffff, 0x3ffff, 0x3ffff, 0x3ffff, 0x3ffff, 0x3ffff, 0x3ffff,
   0x3ffff, 0x3ffff
};
static const uint32_t box_hollow_large[] = {
   0x3ffff, 0x3ffff, 0x3ffff, 0x3fcff, 0x3f87f, 0x3f03f, 0x3e01f, 0x3c00f,
   0x38007, 0x38007, 0x3c00f, 0x3e01f, 0x3f03f, 0x3f87f, 0x3fcff, 0x3ffff,
   0x3ffff, 0x3ffff
};
static const uint32_t up_arrow[] = {
   0x08, 0x1c, 0x3e, 0x77, 0x63, 0x41
};
static const uint32_t down_arrow[] = {
   0x41, 0x63, 0x77, 0x3e, 0x1c, 0x08
};
static const uint32_t up_arrow_large[] = {
   0x020, 0x070, 0x0f8, 0x1fc, 0x3de, 0x78f, 0x707, 0x603,
   0x401
};
static const uint32_t down_arrow_large[] = {
   0x401, 0x603, 0x707, 0x78f, 0x3de, 0x1fc, 0x0f8, 0x070,
   0x020
};

static const uint32_t radio_ring[] = {
   0x03f0, 0x0c0c, 0x1002, 0x1002, 0x2001, 0x2001, 0x2001, 0x2001,
   0x2001, 0x2001, 0x1002, 0x1002, 0x0c0c, 0x03f0
};
static const uint32_t radio_disc[] = {
   0x1f8, 0x7fe, 0x7fe, 0xfff, 0xfff, 0xfff, 0xfff, 0xfff,
   0xfff, 0x7fe, 0x7fe, 0x1f8
};
static const uint32_t radio_dot[] = {
   0x0fc, 0x1fe, 0x3ff, 0x3ff, 0x3ff, 0x3ff, 0x3ff, 0x3ff,
   0x1fe, 0x0fc
};
static const uint32_t radio_hollow[] = {
   0x0fc, 0x1fe, 0x3cf, 0x387, 0x303, 0x303, 0x387, 0x3cf,
   0x1fe, 0x0fc
};
static const uint32_t radio_ring_large[] = {
   0x003f00, 0x00e1c0, 0x038070, 0x060018, 0x0c000c, 0x080004, 0x180006, 0x100002,
   0x300003, 0x200001, 0x200001, 0x200001, 0x200001, 0x300003, 0x100002, 0x180006,
   0x080004, 0x0c000c, 0x060018, 0x038070, 0x00e1c0, 0x003f00
};
static const uint32_t radio_disc_large[] = {
   0x00f00, 0x03fc0, 0x0fff0, 0x1fff8, 0x3fffc, 0x3fffc, 0x7fffe, 0x7fffe,
   0xfffff, 0xfffff, 0xfffff, 0xfffff, 0x7fffe, 0x7fffe, 0x3fffc, 0x3fffc,
   0x1fff8, 0x0fff0, 0x03fc0, 0x00f00
};
static const uint32_t radio_dot_large[] = {
   0x00000, 0x00fc0, 0x03ff0, 0x07ff8, 0x0fffc, 0x0fffc, 0x1fffe, 0x1fffe,
   0x1fffe, 0x1fffe, 0x1fffe, 0x1fffe, 0x0fffc, 0x0fffc, 0x07ff8, 0x03ff0,
   0x00fc0, 0x00000
};
static const uint32_t radio_hollow_large[] = {
   0x00000, 0x00fc0, 0x03ff0, 0x07ff8, 0x0f87c, 0x0f03c, 0x1e01e, 0x1c00e,
   0x1c00e, 0x1c00e, 0x1c00e, 0x1e01e, 0x0f03c, 0x0f87c, 0x07ff8, 0x03ff0,
   0x00fc0, 0x00000
};

/* A click only counts if it ends where it began */
static bool is_inside(const widget_t *widget, int x, int y)
{
   return x >= 0 && x < widget->object.w && y >= 0 && y < widget->object.h;
}

/* -- Text ------------------------------------------------------------------- */

static void init_text(text_widget_t *widget, const char *text, enum text_align align)
{
   gui_set_text(&widget->text, text);
   widget->align                = align;
   widget->link_start           = TEXT_NO_LINK;
   widget->widget.object.flags  = GUI_ENABLED | GUI_CLEARS_BG;
   widget->widget.bg_color      = UI_DLG_COLOR;
   widget->widget.bg_color_hi   = UI_DLG_COLOR;
   widget->widget.text_color    = UI_TEXT_COLOR;
   widget->widget.text_color_hi = UI_TEXT_COLOR;
   widget->widget.shadow_color  = 0;
}

text_widget_t *text_widget_new(gui_object_t *boss, const font_desc_t *font, int x, int y,
      int w, int h, const char *text, enum text_align align, uint32_t shadow)
{
   text_widget_t *widget;

   if (w < 0)
   {
      w = font_text_width(font, text, strlen(text));
      h = font_line_height(font);
   }
   widget = (text_widget_t*)widget_new(boss, sizeof(*widget), &text_widget_ops, font, x, y, w,
         h);
   init_text(widget, text, align);
   widget->widget.shadow_color = shadow;
   return widget;
}

static void text_destroy(widget_t *widget)
{
   text_widget_t *text = (text_widget_t*)widget;

   free(text->text);
   free(text->url);
   widget_free(widget, NULL);
}

static void text_draw(widget_t *widget, bool is_highlighted)
{
   const text_widget_t *text = (const text_widget_t*)widget;
   const gui_object_t *obj   = &widget->object;
   const char *string        = gui_text(text->text);
   text_style_t style;

   style.color         = widget_is_enabled(widget) ? widget->text_color : UI_COLOR;
   style.shadow        = widget->shadow_color;
   style.link_color    = UI_TEXT_COLOR_LINK;
   style.align         = text->align;
   style.scroll        = 0;
   style.has_ellipsis  = true;
   style.is_underlined = text->is_link_underlined && is_highlighted;
   style.link_start    = text->link_start;
   style.link_length   = text->link_length;
   surface_draw_text(widget_surface(widget), widget->font, string, strlen(string), obj->x,
         obj->y, obj->w, &style);
}

static void text_mouse_entered(widget_t *widget)
{
   if (widget_is_enabled(widget))
      gui_set_flags(&widget->object, GUI_HIGHLIGHTED | GUI_MOUSE_FOCUS,
            ((text_widget_t*)widget)->link_length != 0);
}

static void text_mouse_left(widget_t *widget)
{
   if (widget_is_enabled(widget))
      gui_clear_flags(&widget->object, GUI_HIGHLIGHTED | GUI_MOUSE_FOCUS,
            ((text_widget_t*)widget)->link_length != 0);
}

static void click(widget_t *widget, int x, int y)
{
   if (!widget_is_enabled(widget) || !is_inside(widget, x, y))
      return;
   gui_clear_flags(&widget->object, GUI_HIGHLIGHTED, true);
   widget_send(widget, ((text_widget_t*)widget)->command, 0);
}

static void text_mouse_up(widget_t *widget, int x, int y, enum mouse_button button, int clicks)
{
   (void)button;
   (void)clicks;
   if (((text_widget_t*)widget)->command)
      click(widget, x, y);
}

const widget_ops_t text_widget_ops =
{
   text_destroy, text_draw, NULL, NULL, NULL, NULL, NULL, NULL, NULL,
   NULL, NULL, NULL, NULL,
   NULL, text_mouse_up, text_mouse_entered, text_mouse_left, NULL, NULL, NULL,
   NULL, NULL, NULL, NULL,
   NULL, NULL, NULL, NULL
};

void text_widget_set(text_widget_t *widget, const char *text)
{
   if (gui_set_text(&widget->text, text))
      widget_set_dirty(&widget->widget);
}

void text_widget_set_link(text_widget_t *widget, size_t start, int length, bool is_underlined)
{
   if (widget->link_start == start && widget->link_length == length &&
         widget->is_link_underlined == is_underlined)
      return;
   widget->link_start         = start;
   widget->link_length        = length;
   widget->is_link_underlined = is_underlined;
   widget->command            = length ? TEXT_CLICKED : 0;
   widget_set_dirty(&widget->widget);
}

#ifndef RETRON77
/* The same with 'text' for each 'placeholder'; to be freed */
static char *replace_all(const char *in, const char *placeholder, const char *text)
{
   size_t old_length = strlen(placeholder);
   size_t length     = strlen(text);
   size_t count      = 0;
   const char *found;
   char *out;
   char *pos;

   for (found = in; (found = strstr(found, placeholder)); found += old_length)
      count++;
   if (!count || !(out = (char*)malloc(strlen(in) + count * length + 1)))
      return NULL;

   for (pos = out; (found = strstr(in, placeholder)); in = found + old_length)
   {
      memcpy(pos, in, found - in);
      pos += found - in;
      memcpy(pos, text, length);
      pos += length;
   }
   strcpy(pos, in);
   return out;
}
#endif

bool text_widget_set_url(text_widget_t *widget, const char *url, const char *text,
      const char *placeholder)
{
#ifndef RETRON77
   const char *start = NULL;
   size_t length     = 0;

   if (!*text)
      text = url;
   if (*text)
   {
      if (*placeholder)
      {
         char *all = replace_all(gui_text(widget->text), placeholder, text);

         if (all)
            gui_set_text(&widget->text, all);
         free(all);
      }
      if ((start = compat_strcasestr(gui_text(widget->text), text)))
      {
         length = strlen(text);
         gui_set_text(&widget->url, url);
      }
   }
   else
   {
      static const char * const starts[] = { "http://", "https://", "www." };
      const char *all                    = gui_text(widget->text);
      size_t i;

      for (i = 0; !start && i < sizeof(starts) / sizeof(starts[0]); i++)
         start = compat_strcasestr(all, starts[i]);
      if (start)
      {
         char *found;

         length = strcspn(start, " )>");
         if ((found = (char*)malloc(length + 1)))
         {
            memcpy(found, start, length);
            found[length] = '\0';
            gui_set_text(&widget->url, found);
            free(found);
         }
      }
   }

   if (length)
   {
      text_widget_set_link(widget, start - widget->text, (int)length, true);
      widget->command = TEXT_OPEN_URL;
      return true;
   }
   text_widget_set_link(widget, TEXT_NO_LINK, 0, false);
   gui_set_text(&widget->url, "");
#else
   (void)widget;
   (void)url;
   (void)text;
   (void)placeholder;
#endif
   return false;
}

/* -- Button ----------------------------------------------------------------- */

static void init_button(button_t *button, const char *text, int command, bool is_repeated)
{
   widget_t *widget = &button->text.widget;

   init_text(&button->text, text, TEXT_CENTER);
   button->text.command  = command;
   button->has_text      = true;
   button->is_repeated   = is_repeated;
   widget->bg_color      = UI_BTN_COLOR;
   widget->bg_color_hi   = UI_BTN_COLOR_HI;
   widget->bg_color_lo   = UI_COLOR;
   widget->text_color    = UI_BTN_TEXT_COLOR;
   widget->text_color_hi = UI_BTN_TEXT_COLOR_HI;
   widget->text_color_lo = UI_BGCOLOR_LO;
}

button_t *button_new(gui_object_t *boss, const font_desc_t *font, int x, int y, int w, int h,
      const char *text, int command, bool is_repeated)
{
   button_t *button = (button_t*)widget_new(boss, sizeof(*button), &button_ops, font, x, y, w,
         h);

   init_button(button, text, command, is_repeated);
   return button;
}

button_t *button_new_icon(gui_object_t *boss, const font_desc_t *font, int x, int y, int w,
      int h, const icon_t *icon, int gap, const char *text, int command, bool is_repeated)
{
   button_t *button;

   if (text)
      w = (int)(w + gap * 1.5 + font_text_width(font, text, strlen(text)));
   button             = button_new(boss, font, x, y, w, h, gui_text(text), command, is_repeated);
   button->icon       = *icon;
   button->icon_gap   = text ? gap : 0;
   button->has_text   = text != NULL;
   if (text)
      button->text.align = TEXT_LEFT;
   return button;
}

void button_set_icon(button_t *button, const icon_t *icon)
{
   button->icon = *icon;
   widget_set_dirty(&button->text.widget);
}

static void button_draw(widget_t *widget, bool is_highlighted)
{
   const button_t *button  = (const button_t*)widget;
   const gui_object_t *obj = &widget->object;
   surface_t *surface      = widget_surface(widget);
   bool is_enabled         = widget_is_enabled(widget);
   uint32_t color          = !is_enabled ? widget->text_color_lo :
      is_highlighted ? widget->text_color_hi : widget->text_color;
   int x                   = obj->x;

   surface_draw_frame(surface, obj->x, obj->y, obj->w, obj->h, is_highlighted && is_enabled ?
         UI_BTN_BORDER_COLOR_HI : UI_BTN_BORDER_COLOR, false);
   if (button->icon.bitmap)
   {
      const icon_t *icon = &button->icon;

      surface_draw_bitmap(surface, icon->bitmap,
            x + (button->has_text ? button->icon_gap / 2 : (obj->w - icon->w) / 2),
            obj->y + (obj->h - icon->h) / 2, color, icon->w, icon->h);
      x += icon->w + button->icon_gap;
   }
   if (button->has_text)
      gui_draw_text(surface, widget->font, gui_text(button->text.text), x,
            obj->y + (obj->h - font_line_height(widget->font)) / 2 + 1, obj->w, color,
            button->text.align);
}

static bool button_event(widget_t *widget, int event)
{
   if (!widget_is_enabled(widget) || event != EVENT_UISelect)
      return false;
   /* As if it was clicked, which may be something else for what is based on it */
   if (widget->ops->mouse_up)
      widget->ops->mouse_up(widget, 0, 0, MOUSE_BUTTON_LEFT, 0);
   return true;
}

static bool button_mouse_repeats(widget_t *widget, int x, int y, enum mouse_button which)
{
   (void)x;
   (void)y;
   (void)which;
   return ((button_t*)widget)->is_repeated;
}

static void button_mouse_down(widget_t *widget, int x, int y, enum mouse_button which,
      int clicks)
{
   (void)which;
   (void)clicks;
   if (((button_t*)widget)->is_repeated)
      click(widget, x, y);
}

static void button_mouse_up(widget_t *widget, int x, int y, enum mouse_button which, int clicks)
{
   (void)which;
   (void)clicks;
   if (!((button_t*)widget)->is_repeated)
      click(widget, x, y);
}

const widget_ops_t button_ops =
{
   text_destroy, button_draw, NULL, NULL, NULL, NULL, NULL, NULL, NULL,
   button_event, NULL, NULL, NULL,
   button_mouse_down, button_mouse_up, NULL, NULL, NULL, NULL, button_mouse_repeats,
   NULL, NULL, NULL, NULL,
   NULL, NULL, NULL, NULL
};

/* -- Checkbox --------------------------------------------------------------- */

static void init_checkbox(checkbox_t *checkbox, const char *text, int command)
{
   widget_t *widget = &checkbox->button.text.widget;
   int font_h       = widget->font->height;
   int size         = checkbox_box_size(widget->font);

   init_button(&checkbox->button, text, command, false);
   checkbox->button.text.is_editable = true;
   checkbox->box_size   = size;
   widget->object.flags = GUI_ENABLED;
   widget->bg_color     = UI_WID_COLOR;
   widget->bg_color_hi  = UI_WID_COLOR;
   widget->bg_color_lo  = UI_DLG_COLOR;

   /* The smaller one is centered. */
   if (font_h > size)
      checkbox->box_y  = (font_h - size) / 2;
   else
      checkbox->text_y = (size - font_h) / 2;
}

checkbox_t *checkbox_new(gui_object_t *boss, const font_desc_t *font, int x, int y,
      const char *text, int command)
{
   int size             = checkbox_box_size(font);
   checkbox_t *checkbox = (checkbox_t*)widget_new(boss, sizeof(*checkbox), &checkbox_ops, font,
         x, y,
         *text ? font_text_width(font, text, strlen(text)) + checkbox_prefix_size(font) : size,
         font->height < size ? size : font->height);

   init_checkbox(checkbox, text, command);
   checkbox->images[CHECKBOX_NORMAL]   = size == 14 ? box_full : box_full_large;
   checkbox->images[CHECKBOX_INACTIVE] = size == 14 ? box_hollow : box_hollow_large;
   checkbox_set_fill(checkbox, CHECKBOX_NORMAL);
   return checkbox;
}

void checkbox_set_fill(checkbox_t *checkbox, enum checkbox_fill fill)
{
   checkbox->has_box = fill != CHECKBOX_CIRCLE;
   checkbox->image   = fill == CHECKBOX_CIRCLE ? box_circle : checkbox->images[fill];
   widget_set_dirty(&checkbox->button.text.widget);
}

void checkbox_set_editable(checkbox_t *checkbox, bool is_editable)
{
   widget_t *widget = &checkbox->button.text.widget;

   checkbox->button.text.is_editable = is_editable;
   widget->bg_color                  = is_editable ? UI_WID_COLOR : UI_BGCOLOR_HI;
   if (!is_editable)
      checkbox_set_fill(checkbox, CHECKBOX_INACTIVE);
   widget_set_dirty(widget);
}

void checkbox_set(checkbox_t *checkbox, bool is_checked, bool is_changed)
{
   if (checkbox->is_checked == is_checked && checkbox->is_changed == is_changed)
      return;
   checkbox->is_checked = is_checked;
   checkbox->is_changed = is_changed;
   widget_set_dirty(&checkbox->button.text.widget);
}

static void draw_checkbox_text(const checkbox_t *checkbox)
{
   const widget_t *widget = &checkbox->button.text.widget;

   gui_draw_text(widget_surface(widget), widget->font, gui_text(checkbox->button.text.text),
         widget->object.x + checkbox_prefix_size(widget->font),
         widget->object.y + checkbox->text_y, widget->object.w,
         widget_is_enabled(widget) ? UI_TEXT_COLOR : UI_COLOR, TEXT_LEFT);
}

static void checkbox_draw(widget_t *widget, bool is_highlighted)
{
   const checkbox_t *checkbox = (const checkbox_t*)widget;
   const gui_object_t *obj    = &widget->object;
   surface_t *surface         = widget_surface(widget);
   bool is_enabled            = widget_is_enabled(widget);
   bool is_active             = is_highlighted && checkbox->button.text.is_editable;
   int size                   = checkbox->box_size;
   int y                      = obj->y + checkbox->box_y;

   if (checkbox->has_box)
      surface_draw_frame(surface, obj->x, y, size, size,
            is_active && is_enabled ? UI_WID_COLOR_HI : UI_COLOR, false);
   surface_fill(surface, obj->x + 1, y + 1, size - 2, size - 2,
         checkbox->is_changed ? UI_DBG_CHANGED_COLOR : is_enabled ? widget->bg_color :
         UI_DLG_COLOR);
   if (checkbox->is_checked)
      surface_draw_bitmap(surface, checkbox->image, obj->x + 2, y + 2, !is_enabled ? UI_COLOR :
            is_active ? UI_WID_COLOR_HI : UI_CHECK_COLOR, size - 4, size - 4);
   draw_checkbox_text(checkbox);
}

static void checkbox_mouse_up(widget_t *widget, int x, int y, enum mouse_button which,
      int clicks)
{
   checkbox_t *checkbox = (checkbox_t*)widget;

   (void)which;
   (void)clicks;
   if (!widget_is_enabled(widget) || !checkbox->button.text.is_editable ||
         !is_inside(widget, x, y))
      return;
   checkbox_set(checkbox, !checkbox->is_checked, false);
   /* Only if it was changed by the user */
   widget_send(widget, checkbox->button.text.command, checkbox->is_checked);
}

const widget_ops_t checkbox_ops =
{
   text_destroy, checkbox_draw, NULL, NULL, NULL, NULL, NULL, NULL, NULL,
   button_event, NULL, NULL, NULL,
   button_mouse_down, checkbox_mouse_up, NULL, NULL, NULL, NULL, button_mouse_repeats,
   NULL, NULL, NULL, NULL,
   NULL, NULL, NULL, NULL
};

/* -- Radio button ----------------------------------------------------------- */

radio_group_t *radio_group_new(void)
{
   radio_group_t *group = (radio_group_t*)calloc(1, sizeof(*group));

   if (!group)
      abort();
   return group;
}

/* What is chosen with a click is sent before the others change. */
static void radio_set(widget_t *widget, bool is_checked)
{
   checkbox_t *checkbox = (checkbox_t*)widget;

   if (checkbox->is_checked == is_checked)
      return;
   checkbox->is_checked = is_checked;
   widget_set_dirty(widget);
   if (is_checked)
   {
      radio_group_t *group = ((radio_t*)widget)->group;

      widget_send(widget, checkbox->button.text.command, true);
      radio_group_select(group, widget_list_find(&group->buttons, widget));
   }
}

void radio_group_select(radio_group_t *group, int index)
{
   int i;

   group->selected = index;
   for (i = 0; i < group->buttons.count; i++)
      radio_set(group->buttons.items[i], i == group->selected);
}

radio_t *radio_new(gui_object_t *boss, const font_desc_t *font, int x, int y, const char *text,
      radio_group_t *group, int command)
{
   int size             = checkbox_box_size(font);
   int h                = font->height < size ? size : font->height;
   radio_t *radio       = (radio_t*)widget_new(boss, sizeof(*radio), &radio_ops, font, x, y,
         *text ? font_text_width(font, text, strlen(text)) + checkbox_prefix_size(font) : size,
         h);
   checkbox_t *checkbox = &radio->checkbox;
   widget_t *widget     = &checkbox->button.text.widget;

   init_checkbox(checkbox, text, command);
   radio->group         = group;
   checkbox->images[CHECKBOX_NORMAL]   = size == 14 ? radio_dot : radio_dot_large;
   checkbox->images[CHECKBOX_INACTIVE] = size == 14 ? radio_hollow : radio_hollow_large;
   checkbox_set_fill(checkbox, CHECKBOX_NORMAL);
   /* The first one is chosen. */
   checkbox->is_checked = group->buttons.count == 0;
   widget_list_add(&group->buttons, widget);
   group->selected      = 0;
   return radio;
}

static void radio_destroy(widget_t *widget)
{
   radio_group_t *group = ((radio_t*)widget)->group;
   int index            = widget_list_find(&group->buttons, widget);

   if (index >= 0)
      group->buttons.items[index] = group->buttons.items[--group->buttons.count];
   if (!group->buttons.count)
   {
      widget_list_free(&group->buttons);
      free(group);
   }
   text_destroy(widget);
}

static void radio_draw(widget_t *widget, bool is_highlighted)
{
   const checkbox_t *checkbox = (const checkbox_t*)widget;
   const gui_object_t *obj    = &widget->object;
   surface_t *surface         = widget_surface(widget);
   bool is_enabled            = widget_is_enabled(widget);
   bool is_small              = checkbox->box_size == 14;
   int size                   = checkbox->box_size;
   int y                      = obj->y + checkbox->box_y;

   surface_draw_bitmap(surface, is_small ? radio_ring : radio_ring_large, obj->x, y,
         is_highlighted ? UI_WID_COLOR_HI : UI_COLOR, size, size);
   surface_draw_bitmap(surface, is_small ? radio_disc : radio_disc_large, obj->x + 1, y + 1,
         is_enabled ? widget->bg_color : UI_COLOR, size - 2, size - 2);
   if (checkbox->is_checked)
      surface_draw_bitmap(surface, checkbox->image, obj->x + 2, y + 2, !is_enabled ? UI_COLOR :
            is_highlighted ? UI_WID_COLOR_HI : UI_CHECK_COLOR, size - 4, size - 4);
   draw_checkbox_text(checkbox);
}

static void radio_mouse_up(widget_t *widget, int x, int y, enum mouse_button which, int clicks)
{
   (void)which;
   (void)clicks;
   if (widget_is_enabled(widget) && is_inside(widget, x, y))
      radio_set(widget, true);
}

const widget_ops_t radio_ops =
{
   radio_destroy, radio_draw, NULL, NULL, NULL, NULL, NULL, NULL, NULL,
   button_event, NULL, NULL, NULL,
   button_mouse_down, radio_mouse_up, NULL, NULL, NULL, NULL, button_mouse_repeats,
   NULL, NULL, NULL, NULL,
   NULL, NULL, NULL, NULL
};

/* -- Slider ----------------------------------------------------------------- */

slider_t *slider_new(gui_object_t *boss, const font_desc_t *font, int x, int y, int w, int h,
      const char *text, int text_width, int command, int value_width, const char *unit,
      int value_gap, bool has_sign)
{
   slider_t *slider;
   widget_t *widget;

   if (*text && !text_width)
      text_width = font_text_width(font, text, strlen(text));
   if (!value_width || !value_gap)
      value_gap = font->maxwidth / 2;

   slider = (slider_t*)widget_new(boss, sizeof(*slider), &slider_ops, font, x, y,
         w + text_width + value_gap + value_width, h);
   widget = &slider->button.text.widget;
   init_button(&slider->button, text, command, false);
   gui_set_text(&slider->unit, unit);
   slider->value        = -INT_MAX;
   slider->step         = 1;
   slider->max          = 100;
   slider->text_width   = text_width;
   slider->value_width  = value_width;
   slider->value_gap    = value_gap;
   slider->has_sign     = has_sign;
   widget->object.flags = GUI_ENABLED | GUI_TRACK_MOUSE | GUI_CLEARS_BG;
   widget->bg_color     = UI_DLG_COLOR;
   widget->bg_color_hi  = UI_DLG_COLOR;
   return slider;
}

static void slider_destroy(widget_t *widget)
{
   slider_t *slider = (slider_t*)widget;

   free(slider->value_text);
   free(slider->unit);
   text_destroy(widget);
}

void slider_set(slider_t *slider, int value)
{
   widget_t *widget = &slider->button.text.widget;

   if (value < slider->min)
      value = slider->min;
   else if (value > slider->max)
      value = slider->max;
   if (value == slider->value)
      return;
   slider->value = value;
   widget_set_dirty(widget);
   if (slider->value_width)
      slider_set_value_number(slider, value);
   widget_send(widget, slider->button.text.command, value);
}

void slider_set_min(slider_t *slider, int min)
{
   slider->min = min;
   widget_set_dirty(&slider->button.text.widget);
}

void slider_set_max(slider_t *slider, int max)
{
   slider->max = max;
   widget_set_dirty(&slider->button.text.widget);
}

void slider_set_step(slider_t *slider, int step)
{
   slider->step = step;
   widget_set_dirty(&slider->button.text.widget);
}

void slider_set_ticks(slider_t *slider, int intervals)
{
   slider->ticks = intervals;
   widget_set_dirty(&slider->button.text.widget);
}

void slider_set_value_text(slider_t *slider, const char *text)
{
   if (gui_set_text(&slider->value_text, text))
      widget_set_dirty(&slider->button.text.widget);
}

void slider_set_value_number(slider_t *slider, int number)
{
   char text[16];

   snprintf(text, sizeof(text), "%s%d", slider->has_sign && number > 0 ? "+" : "", number);
   slider_set_value_text(slider, text);
}

void slider_set_unit(slider_t *slider, const char *unit)
{
   if (gui_set_text(&slider->unit, unit))
      widget_set_dirty(&slider->button.text.widget);
}

/* Without the texts */
static int slider_length(const slider_t *slider)
{
   return slider->button.text.widget.object.w - slider->text_width - slider->value_gap -
      slider->value_width;
}

static void slider_draw(widget_t *widget, bool is_highlighted)
{
   const slider_t *slider    = (const slider_t*)widget;
   const gui_object_t *obj   = &widget->object;
   const font_desc_t *font   = widget->font;
   surface_t *surface        = widget_surface(widget);
   bool is_enabled           = widget_is_enabled(widget);
   uint32_t text_color       = is_enabled ? UI_TEXT_COLOR : UI_COLOR;
   uint32_t color            = !is_enabled ? UI_COLOR :
      is_highlighted ? UI_SLIDER_COLOR_HI : UI_SLIDER_COLOR;
   uint32_t bg_color         = !is_enabled ? UI_SLIDER_BGCOLOR_LO :
      is_highlighted ? UI_SLIDER_BGCOLOR_HI : UI_SLIDER_BGCOLOR;
   int length                = slider_length(slider);
   int range                 = slider->max - slider->min;
   int x                     = obj->x + slider->text_width;
   int h                     = obj->h - font->height / 2 - 1;
   /* In line with the lower edge of the text */
   int y                     = obj->y + 2 + font->ascent - (font->height + 1) / 2 - 1;
   int pos                   = (length - 2) * (slider_value(slider) - slider->min) /
      (range < 1 ? 1 : range);
   int i;

   if (slider->text_width > 0)
      gui_draw_text(surface, font, gui_text(slider->button.text.text), obj->x, obj->y + 2,
            slider->text_width, text_color, TEXT_LEFT);

   surface_fill(surface, x, y, length, h, bg_color);
   surface_fill(surface, x, y, pos, h, color);
   for (i = 1; i < slider->ticks; i++)
   {
      int tick_x = x + length * i / slider->ticks - 1;

      surface_draw_vline(surface, tick_x, y + h / 2, y + h - 1,
            tick_x > x + pos ? color : bg_color);
   }
   /* The handle */
   surface_fill(surface, x + pos, y - 2, 2, h + 4, color);

   if (slider->value_width > 0)
   {
      char text[128];

      snprintf(text, sizeof(text), "%s%s", gui_text(slider->value_text), gui_text(slider->unit));
      gui_draw_text(surface, font, text, obj->x + obj->w - slider->value_width, obj->y + 2,
            slider->value_width, text_color, TEXT_LEFT);
   }
}

static void slider_mouse_moved(widget_t *widget, int x, int y)
{
   slider_t *slider = (slider_t*)widget;
   int length       = slider_length(slider);

   (void)y;
   if (!widget_is_enabled(widget) || !slider->is_dragged || length <= 4)
      return;
   x -= slider->text_width;
   if (x >= -4 && x <= length + 4)
   {
      int value = x * (slider->max - slider->min) / (length - 4) + slider->min;

      slider_set(slider, value - value % slider->step);
   }
}

static void slider_mouse_down(widget_t *widget, int x, int y, enum mouse_button which,
      int clicks)
{
   (void)clicks;
   if (!widget_is_enabled(widget) || which != MOUSE_BUTTON_LEFT)
      return;
   ((slider_t*)widget)->is_dragged = true;
   slider_mouse_moved(widget, x, y);
}

static void slider_mouse_up(widget_t *widget, int x, int y, enum mouse_button which, int clicks)
{
   slider_t *slider = (slider_t*)widget;

   (void)x;
   (void)y;
   (void)which;
   (void)clicks;
   if (widget_is_enabled(widget) && slider->is_dragged)
      widget_send(widget, slider->button.text.command, slider->value);
   slider->is_dragged = false;
}

static bool slider_event(widget_t *widget, int event)
{
   slider_t *slider = (slider_t*)widget;

   if (!widget_is_enabled(widget))
      return false;
   switch (event)
   {
      case EVENT_UIDown:
      case EVENT_UILeft:
      case EVENT_UIPgDown:
         slider_set(slider, slider_value(slider) - slider->step);
         return true;
      case EVENT_UIUp:
      case EVENT_UIRight:
      case EVENT_UIPgUp:
         slider_set(slider, slider_value(slider) + slider->step);
         return true;
      case EVENT_UIHome:
         slider_set(slider, slider->min);
         return true;
      case EVENT_UIEnd:
         slider_set(slider, slider->max);
         return true;
      default:
         return false;
   }
}

static void slider_mouse_wheel(widget_t *widget, int x, int y, int direction)
{
   (void)x;
   (void)y;
   if (direction)
      slider_event(widget, direction < 0 ? EVENT_UIUp : EVENT_UIDown);
}

const widget_ops_t slider_ops =
{
   slider_destroy, slider_draw, NULL, NULL, NULL, NULL, NULL, NULL, NULL,
   slider_event, NULL, NULL, NULL,
   slider_mouse_down, slider_mouse_up, NULL, NULL, slider_mouse_moved, slider_mouse_wheel,
   button_mouse_repeats,
   NULL, NULL, NULL, NULL,
   NULL, NULL, NULL, NULL
};

/* -- Time line --------------------------------------------------------------- */

#define HANDLE_WIDTH  3
#define HANDLE_HEIGHT 3       /* above and below the bar */

time_line_t *time_line_new(gui_object_t *boss, const font_desc_t *font, int x, int y, int w,
      int h, const char *text, int command)
{
   int text_width    = font_text_width(font, text, strlen(text));
   time_line_t *line = (time_line_t*)widget_new(boss, sizeof(*line), &time_line_ops, font, x, y,
         w + text_width, h);
   widget_t *widget  = &line->button.text.widget;

   init_button(&line->button, text, command, false);
   line->text_width     = text_width;
   widget->object.flags = GUI_ENABLED | GUI_TRACK_MOUSE | GUI_CLEARS_BG | GUI_NO_BG;
   widget->bg_color     = UI_DLG_COLOR;
   widget->bg_color_hi  = UI_DLG_COLOR;
   return line;
}

static void time_line_destroy(widget_t *widget)
{
   free(((time_line_t*)widget)->steps);
   text_destroy(widget);
}

void time_line_set(time_line_t *line, int value)
{
   if (value > line->max)
      value = line->max;
   if (value < line->min)
      value = line->min;
   if (value == line->value)
      return;
   line->value = value;
   widget_set_dirty(&line->button.text.widget);
   widget_send(&line->button.text.widget, line->button.text.command, value);
}

void time_line_set_steps(time_line_t *line, const int *steps, int count)
{
   int length = line->button.text.widget.object.w - line->text_width - 2 - HANDLE_WIDTH;
   double scale;
   int i;

   if (count > line->capacity)
   {
      int *all = (int*)realloc(line->steps, 2 * count * sizeof(*all));

      if (!all)
         abort();
      line->steps    = all;
      line->capacity = 2 * count;
   }
   line->count = count;
   if (!count)
      return;
   scale = length / (double)steps[count - 1];
   for (i = 0; i < count - 1; i++)
      line->steps[i] = (int)(steps[i] * scale);
   /* Exactly */
   line->steps[count - 1] = length;
}

static int time_line_pos(const time_line_t *line, int value)
{
   if (value > line->max)
      value = line->max;
   if (value < line->min)
      value = line->min;
   return value < line->count ? line->steps[value] : 0;
}

static void time_line_draw(widget_t *widget, bool is_highlighted)
{
   const time_line_t *line = (const time_line_t*)widget;
   const gui_object_t *obj = &widget->object;
   surface_t *surface      = widget_surface(widget);
   bool is_enabled         = widget_is_enabled(widget);
   uint32_t color          = !is_enabled ? UI_COLOR :
      is_highlighted ? UI_SLIDER_COLOR_HI : UI_SLIDER_COLOR;
   uint32_t bg_color       = !is_enabled ? UI_SLIDER_BGCOLOR_LO :
      is_highlighted ? UI_SLIDER_BGCOLOR_HI : UI_SLIDER_BGCOLOR;
   int pos                 = time_line_pos(line, line->value);
   int x                   = obj->x + line->text_width + (HANDLE_WIDTH + 1) / 2;
   int w                   = obj->w - line->text_width - HANDLE_WIDTH;
   int handle_x            = x + pos - (HANDLE_WIDTH + 1) / 2;
   int top                 = obj->y + HANDLE_HEIGHT;
   int bottom              = obj->y + obj->h - 1 - HANDLE_HEIGHT;
   int num_ticks           = line->count < 5 ? line->count : 5;
   int i;

   if (line->text_width > 0)
      gui_draw_text(surface, widget->font, gui_text(line->button.text.text), obj->x, obj->y + 2,
            line->text_width, is_enabled ? UI_TEXT_COLOR : UI_COLOR, TEXT_LEFT);

   /* A frame for the handle, and one for the bar */
   surface_draw_hline(surface, handle_x, obj->y, handle_x + HANDLE_WIDTH, UI_COLOR_INFO);
   surface_draw_vline(surface, handle_x, obj->y + 1, obj->y + obj->h - 2, UI_COLOR_INFO);
   surface_draw_hline(surface, handle_x + 1, obj->y + obj->h - 1, handle_x + 1 + HANDLE_WIDTH,
         UI_BGCOLOR);
   surface_draw_vline(surface, handle_x + 1 + HANDLE_WIDTH, obj->y + 1, obj->y + obj->h - 2,
         UI_BGCOLOR);
   surface_draw_hline(surface, x, top, x + w - 2, UI_COLOR_INFO);
   surface_draw_vline(surface, x, top, bottom - 1, UI_COLOR_INFO);
   surface_draw_hline(surface, x + 1, bottom, x + w - 1, UI_BGCOLOR);
   surface_draw_vline(surface, x + w - 1, top + 1, bottom - 1, UI_BGCOLOR);

   surface_fill(surface, x + 1, top + 1, w - 2, bottom - top - 1, bg_color);
   surface_fill(surface, x + 1, top + 1, pos, bottom - top - 1, color);
   for (i = 1; i < num_ticks; i++)
   {
      int index = (line->count * i + num_ticks / 2) / num_ticks;

      if (index > 1)
      {
         int tick_x = x + time_line_pos(line, index - 1);

         surface_draw_vline(surface, tick_x, obj->y + obj->h / 2, bottom - 1,
               tick_x > x + pos ? color : bg_color);
      }
   }
   surface_fill(surface, handle_x + 1, obj->y + 1, HANDLE_WIDTH, obj->h - 2, color);
}

static void time_line_mouse_moved(widget_t *widget, int x, int y)
{
   time_line_t *line = (time_line_t*)widget;
   int value         = line->max;
   int i;

   (void)y;
   x -= line->text_width;
   if (!widget_is_enabled(widget) || !line->is_dragged || x < 0)
      return;
   /* The step that is closest */
   for (i = 0; i < line->count - 1; i++)
      if (x >= line->steps[i] && x <= line->steps[i + 1])
      {
         value = line->steps[i + 1] - x < x - line->steps[i] ? i + 1 : i;
         break;
      }
   time_line_set(line, value);
}

static void time_line_mouse_down(widget_t *widget, int x, int y, enum mouse_button which,
      int clicks)
{
   (void)clicks;
   if (!widget_is_enabled(widget) || which != MOUSE_BUTTON_LEFT)
      return;
   ((time_line_t*)widget)->is_dragged = true;
   time_line_mouse_moved(widget, x, y);
}

static void time_line_mouse_up(widget_t *widget, int x, int y, enum mouse_button which,
      int clicks)
{
   time_line_t *line = (time_line_t*)widget;

   (void)x;
   (void)y;
   (void)which;
   (void)clicks;
   if (widget_is_enabled(widget) && line->is_dragged)
      widget_send(widget, line->button.text.command, line->value);
   line->is_dragged = false;
}

static void time_line_mouse_wheel(widget_t *widget, int x, int y, int direction)
{
   time_line_t *line = (time_line_t*)widget;

   (void)x;
   (void)y;
   if (widget_is_enabled(widget) && direction)
      time_line_set(line, line->value + (direction < 0 ? 1 : -1));
}

const widget_ops_t time_line_ops =
{
   time_line_destroy, time_line_draw, NULL, NULL, NULL, NULL, NULL, NULL, NULL,
   button_event, NULL, NULL, NULL,
   time_line_mouse_down, time_line_mouse_up, NULL, NULL, time_line_mouse_moved,
   time_line_mouse_wheel, button_mouse_repeats,
   NULL, NULL, NULL, NULL,
   NULL, NULL, NULL, NULL
};

/* -- Color -------------------------------------------------------------------- */

color_box_t *color_box_new(gui_object_t *boss, const font_desc_t *font, int x, int y, int w,
      int h, bool has_frame)
{
   color_box_t *box = (color_box_t*)widget_new(boss, sizeof(*box), &color_box_ops, font, x, y,
         w, h);

   box->has_frame           = has_frame;
   box->widget.object.flags = GUI_ENABLED | GUI_CLEARS_BG;
   return box;
}

void color_box_set(color_box_t *box, uint32_t color)
{
   if (box->color == color)
      return;
   box->color = color;
   widget_set_dirty(&box->widget);
}

void color_box_cross(color_box_t *box, bool is_crossed)
{
   if (box->is_crossed == is_crossed)
      return;
   box->is_crossed = is_crossed;
   widget_set_dirty(&box->widget);
}

static void color_box_draw(widget_t *widget, bool is_highlighted)
{
   const color_box_t *box  = (const color_box_t*)widget;
   const gui_object_t *obj = &widget->object;
   surface_t *surface      = widget_surface(widget);
   uint32_t color          = widget_is_enabled(widget) ? box->color : UI_WID_COLOR;
   int right               = obj->x + obj->w - 2;
   int bottom              = obj->y + obj->h - 1;

   (void)is_highlighted;
   if (box->has_frame)
   {
      surface_draw_frame(surface, obj->x, obj->y, obj->w, obj->h + 1, UI_COLOR, false);
      surface_fill(surface, obj->x + 1, obj->y + 1, obj->w - 2, obj->h - 1, color);
   }
   else
      surface_fill(surface, obj->x, obj->y, obj->w, obj->h, color);
   if (box->is_crossed)
   {
      surface_draw_line(surface, obj->x + 1, obj->y + 1, right, bottom, UI_COLOR);
      surface_draw_line(surface, right, obj->y + 1, obj->x + 1, bottom, UI_COLOR);
   }
}

static void no_highlight(widget_t *widget)
{
   (void)widget;
}

const widget_ops_t color_box_ops =
{
   NULL, color_box_draw, NULL, NULL, NULL, NULL, NULL, NULL, NULL,
   NULL, NULL, NULL, NULL,
   NULL, NULL, no_highlight, no_highlight, NULL, NULL, NULL,
   NULL, NULL, NULL, NULL,
   NULL, NULL, NULL, NULL
};

/* -- Scroll bar ------------------------------------------------------------- */

/* Of the box with an arrow at each end */
#define arrow_box_height(bar) ((bar)->widget.font->height < 24 ? 18 : 27)
#define scroll_length(bar)    ((bar)->widget.object.h - 2 * arrow_box_height(bar))

scroll_bar_t *scroll_bar_new(gui_object_t *boss, const font_desc_t *font, int x, int y, int w,
      int h)
{
   scroll_bar_t *bar = (scroll_bar_t*)widget_new(boss, sizeof(*bar), &scroll_bar_ops, font, x,
         y, w, h);

   bar->widget.object.flags = GUI_ENABLED | GUI_TRACK_MOUSE | GUI_CLEARS_BG;
   return bar;
}

/* Where the slider is for this position */
static int slider_position(const scroll_bar_t *bar)
{
   int y = arrow_box_height(bar);

   if (bar->count > bar->per_page)
      y += (scroll_length(bar) - bar->slider_h) * bar->pos / (bar->count - bar->per_page);
   return y < 0 ? 0 : y;
}

void scroll_bar_update(scroll_bar_t *bar)
{
   int box   = arrow_box_height(bar);
   int old_h = bar->slider_h;
   int old_y = bar->slider_y;

   bar->slider_h = scroll_length(bar);
   if (bar->count > bar->per_page)
   {
      bar->slider_h = bar->slider_h * bar->per_page / bar->count;
      if (bar->slider_h < box)
         bar->slider_h = box;
   }
   bar->slider_y = slider_position(bar);
   if (old_h != bar->slider_h || old_y != bar->slider_y)
      widget_set_dirty(&bar->widget);
}

static void scroll_to(scroll_bar_t *bar, int pos)
{
   int old = bar->pos;

   if (bar->count <= bar->per_page || pos < 0)
      pos = 0;
   else if (pos > bar->count - bar->per_page)
      pos = bar->count - bar->per_page;
   bar->pos = pos;
   if (pos == old)
      return;
   scroll_bar_update(bar);
   widget_set_dirty(&bar->widget);
   widget_send(&bar->widget, GUI_COMMAND_SET_POSITION, pos);
}

void scroll_bar_wheel(scroll_bar_t *bar, int direction)
{
   int lines = bar->wheel_lines;

   if (bar->count < bar->per_page)
      return;
   if (!lines)
      lines = settings_get_int(&bar->widget.object.dialog->stack->app->settings, "mwheel");
   scroll_to(bar, bar->pos + (direction < 0 ? -lines : lines));
}

static enum scroll_part part_at(const scroll_bar_t *bar, int y)
{
   if (y <= arrow_box_height(bar))
      return SCROLL_UP;
   if (y >= bar->widget.object.h - arrow_box_height(bar))
      return SCROLL_DOWN;
   if (y < bar->slider_y)
      return SCROLL_PAGE_UP;
   if (y >= bar->slider_y + bar->slider_h)
      return SCROLL_PAGE_DOWN;
   return SCROLL_SLIDER;
}

static void draw_arrow(const scroll_bar_t *bar, const uint32_t *image, int y, bool is_active)
{
   const gui_object_t *obj = &bar->widget.object;
   surface_t *surface      = widget_surface(&bar->widget);
   bool is_small           = bar->widget.font->height < 24;
   int box                 = arrow_box_height(bar);
   int w                   = is_small ? 7 : 11;
   int h                   = is_small ? 6 : 9;

   if (is_active)
      surface_fill(surface, obj->x + 1, y + 1, obj->w - 2, box - 2, UI_SCROLL_COLOR);
   surface_draw_bitmap(surface, image, obj->x + (scroll_bar_width(bar->widget.font) - w) / 2,
         y + (box - h) / 2, bar->count <= bar->per_page ? UI_COLOR :
         is_active ? UI_WID_COLOR : UI_TEXT_COLOR, w, h);
}

static void scroll_bar_draw(widget_t *widget, bool is_highlighted)
{
   scroll_bar_t *bar       = (scroll_bar_t*)widget;
   const gui_object_t *obj = &widget->object;
   surface_t *surface      = widget_surface(widget);
   bool is_small           = widget->font->height < 24;

   surface_draw_frame(surface, obj->x, obj->y, obj->w, obj->h,
         is_highlighted ? UI_WID_COLOR_HI : UI_COLOR, false);
   if (bar->dragged != SCROLL_NONE)
      bar->part = bar->dragged;

   draw_arrow(bar, is_small ? up_arrow : up_arrow_large, obj->y,
         is_highlighted && bar->part == SCROLL_UP);
   draw_arrow(bar, is_small ? down_arrow : down_arrow_large,
         obj->y + obj->h - arrow_box_height(bar), is_highlighted && bar->part == SCROLL_DOWN);
   if (bar->count > bar->per_page)
      surface_fill(surface, obj->x + 1, obj->y + slider_position(bar) - 1, obj->w - 2,
            bar->slider_h + 2, is_highlighted && bar->part == SCROLL_SLIDER ?
            UI_SCROLL_COLOR_HI : UI_SCROLL_COLOR);
}

static void scroll_bar_mouse_down(widget_t *widget, int x, int y, enum mouse_button which,
      int clicks)
{
   scroll_bar_t *bar = (scroll_bar_t*)widget;
   int pos           = bar->pos;

   (void)x;
   (void)which;
   (void)clicks;
   if (bar->dragged == SCROLL_SLIDER || bar->count <= bar->per_page)
      return;

   switch (part_at(bar, y))
   {
      case SCROLL_UP:
         bar->dragged = SCROLL_UP;
         pos--;
         break;
      case SCROLL_DOWN:
         bar->dragged = SCROLL_DOWN;
         pos++;
         break;
      case SCROLL_PAGE_UP:
         pos -= bar->per_page - 1;
         break;
      case SCROLL_PAGE_DOWN:
         pos += bar->per_page - 1;
         break;
      default:
         bar->dragged = SCROLL_SLIDER;
         bar->drag_y  = y - bar->slider_y;
         break;
   }
   scroll_to(bar, pos);
}

static void scroll_bar_mouse_up(widget_t *widget, int x, int y, enum mouse_button which,
      int clicks)
{
   (void)x;
   (void)y;
   (void)which;
   (void)clicks;
   ((scroll_bar_t*)widget)->dragged = SCROLL_NONE;
}

static void scroll_bar_mouse_moved(widget_t *widget, int x, int y)
{
   scroll_bar_t *bar = (scroll_bar_t*)widget;

   (void)x;
   if (bar->count <= bar->per_page)
      return;
   if (bar->dragged == SCROLL_SLIDER)
   {
      int room = scroll_length(bar) - bar->slider_h;
      int pos  = y - bar->drag_y - arrow_box_height(bar);

      if (pos > room)
         pos = room;
      if (pos < 0)
         pos = 0;
      bar->slider_y = arrow_box_height(bar) + pos;
      scroll_to(bar, room > 0 ? pos * (bar->count - bar->per_page) / room : 0);
   }
   else
   {
      enum scroll_part part = part_at(bar, y);

      if (part != bar->part)
      {
         bar->part = part;
         widget_set_dirty(widget);
      }
   }
}

static void scroll_bar_mouse_wheel(widget_t *widget, int x, int y, int direction)
{
   (void)x;
   (void)y;
   scroll_bar_wheel((scroll_bar_t*)widget, direction);
}

static void scroll_bar_mouse_left(widget_t *widget)
{
   ((scroll_bar_t*)widget)->part = SCROLL_NONE;
   widget_default_mouse_left(widget);
}

static bool scroll_bar_mouse_repeats(widget_t *widget, int x, int y, enum mouse_button which)
{
   (void)widget;
   (void)x;
   (void)y;
   (void)which;
   return true;
}

const widget_ops_t scroll_bar_ops =
{
   NULL, scroll_bar_draw, NULL, NULL, NULL, NULL, NULL, NULL, NULL,
   NULL, NULL, NULL, NULL,
   scroll_bar_mouse_down, scroll_bar_mouse_up, NULL, scroll_bar_mouse_left,
   scroll_bar_mouse_moved, scroll_bar_mouse_wheel, scroll_bar_mouse_repeats,
   NULL, NULL, NULL, NULL,
   NULL, NULL, NULL, NULL
};

/* -- Tabs ------------------------------------------------------------------- */

tabs_t *tabs_new(gui_object_t *boss, const font_desc_t *font, int x, int y, int w, int h)
{
   tabs_t *tabs = (tabs_t*)widget_new(boss, sizeof(*tabs), &tabs_ops, font, x, y, w, h);

   tabs->active                = -1;
   tabs->tab_width             = 40;
   tabs->tab_height            = font_line_height(font) + 4;
   tabs->widget.object.child_y = tabs->tab_height;
   tabs->widget.object.flags   = GUI_ENABLED | GUI_CLEARS_BG;
   tabs->widget.bg_color       = UI_DLG_COLOR;
   tabs->widget.bg_color_hi    = UI_DLG_COLOR;
   tabs->widget.text_color_hi  = UI_TEXT_COLOR;
   return tabs;
}

static void tabs_destroy(widget_t *widget)
{
   tabs_t *tabs = (tabs_t*)widget;
   int i;

   /* The widgets of the active one belong to the widget itself. */
   for (i = 0; i < tabs->count; i++)
   {
      if (i != tabs->active)
         gui_free_chain(tabs->tabs[i].first);
      free(tabs->tabs[i].title);
   }
   free(tabs->tabs);
   widget_free(widget, NULL);
}

int tabs_add(tabs_t *tabs, const char *title, int width)
{
   int own_width   = font_text_width(tabs->widget.font, title, strlen(title)) + 2 * TAB_PADDING;
   int fixed_width = 0;
   int num_others  = 0;
   tab_t *all      = (tab_t*)realloc(tabs->tabs, (tabs->count + 1) * sizeof(*all));
   int i;

   if (!all)
      abort();
   tabs->tabs = all;
   memset(&all[tabs->count], 0, sizeof(*all));
   gui_set_text(&all[tabs->count].title, title);
   all[tabs->count].width = width == TAB_AUTO_WIDTH ? own_width : width;
   tabs->count++;

   for (i = 0; i < tabs->count; i++)
   {
      fixed_width += all[i].width;
      if (!all[i].width)
         num_others++;
   }
   if (width == TAB_NO_WIDTH && tabs->tab_width < own_width)
      tabs->tab_width = own_width;
   if (num_others)
   {
      int max = (tabs->widget.object.w - fixed_width) / num_others;

      if (tabs->tab_width > max)
         tabs->tab_width = max;
   }
   tabs_activate(tabs, tabs->count - 1, false);
   return tabs->active;
}

void tabs_activate(tabs_t *tabs, int index, bool show)
{
   if (index < 0 || index >= tabs->count)
      return;
   if (tabs->active != -1)
      tabs->tabs[tabs->active].first = tabs->widget.object.first;
   if (tabs->active != index)
      widget_set_dirty(&tabs->widget);
   tabs->active              = index;
   tabs->widget.object.first = tabs->tabs[index].first;
   if (show)
      widget_send(&tabs->widget, TABS_CHANGED, index);
}

static void load_active(tabs_t *tabs)
{
   if (tabs->active >= 0 && tabs->tabs[tabs->active].parent)
      widget_load(tabs->tabs[tabs->active].parent);
}

void tabs_announce(tabs_t *tabs)
{
   int i;

   for (i = 0; i < tabs->count; i++)
      widget_send(&tabs->widget, TABS_CHANGED, i - 1);
}

void tabs_cycle(tabs_t *tabs, int direction)
{
   int index = tabs->active;

   if (index == -1)
      return;
   do
      index = (index + (direction < 0 ? tabs->count - 1 : 1)) % tabs->count;
   while (tabs->tabs[index].is_disabled && index != tabs->active);
   tabs_activate(tabs, index, true);
   load_active(tabs);
}

widget_t *tabs_get_parent(tabs_t *tabs, int index)
{
   tab_t *tab = &tabs->tabs[index];

   if (!tab->parent)
      tab->parent = (widget_t*)widget_new(tabs->widget.boss, sizeof(widget_t),
            &widget_plain_ops, tabs->widget.font, 0, 0, 0, 0);
   return tab->parent;
}

static int width_of(const tabs_t *tabs, int index)
{
   return tabs->tabs[index].width ? tabs->tabs[index].width : tabs->tab_width;
}

static void tabs_draw(widget_t *widget, bool is_highlighted)
{
   const tabs_t *tabs      = (const tabs_t*)widget;
   const gui_object_t *obj = &widget->object;
   surface_t *surface      = widget_surface(widget);
   int bottom              = obj->y + tabs->tab_height;
   int x                   = obj->x;
   int i;

   (void)is_highlighted;
   for (i = 0; i < tabs->count; i++)
   {
      const tab_t *tab = &tabs->tabs[i];
      bool is_active   = i == tabs->active;
      int offset       = is_active ? 0 : 1;
      int w            = width_of(tabs, i);

      surface_fill(surface, x, obj->y + 1, w, tabs->tab_height - 1,
            is_active ? UI_DLG_COLOR : UI_BGCOLOR_HI);
      gui_draw_text(surface, widget->font, tab->title, x + TAB_PADDING + offset,
            obj->y + offset + (tabs->tab_height - font_line_height(widget->font) - 1),
            w - 2 * TAB_PADDING, tab->is_disabled ? UI_COLOR : UI_TEXT_COLOR, TEXT_CENTER);
      if (is_active)
      {
         surface_draw_hline(surface, x, obj->y, x + w - 1, UI_WID_COLOR);
         surface_draw_vline(surface, x + w, obj->y + 1, bottom - 1, UI_BGCOLOR_LO);
      }
      else
         surface_draw_hline(surface, x, bottom, x + w, UI_WID_COLOR);
      x += w + TAB_SPACING;
   }
   /* The empty space to the right, and below */
   surface_draw_hline(surface, x - TAB_SPACING + 1, bottom, obj->x + obj->w - 1, UI_WID_COLOR);
   surface_draw_hline(surface, obj->x, obj->y + obj->h - 1, obj->x + obj->w - 1, UI_BGCOLOR_LO);

   /* All that is in it was drawn over. */
   widget_set_chain_dirty(obj->first);
}

static void tabs_mouse_down(widget_t *widget, int x, int y, enum mouse_button which, int clicks)
{
   tabs_t *tabs = (tabs_t*)widget;
   int i;

   (void)y;
   (void)which;
   (void)clicks;
   for (i = 0; i < tabs->count && x >= 0; i++)
   {
      if (x < width_of(tabs, i))
      {
         if (!tabs->tabs[i].is_disabled)
         {
            tabs_activate(tabs, i, true);
            load_active(tabs);
         }
         return;
      }
      x -= width_of(tabs, i) + TAB_SPACING;
   }
}

static void tabs_command(widget_t *widget, int cmd, int data, int id)
{
   (void)id;
   widget_send(widget, cmd, data);
}

static bool tabs_event(widget_t *widget, int event)
{
   switch (event)
   {
      case EVENT_UIRight:
      case EVENT_UIPgDown:
         tabs_cycle((tabs_t*)widget, 1);
         return true;
      case EVENT_UILeft:
      case EVENT_UIPgUp:
         tabs_cycle((tabs_t*)widget, -1);
         return true;
      default:
         return false;
   }
}

static void tabs_load(widget_t *widget)
{
   tabs_t *tabs = (tabs_t*)widget;

   if (!tabs->was_loaded)
   {
      tabs_activate(tabs, tabs->active, true);
      tabs->was_loaded = true;
   }
   load_active(tabs);
}

static widget_t *tabs_find(widget_t *widget, int x, int y)
{
   int height = ((tabs_t*)widget)->tab_height;

   return y < height ? widget : widget_find_in_chain(widget->object.first, x, y - height);
}

const widget_ops_t tabs_ops =
{
   tabs_destroy, tabs_draw, NULL, tabs_load, NULL, tabs_find, NULL, NULL, tabs_command,
   tabs_event, NULL, NULL, NULL,
   tabs_mouse_down, NULL, no_highlight, no_highlight, NULL, NULL, NULL,
   NULL, NULL, NULL, NULL,
   NULL, NULL, NULL, NULL
};
