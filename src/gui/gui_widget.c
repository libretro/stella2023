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

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <compat/msvc.h>
#include <compat/strcasestr.h>
#include <compat/strl.h>

#include "app.h"
#include "gui_dialog.h"
#include "gui_widget.h"

#define DOCS_URL "https://stella-emu.github.io/docs/"

/* A dialog that isn't complete can't be used at all. */
static void *checked(void *memory)
{
   if (!memory)
   {
      fprintf(stderr, "ERROR: no memory for the dialogs\n");
      abort();
   }
   return memory;
}

/* -- Lists and texts ------------------------------------------------------- */

static void reserve(widget_list_t *list, int count)
{
   if (count <= list->capacity)
      return;
   list->capacity = count + 8;
   list->items    = (widget_t**)checked(realloc(list->items,
            list->capacity * sizeof(*list->items)));
}

void widget_list_add(widget_list_t *list, widget_t *widget)
{
   reserve(list, list->count + 1);
   list->items[list->count++] = widget;
}

void widget_list_append(widget_list_t *list, const widget_list_t *other)
{
   if (!other->count)
      return;
   reserve(list, list->count + other->count);
   memcpy(list->items + list->count, other->items, other->count * sizeof(*list->items));
   list->count += other->count;
}

int widget_list_find(const widget_list_t *list, const widget_t *widget)
{
   int i;

   for (i = 0; i < list->count; i++)
      if (list->items[i] == widget)
         return i;
   return -1;
}

void widget_list_free(widget_list_t *list)
{
   free(list->items);
   list->items    = NULL;
   list->count    = 0;
   list->capacity = 0;
}

bool gui_set_text(char **text, const char *new_text)
{
   size_t length = strlen(new_text);
   char *old     = *text;

   if (!strcmp(gui_text(old), new_text))
      return false;
   /* The new one may be a part of the old one. */
   *text = (char*)checked(malloc(length + 1));
   memcpy(*text, new_text, length + 1);
   free(old);
   return true;
}

/* -- What widgets and dialogs have in common -------------------------------- */

int gui_abs_x(const gui_object_t *object)
{
   int x = object->x;

   while (object->is_widget)
   {
      object = ((const widget_t*)object)->boss;
      x     += object->x;
   }
   return x;
}

int gui_abs_y(const gui_object_t *object)
{
   int y = object->y;

   while (object->is_widget)
   {
      object = ((const widget_t*)object)->boss;
      y     += object->y + object->child_y;
   }
   return y;
}

bool gui_is_visible(const gui_object_t *object)
{
   if (!object->is_widget)
      return ((const dialog_t*)object)->is_visible;
   return !(object->flags & GUI_INVISIBLE);
}

void gui_set_chain_dirty(gui_object_t *object)
{
   for (;;)
   {
      object->is_chain_dirty = true;
      if (!object->is_widget)
         break;
      object = ((widget_t*)object)->boss;
   }
}

void gui_set_dirty(gui_object_t *object)
{
   object->is_dirty = true;
   /* What it is in has to know. */
   if (object->is_widget)
      gui_set_chain_dirty(((widget_t*)object)->boss);
}

void gui_draw_chain(gui_object_t *object)
{
   widget_t *widget;

   /* Before anything is drawn, as a widget may set it again when it is */
   object->is_chain_dirty = false;
   for (widget = object->first; widget; widget = widget->next)
      if (gui_needs_redraw(&widget->object))
         widget_draw(widget);
}

void gui_free_chain(widget_t *first)
{
   while (first)
   {
      widget_t *next = first->next;

      if (first->ops->destroy)
         first->ops->destroy(first);
      else
         widget_free(first, NULL);
      first = next;
   }
}

void gui_free_children(gui_object_t *object)
{
   widget_t *first = object->first;

   object->first = NULL;
   gui_free_chain(first);
}

void gui_object_free(gui_object_t *object)
{
   gui_free_children(object);
   widget_list_free(&object->focus);
   free(object->help);
   object->help = NULL;
}

void gui_set_flags(gui_object_t *object, unsigned flags, bool update)
{
   unsigned old = object->flags;

   object->flags |= flags;
   if (update && old != object->flags)
      gui_set_dirty(object);
}

void gui_clear_flags(gui_object_t *object, unsigned flags, bool update)
{
   unsigned old = object->flags;

   object->flags &= ~flags;
   if (update && old != object->flags)
      gui_set_dirty(object);
}

void gui_command(gui_object_t *object, int cmd, int data, int id)
{
   while (object->is_widget)
   {
      widget_t *widget = (widget_t*)object;

      if (widget->ops->command)
      {
         widget->ops->command(widget, cmd, data, id);
         return;
      }
      object = widget->boss;
   }
   dialog_command((dialog_t*)object, cmd, data, id);
}

void gui_set_help(gui_object_t *object, enum gui_help kind, const char *text)
{
   /* A page is always better. */
   if (kind == GUI_HELP_URL || object->help_kind != GUI_HELP_URL)
   {
      gui_set_text(&object->help, text);
      object->help_kind = *text ? kind : GUI_HELP_NONE;
   }
   dialog_update_help(object->dialog);
}

bool gui_help_url(const gui_object_t *object, char *url, size_t size)
{
   switch (object->help_kind)
   {
      case GUI_HELP_DOCS:
         snprintf(url, size, DOCS_URL "index.html#%s", object->help);
         return true;
      case GUI_HELP_DEBUGGER_DOCS:
         snprintf(url, size, DOCS_URL "debugger.html#%s", object->help);
         return true;
      case GUI_HELP_URL:
         strlcpy(url, object->help, size);
         return true;
      default:
         return false;
   }
}

void gui_draw_text(surface_t *surface, const font_desc_t *font, const char *text, int x, int y,
      int w, uint32_t color, enum text_align align)
{
   text_style_t style;

   style.color         = color;
   style.shadow        = 0;
   style.link_color    = UI_TEXT_COLOR_LINK;
   style.align         = align;
   style.scroll        = 0;
   style.has_ellipsis  = true;
   style.is_underlined = false;
   style.link_start    = TEXT_NO_LINK;
   style.link_length   = 0;
   surface_draw_text(surface, font, text, strlen(text), x, y, w, &style);
}

const widget_ops_t widget_plain_ops =
{
   NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL,
   NULL, NULL, NULL, NULL,
   NULL, NULL, NULL, NULL, NULL, NULL, NULL,
   NULL, NULL, NULL, NULL,
   NULL, NULL, NULL, NULL
};

/* -- Widgets --------------------------------------------------------------- */

void *widget_new(gui_object_t *boss, size_t size, const widget_ops_t *ops,
      const font_desc_t *font, int x, int y, int w, int h)
{
   widget_t *widget = (widget_t*)checked(calloc(1, size));

   widget->object.dialog    = boss->dialog;
   widget->object.is_widget = true;
   widget->object.x         = x;
   widget->object.y         = y;
   widget->object.w         = w;
   widget->object.h         = h;
   widget->ops              = ops;
   widget->boss             = boss;
   widget->target           = boss;
   widget->font             = font;
   widget->tip_events[0]    = EVENT_NoType;
   widget->tip_events[1]    = EVENT_NoType;
   widget->tip_mode         = EVENT_MODE_EMULATION;
   widget->bg_color         = UI_WID_COLOR;
   widget->bg_color_hi      = UI_WID_COLOR;
   widget->bg_color_lo      = UI_BGCOLOR_LO;
   widget->text_color       = UI_TEXT_COLOR;
   widget->text_color_hi    = UI_TEXT_COLOR_HI;
   widget->text_color_lo    = UI_BGCOLOR_LO;
   widget->shadow_color     = UI_SHADOW_COLOR;

   widget->next             = boss->first;
   boss->first              = widget;
   return widget;
}

void widget_free(widget_t *widget, const widget_ops_t *ops)
{
   if (ops && ops->destroy)
   {
      ops->destroy(widget);
      return;
   }
   gui_object_free(&widget->object);
   free(widget->tip);
   free(widget);
}

surface_t *widget_surface(const widget_t *widget)
{
   return &widget->object.dialog->surface.image;
}

void widget_enable(widget_t *widget, bool enable)
{
   if (enable)
      gui_set_flags(&widget->object, GUI_ENABLED, true);
   else
      gui_clear_flags(&widget->object, GUI_ENABLED, true);
}

void widget_move(widget_t *widget, int x, int y)
{
   if (x == widget->object.x && y == widget->object.y)
      return;
   widget->object.x = x;
   widget->object.y = y;
   /* Something else may be where it was. */
   gui_set_dirty(&widget->object.dialog->object);
}

void widget_resize(widget_t *widget, int w, int h)
{
   if (w == widget->object.w && h == widget->object.h)
      return;
   widget->object.w = w;
   widget->object.h = h;
   gui_set_dirty(&widget->object.dialog->object);
}

void widget_set_focus(widget_t *widget, bool has_focus)
{
   if (widget->has_focus == has_focus)
      return;
   widget->has_focus = has_focus;
   if (has_focus)
      gui_set_flags(&widget->object, GUI_HIGHLIGHTED, true);
   else
      gui_clear_flags(&widget->object, GUI_HIGHLIGHTED, true);
   if (widget->ops->focus_changed)
      widget->ops->focus_changed(widget, has_focus);
}

bool widget_wants_focus(const widget_t *widget)
{
   if (widget->ops->wants_focus)
      return widget->ops->wants_focus(widget);
   return (widget->object.flags & GUI_RETAIN_FOCUS) != 0;
}

int widget_width(const widget_t *widget)
{
   return widget->ops->width ? widget->ops->width(widget) : widget->object.w;
}

void widget_send(const widget_t *widget, int cmd, int data)
{
   if (widget->target && cmd)
      gui_command(widget->target, cmd, data, widget->id);
}

/* -- What they do by default ------------------------------------------------ */

void widget_default_mouse_entered(widget_t *widget)
{
   if (widget_is_enabled(widget))
      gui_set_flags(&widget->object, GUI_HIGHLIGHTED | GUI_MOUSE_FOCUS, true);
}

void widget_default_mouse_left(widget_t *widget)
{
   if (widget_is_enabled(widget))
      gui_clear_flags(&widget->object, GUI_HIGHLIGHTED | GUI_MOUSE_FOCUS, true);
}

void widget_default_tick(widget_t *widget)
{
   widget_t *child;

   if (!widget_is_enabled(widget))
      return;
#ifndef RETRON77
   if (widget->ops->wants_tip ? widget->ops->wants_tip(widget) : widget_default_wants_tip(widget))
      tip_request(&widget->object.dialog->tip);
#endif
   for (child = widget->object.first; child; child = child->next)
      widget_tick(child);
}

bool widget_default_has_tip(const widget_t *widget)
{
   return *gui_text(widget->tip) || widget->tip_events[0] != EVENT_NoType;
}

bool widget_default_wants_tip(const widget_t *widget)
{
   return (widget->object.flags & GUI_MOUSE_FOCUS) &&
      (widget->ops->has_tip ? widget->ops->has_tip(widget) : widget_default_has_tip(widget));
}

/* The keys of both events */
static void describe_keys(const widget_t *widget, char *text, size_t size)
{
   static const char shift[]        = "-Shift";
   const keyboard_input_t *keyboard = &widget->object.dialog->stack->app->events.keyboard;
   char second[256];
   const char *start;

   keyboard_describe(keyboard, widget->tip_events[0], widget->tip_mode, text, size);
   keyboard_describe(keyboard, widget->tip_events[1], widget->tip_mode, second, sizeof(second));
   if (*text && *second)
   {
      /* Only one text if they are the same key with and without Shift */
      if ((start = compat_strcasestr(text, shift)))
      {
         size_t before = start - text;
         const char *after = start + sizeof(shift) - 1;

         if (!strncmp(second, text, before) && !strcmp(second + before, after))
         {
            char both[256];

            snprintf(both, sizeof(both), "%.*s[%s]%s", (int)before, text, shift, after);
            strlcpy(text, both, size);
            return;
         }
      }
      strlcat(text, ", ", size);
   }
   strlcat(text, second, size);
}

void widget_default_tip(const widget_t *widget, char *text, size_t size)
{
   const char *tip = gui_text(widget->tip);
   char keys[512];

   describe_keys(widget, keys, sizeof(keys));
   if (!*keys)
      strlcpy(text, tip, size);
   else if (!*tip)
      snprintf(text, size, "(%s)", keys);
   else
      snprintf(text, size, "%s%c(%s)", tip,
            strlen(tip) + strlen(keys) + 3 <= TIP_COLUMNS ? ' ' : '\n', keys);
}

void widget_set_tip(widget_t *widget, const char *text, int event1, int event2, int mode)
{
   if (text)
      gui_set_text(&widget->tip, text);
   widget->tip_events[0] = event1;
   widget->tip_events[1] = event2;
   widget->tip_mode      = mode;
}

void widget_get_tip(const widget_t *widget, int x, int y, char *text, size_t size)
{
   if (widget->ops->tip)
      widget->ops->tip(widget, x, y, text, size);
   else
      widget_default_tip(widget, text, size);
}

void widget_tick(widget_t *widget)
{
   if (widget->ops->tick)
      widget->ops->tick(widget);
   else
      widget_default_tick(widget);
}

void widget_load(widget_t *widget)
{
   if (widget->ops->load)
      widget->ops->load(widget);
}

bool widget_event(widget_t *widget, int event)
{
   return widget->ops->event && widget->ops->event(widget, event);
}

bool widget_key_down(widget_t *widget, int key, int modifiers)
{
   return widget->ops->key_down && widget->ops->key_down(widget, key, modifiers);
}

void widget_mouse_entered(widget_t *widget)
{
   if (widget->ops->mouse_entered)
      widget->ops->mouse_entered(widget);
   else
      widget_default_mouse_entered(widget);
}

void widget_mouse_left(widget_t *widget)
{
   if (widget->ops->mouse_left)
      widget->ops->mouse_left(widget);
   else
      widget_default_mouse_left(widget);
}

/* Itself, then the ones inside */
void widget_draw(widget_t *widget)
{
   gui_object_t *object = &widget->object;

   if (!gui_is_visible(object) || !gui_is_visible(widget->boss))
      return;

   if (object->is_dirty)
   {
      surface_t *surface  = widget_surface(widget);
      bool is_highlighted = (object->flags & GUI_HIGHLIGHTED) != 0;
      bool has_border     = (object->flags & GUI_BORDER) != 0;
      int old_x           = object->x;
      int old_y           = object->y;

      /* It has its place in the dialog while it is drawn. */
      object->x = gui_abs_x(object);
      object->y = gui_abs_y(object);

      if (object->flags & GUI_CLEARS_BG)
      {
         int border = has_border ? 1 : 0;
         int x      = object->x + border;
         int y      = object->y + border;
         int w      = object->w - 2 * border;
         int h      = object->h - 2 * border;

         if (object->flags & GUI_NO_BG)
            surface_clear(surface, x, y, w, h);
         else
            surface_fill(surface, x, y, w, h, is_highlighted && widget_is_enabled(widget) ?
                  widget->bg_color_hi : widget->bg_color);
      }
      if (has_border)
      {
         surface_draw_frame(surface, object->x, object->y, object->w, object->h,
               is_highlighted && widget_is_enabled(widget) ? UI_WID_COLOR_HI : UI_COLOR, false);
         object->x += 4;
         object->y += 4;
         object->w -= 8;
         object->h -= 8;
      }

      if (widget->ops->draw)
         widget->ops->draw(widget, is_highlighted);

      if (has_border)
      {
         object->w += 8;
         object->h += 8;
      }
      object->x = old_x;
      object->y = old_y;
   }
   object->is_dirty = false;
   gui_draw_chain(object);
}

/* -- Several of them ------------------------------------------------------- */

widget_t *widget_find_in_chain(widget_t *first, int x, int y)
{
   for (; first; first = first->next)
   {
      const gui_object_t *object = &first->object;

      if (x >= object->x && x < object->x + object->w && y >= object->y &&
            y < object->y + object->h)
         return first->ops->find ? first->ops->find(first, x - object->x, y - object->y) : first;
   }
   return NULL;
}

void widget_set_chain_dirty(widget_t *first)
{
   for (; first; first = first->next)
      gui_set_dirty(&first->object);
}

static void draw_focus(const widget_t *widget, uint32_t color, bool is_dashed)
{
   surface_draw_frame(widget_surface(widget), gui_abs_x(&widget->object) - 1,
         gui_abs_y(&widget->object) - 1, widget_width(widget) + 2, widget->object.h + 2, color,
         is_dashed);
}

widget_t *widget_focus_in_list(gui_object_t *object, const widget_t *widget, int direction,
      bool has_events)
{
   const widget_list_t *list = &object->focus;
   widget_t *focused;
   int pos                   = -1;
   int i;

   for (i = 0; i < list->count; i++)
   {
      widget_t *w = list->items[i];

      if (w == widget)
         pos = i;
      if (w->has_focus)
      {
         if (has_events)
            widget_set_focus(w, false);
         else
            w->has_focus = false;
         draw_focus(w, UI_DLG_COLOR, false);
      }
   }
   if (pos < 0)
      return NULL;

   if (direction)
   {
      int old = pos;

      do
         pos = (pos + (direction < 0 ? list->count - 1 : 1)) % list->count;
      while (pos != old && !widget_is_enabled(list->items[pos]));
   }

   focused = list->items[pos];
   if (has_events)
      widget_set_focus(focused, true);
   else
   {
      focused->has_focus = true;
      gui_set_flags(&focused->object, GUI_HIGHLIGHTED, true);
   }
   draw_focus(focused, UI_WID_FRAME_COLOR, true);
   return focused;
}
