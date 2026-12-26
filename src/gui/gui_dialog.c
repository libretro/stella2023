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

#include "gui_dialog.h"
#include "platform_sdl.h"
#include "stella_keys.h"

int dialog_button_width(const dialog_t *dialog, const char *text)
{
   return (int)(font_text_width(dialog->font, text, strlen(text)) +
         dialog->font->maxwidth * 2.5);
}

/* -- Opening and closing ----------------------------------------------------- */

void *dialog_new(app_dialogs_t *stack, size_t size, const dialog_ops_t *ops,
      const font_desc_t *font, const char *title, int x, int y, int w, int h)
{
   dialog_t *dialog = (dialog_t*)calloc(1, size);

   if (!dialog)
      abort();
   dialog->object.dialog = dialog;
   dialog->object.x      = x;
   dialog->object.y      = y;
   dialog->object.w      = w;
   dialog->object.h      = h;
   dialog->object.flags  = GUI_ENABLED | GUI_BORDER | GUI_CLEARS_BG;
   dialog->ops           = ops;
   dialog->stack         = stack;
   dialog->font          = font;
   dialog_set_title(dialog, title);
   tip_init(&dialog->tip, dialog, font);
   return dialog;
}

void dialog_clear(dialog_t *dialog)
{
   int i;
   int page;

   gui_free_children(&dialog->object);
   for (i = 0; i < dialog->num_tab_groups; i++)
   {
      for (page = 0; page < dialog->tab_groups[i].count; page++)
         widget_list_free(&dialog->tab_groups[i].pages[page].list);
      free(dialog->tab_groups[i].pages);
   }
   free(dialog->tab_groups);
   dialog->tab_groups     = NULL;
   dialog->num_tab_groups = 0;
   widget_list_clear(&dialog->object.focus);
   widget_list_clear(&dialog->own);
   widget_list_clear(&dialog->buttons);
   dialog->hovered        = NULL;
   dialog->focused        = NULL;
   dialog->dragged        = NULL;
   dialog->default_button = NULL;
   dialog->extra_button   = NULL;
   dialog->ok_button      = NULL;
   dialog->cancel_button  = NULL;
   dialog->help_button    = NULL;
}

void dialog_free(dialog_t *dialog)
{
   dialog_clear(dialog);
   gui_object_free(&dialog->object);
   widget_list_free(&dialog->own);
   widget_list_free(&dialog->buttons);
   tip_free(&dialog->tip);
   if (dialog->has_surface)
      video_surface_free(&dialog->surface);
   if (dialog->has_shade)
      video_surface_free(&dialog->shade);
   free(dialog->title);
   free(dialog);
}

void dialog_set_title(dialog_t *dialog, const char *title)
{
   gui_set_text(&dialog->title, title);
   dialog->object.h -= dialog->title_h;
   dialog->title_h   = *title ? (int)(dialog_line_height(dialog) * 1.25) : 0;
   dialog->object.h += dialog->title_h;
}

void dialog_set_size(dialog_t *dialog, int w, int h, int max_w, int max_h)
{
   dialog->max_w    = w;
   dialog->max_h    = h;
   dialog->object.w = w < max_w ? w : max_w;
   dialog->object.h = h < max_h ? h : max_h;
}

bool dialog_get_bounds(const dialog_t *dialog, int *w, int *h)
{
   const display_t *display  = &dialog->stack->app->display;
   const video_rect_t *image = &display->mode.image;
   int scale                 = display_get_scale(display);

   if (image->w <= DISPLAY_MIN_WIDTH || image->h <= DISPLAY_MIN_HEIGHT)
   {
      *w = image->w / scale;
      *h = image->h / scale;
      return false;
   }
   *w = (int)(0.95 * image->w / scale);
   *h = (int)(0.95 * image->h / scale);
   return true;
}

bool dialog_should_resize(const dialog_t *dialog, int *w, int *h)
{
   const gui_object_t *object = &dialog->object;

   dialog_get_bounds(dialog, w, h);
   return object->w > *w || object->h > *h ||
      (object->w < *w && object->w < dialog->max_w) ||
      (object->h < *h && object->h < dialog->max_h);
}

/* Several dialogs that are shown are a bit apart. */
void dialog_place_at(dialog_t *dialog, int position)
{
   const settings_t *settings = &dialog->stack->app->settings;
   const display_mode_t *mode = &dialog->stack->app->display.mode;
   video_rect_t *dst          = &dialog->surface.dst;
   double overscan            = settings_get_bool(settings, "fullscreen") ?
      settings_get_int(settings, "tia.fs_overscan") / 200.0 : 0.0;
   int room_x                 = mode->width - dst->w;
   int room_y                 = mode->height - dst->h;
   int gap_x                  = (int)((mode->width >> 6) * dialog->layer + mode->width * overscan);
   int gap_y                  = (int)((mode->width >> 6) * dialog->layer + mode->height * overscan);

   if (position < 1 || position > 4)
   {
      dst->x = room_x >> 1;
      dst->y = room_y >> 1;
      return;
   }
   if (room_x < 0)
      room_x = 0;
   if (room_y < 0)
      room_y = 0;
   if (gap_x > room_x)
      gap_x = room_x;
   if (gap_y > room_y)
      gap_y = room_y;
   dst->x = position == 1 || position == 4 ? gap_x : room_x - gap_x;
   dst->y = position == 1 || position == 2 ? gap_y : room_y - gap_y;
}

void dialog_default_place(dialog_t *dialog)
{
   dialog_place_at(dialog, settings_get_int(&dialog->stack->app->settings, "dialogpos"));
}

static void place(dialog_t *dialog)
{
   if (dialog->ops->place)
      dialog->ops->place(dialog);
   else
      dialog_default_place(dialog);
}

/* -- The order of the focus -------------------------------------------------- */

static void retain_focus(const widget_list_t *list)
{
   int i;

   for (i = 0; i < list->count; i++)
      gui_set_flags(&list->items[i]->object, GUI_RETAIN_FOCUS, true);
}

void dialog_add_focus(dialog_t *dialog, widget_t *widget)
{
   if (!widget)
      return;
   gui_set_flags(&widget->object, GUI_RETAIN_FOCUS, true);
   widget_list_add(&dialog->own, widget);
}

int dialog_add_focus_list(dialog_t *dialog, const widget_list_t *list)
{
   retain_focus(list);
   widget_list_append(&dialog->own, list);
   widget_list_clear(&dialog->object.focus);
   widget_list_append(&dialog->object.focus, &dialog->own);
   return dialog->object.focus.count;
}

int dialog_add_tab_focus_list(dialog_t *dialog, const widget_list_t *list, const tabs_t *tabs,
      int tab)
{
   tabs_focus_t *group;

   if (!tabs || tabs->widget.id >= dialog->num_tab_groups)
      return 0;
   retain_focus(list);
   group = &dialog->tab_groups[tabs->widget.id];
   if (tab >= group->count)
   {
      tab_focus_t *pages = (tab_focus_t*)realloc(group->pages, (tab + 1) * sizeof(*pages));

      if (!pages)
         abort();
      memset(pages + group->count, 0, (tab + 1 - group->count) * sizeof(*pages));
      group->pages = pages;
      group->count = tab + 1;
   }
   widget_list_append(&group->pages[tab].list, list);
   if (list->count)
      group->pages[tab].widget = list->items[0];
   return group->count;
}

void dialog_add_tabs(dialog_t *dialog, tabs_t *tabs)
{
   int old    = dialog->num_tab_groups;
   int count  = (tabs->widget.id > old ? tabs->widget.id : old) + 1;
   tabs_focus_t *groups = (tabs_focus_t*)realloc(dialog->tab_groups, count * sizeof(*groups));

   if (!groups)
      abort();
   memset(groups + old, 0, (count - old) * sizeof(*groups));
   groups[count - 1].tabs = tabs;
   dialog->tab_groups     = groups;
   dialog->num_tab_groups = count;
}

static void save_tab_focus(tabs_focus_t *group, widget_t *widget)
{
   if (group->current < group->count &&
         widget_list_find(&group->pages[group->current].list, widget) >= 0)
      group->pages[group->current].widget = widget;
}

/* 'group' is where another tab is shown now, or -1 */
static void build_focus_list(dialog_t *dialog, int group)
{
   widget_list_t *list = &dialog->object.focus;
   widget_t *focused   = NULL;
   int i;

   if (group >= 0 && group < dialog->num_tab_groups && dialog->tab_groups[group].tabs)
   {
      tabs_focus_t *tabs = &dialog->tab_groups[group];

      save_tab_focus(tabs, dialog->focused);
      tabs->current = tabs->tabs->active;
      if (tabs->current >= 0 && tabs->current < tabs->count)
         focused = tabs->pages[tabs->current].widget;
      dialog->tab_group = group;
   }

   widget_list_clear(list);
   for (i = 0; i < dialog->num_tab_groups; i++)
   {
      const tabs_focus_t *tabs = &dialog->tab_groups[i];

      if (tabs->tabs && tabs->tabs->active >= 0 && tabs->tabs->active < tabs->count)
         widget_list_append(list, &tabs->pages[tabs->tabs->active].list);
   }
   widget_list_append(list, &dialog->own);
   widget_list_append(list, &dialog->buttons);

   if (focused)
      dialog->focused = focused;
   else if (!dialog->focused && list->count)
      dialog->focused = list->items[0];
}

/* The tabs that the focus is in are those which are cycled. */
static void find_tab_group(dialog_t *dialog)
{
   int i;

   if (!dialog->focused)
      return;
   for (i = 0; i < dialog->num_tab_groups; i++)
      if (dialog->tab_groups[i].tabs &&
            dialog->focused->boss == &dialog->tab_groups[i].tabs->widget.object)
      {
         dialog->tab_group = i;
         return;
      }
}

static void move_focus(dialog_t *dialog, const widget_t *widget, int direction)
{
   dialog->focused = widget_focus_in_list(&dialog->object, widget, direction, true);
   find_tab_group(dialog);
}

void dialog_set_focus(dialog_t *dialog, const widget_t *widget)
{
   if (widget && widget != dialog->focused && widget_wants_focus(widget) &&
         widget_is_enabled(widget))
      move_focus(dialog, widget, 0);
}

void dialog_release_focus(dialog_t *dialog)
{
   int i;

   /* For the next time it is opened */
   if (dialog->focused)
      for (i = 0; i < dialog->num_tab_groups; i++)
         save_tab_focus(&dialog->tab_groups[i], dialog->focused);
}

static bool cycle_tab(dialog_t *dialog, int direction)
{
   if (dialog->tab_group >= dialog->num_tab_groups ||
         !dialog->tab_groups[dialog->tab_group].tabs)
      return false;
   tabs_cycle(dialog->tab_groups[dialog->tab_group].tabs, direction);
   return true;
}

/* -- Opening ----------------------------------------------------------------- */

void dialog_open(dialog_t *dialog)
{
   app_t *app               = dialog->stack->app;
   video_surface_t *surface = &dialog->surface;
   int w                    = dialog->object.w;
   int h                    = dialog->object.h;
   int scale                = display_get_scale(&app->display);
   int i;

   if (!dialog->has_surface)
   {
      if (!video_surface_init(surface, &app->display.video, w, h, VIDEO_NEAREST))
         abort();
      dialog->has_surface = true;
   }
   else if (w > surface->image.width || h > surface->image.height)
   {
      if (!video_surface_resize(surface, w, h))
         abort();
   }
   surface->src.w = w;
   surface->src.h = h;
   dialog->layer  = dialogs_push(dialog->stack, dialog);
   surface->dst.w = w * scale;
   surface->dst.h = h * scale;
   place(dialog);

   if (dialog->num_tab_groups)
   {
      for (i = 0; i < dialog->num_tab_groups; i++)
         if (dialog->tab_groups[i].tabs)
            build_focus_list(dialog, dialog->tab_groups[i].tabs->widget.id);
   }
   else
      build_focus_list(dialog, -1);

   /* This may already draw, or change the focus. */
   if (dialog->ops->load)
      dialog->ops->load(dialog);
   dialog->is_visible = true;
}

void dialog_close(dialog_t *dialog)
{
   if (dialog->hovered)
   {
      widget_mouse_left(dialog->hovered);
      dialog->hovered = NULL;
   }
   dialog_release_focus(dialog);
   dialog->is_visible = false;
   app_dialogs_close(dialog->stack);
}

/* -- Help -------------------------------------------------------------------- */

static bool get_help(const dialog_t *dialog, char *url, size_t size)
{
   if (dialog->focused && gui_help_url(&dialog->focused->object, url, size))
      return true;
   if (dialog->tab_group < dialog->num_tab_groups)
   {
      const tabs_t *tabs = dialog->tab_groups[dialog->tab_group].tabs;

      if (tabs)
      {
         const widget_t *page = tabs->active >= 0 ? tabs->tabs[tabs->active].parent : NULL;

         if ((page && gui_help_url(&page->object, url, size)) ||
               gui_help_url(&tabs->widget.object, url, size))
            return true;
      }
   }
   return gui_help_url(&dialog->object, url, size);
}

void dialog_update_help(dialog_t *dialog)
{
#ifndef RETRON77
   char url[512];

   if (!*gui_text(dialog->title))
      return;
   if (!dialog->help_button)
   {
      double w = dialog->font->maxwidth * 3.5;
      char keys[256];
      char text[320];
      button_t *button = button_new(&dialog->object, dialog->font, (int)(dialog->object.w - w),
            0, (int)(w + 0.5), dialog_button_height(dialog), "?", GUI_COMMAND_HELP, false);
      widget_t *widget = &button->text.widget;

      keyboard_describe(&dialog->stack->app->events.keyboard, EVENT_UIHelp, EVENT_MODE_MENU,
            keys, sizeof(keys));
      snprintf(text, sizeof(text), "Click or press %s for help.", keys);
      widget_set_tip(widget, text, EVENT_NoType, EVENT_NoType, EVENT_MODE_EMULATION);
      widget->bg_color    = UI_COLOR_TITLE_BAR;
      widget->text_color  = UI_COLOR_TITLE_TEXT;
      dialog->help_button = button;
   }
   if (get_help(dialog, url, sizeof(url)) && platform_can_open_url())
      gui_clear_flags(&dialog->help_button->text.widget.object, GUI_INVISIBLE, true);
   else
      gui_set_flags(&dialog->help_button->text.widget.object, GUI_INVISIBLE, true);
#else
   (void)dialog;
#endif
}

static void open_help(const dialog_t *dialog)
{
   char url[512];

   if (get_help(dialog, url, sizeof(url)) && !platform_open_url(url))
      fprintf(stderr, "error opening URL %s\n", url);
}

/* -- Drawing ----------------------------------------------------------------- */

void dialog_default_draw(dialog_t *dialog)
{
   gui_object_t *obj  = &dialog->object;
   surface_t *surface = &dialog->surface.image;

   if (!dialog->is_visible)
      return;
   if (obj->is_dirty)
   {
      int title_h = dialog->title_h;

      if (obj->flags & GUI_CLEARS_BG)
      {
         if (obj->flags & GUI_NO_BG)
            surface_clear(surface, obj->x, obj->y + title_h, obj->w, obj->h - title_h);
         else
            surface_fill(surface, obj->x, obj->y + title_h, obj->w, obj->h - title_h,
                  UI_DLG_COLOR);
         if (title_h)
         {
            surface_fill(surface, obj->x, obj->y, obj->w, title_h, UI_COLOR_TITLE_BAR);
            gui_draw_text(surface, dialog->font, dialog->title,
                  obj->x + dialog_h_border(dialog), obj->y + dialog->font->height / 6,
                  font_text_width(dialog->font, dialog->title, strlen(dialog->title)),
                  UI_COLOR_TITLE_TEXT, TEXT_LEFT);
         }
      }
      else
         surface_clear(surface, 0, 0, surface->width, surface->height);
      if (obj->flags & GUI_BORDER)
         surface_draw_frame(surface, obj->x, obj->y, obj->w, obj->h, UI_COLOR, false);
      widget_set_chain_dirty(obj->first);
      obj->is_dirty = false;
   }
   gui_draw_chain(obj);

   /* Its frame may have been drawn over. */
   if (dialog->focused)
      dialog->focused = widget_focus_in_list(obj, dialog->focused, 0, false);
}

void dialog_redraw(dialog_t *dialog, bool all)
{
   if (!dialog->is_visible)
      return;
   if (all)
      gui_set_dirty(&dialog->object);
   place(dialog);
   if (dialog->ops->draw)
      dialog->ops->draw(dialog);
   else
      dialog_default_draw(dialog);
}

/* Nothing else than something small, such as a menu, is above it. */
static bool is_on_top(const dialog_t *dialog)
{
   const app_dialogs_t *stack = dialog->stack;
   int count                  = stack->count;

   return (count > 0 && stack->dialogs[count - 1] == dialog) ||
      (count > 1 && stack->dialogs[count - 2] == dialog &&
       stack->dialogs[count - 1]->has_no_shade);
}

void dialog_render(dialog_t *dialog)
{
   if (video_surface_render(&dialog->surface) && dialog->ops->rendered)
      dialog->ops->rendered(dialog);

   if (!is_on_top(dialog))
   {
      if (!dialog->has_shade)
      {
         if (!video_surface_init(&dialog->shade, &dialog->stack->app->display.video, 1, 1,
                  VIDEO_NEAREST))
            abort();
         dialog->has_shade              = true;
         dialog->shade.image.pixels[0]  = 0xff000000;
         dialog->shade.image.is_changed = true;
         dialog->shade.is_blended       = true;
         dialog->shade.alpha            = 25;
      }
      dialog->shade.dst = dialog->surface.dst;
      video_surface_render(&dialog->shade);
   }
   tip_render(&dialog->tip);
}

void dialog_default_tick(dialog_t *dialog)
{
   widget_t *widget;

   for (widget = dialog->object.first; widget; widget = widget->next)
      widget_tick(widget);
}

void dialog_tick(dialog_t *dialog)
{
   if (dialog->ops->tick)
      dialog->ops->tick(dialog);
   else
      dialog_default_tick(dialog);
}

/* -- What happens ------------------------------------------------------------- */

void dialog_default_command(dialog_t *dialog, int cmd, int data, int id)
{
   (void)data;
   switch (cmd)
   {
      case TABS_CHANGED:
         if (dialog->is_visible)
            build_focus_list(dialog, id);
         break;
      case GUI_COMMAND_CLOSE:
         dialog_close(dialog);
         break;
      case GUI_COMMAND_HELP:
         open_help(dialog);
         break;
      default:
         break;
   }
}

void dialog_command(dialog_t *dialog, int cmd, int data, int id)
{
   if (dialog->ops->command)
      dialog->ops->command(dialog, cmd, data, id);
   else
      dialog_default_command(dialog, cmd, data, id);
}

/* An event that is for the dialog, not for a widget */
static bool handle_event(dialog_t *dialog, int event, bool is_repeated)
{
   switch (event)
   {
      case EVENT_UITabPrev:
         return cycle_tab(dialog, -1);
      case EVENT_UITabNext:
         return cycle_tab(dialog, 1);
      case EVENT_UINavPrev:
      case EVENT_UINavNext:
         if (!dialog->focused || (dialog->focused->object.flags & GUI_WANTS_TAB))
            return false;
         move_focus(dialog, dialog->focused, event == EVENT_UINavPrev ? -1 : 1);
         return true;
      case EVENT_UIOK:
         if (!dialog->ok_button || !widget_is_enabled(dialog->ok_button) || is_repeated)
            return false;
         widget_event(dialog->ok_button, EVENT_UISelect);
         return true;
      case EVENT_UICancel:
         if (dialog->cancel_button && widget_is_enabled(dialog->cancel_button) && !is_repeated)
            widget_event(dialog->cancel_button, EVENT_UISelect);
         else if (!dialog->can_cancel)
            return false;
         else if (dialog->ops->cancel)
            dialog->ops->cancel(dialog);
         else
            dialog_close(dialog);
         return true;
      case EVENT_UIHelp:
         open_help(dialog);
         return true;
      default:
         return false;
   }
}

/* Whether it gets what happened itself, not the event that this is mapped to */
#define is_raw(widget, event) \
   (((widget)->object.flags & GUI_WANTS_RAW) || (event) == EVENT_NoType)

void dialog_default_text(dialog_t *dialog, char text)
{
   if (dialog->focused && dialog->focused->ops->text)
      dialog->focused->ops->text(dialog->focused, text);
}

void dialog_default_key_down(dialog_t *dialog, int key, int modifiers, bool is_repeated)
{
   widget_t *focused = dialog->focused;
   int event         = EVENT_NoType;
   bool is_handled   = false;

   tip_hide(&dialog->tip);
#ifdef RETRON77
   if (key == KBDK_F13)
      event = EVENT_UITabPrev;
   else if (key == KBDK_BACKSPACE)
      event = EVENT_UITabNext;
#endif
   if (event == EVENT_NoType)
      event = keyboard_find_event(&dialog->stack->app->events.keyboard, EVENT_MODE_MENU, key,
            modifiers);

   if (focused)
      is_handled = is_raw(focused, event) ? widget_key_down(focused, key, modifiers) :
         widget_event(focused, event);
   if (!is_handled)
      handle_event(dialog, event, is_repeated);
}

void dialog_default_key_up(dialog_t *dialog, int key, int modifiers)
{
   if (dialog->focused && dialog->focused->ops->key_up)
      dialog->focused->ops->key_up(dialog->focused, key, modifiers);
}

/* From the dialog to one of its widgets */
#define to_widget_x(dialog, widget, x) ((x) - (gui_abs_x(&(widget)->object) - (dialog)->object.x))
#define to_widget_y(dialog, widget, y) ((y) - (gui_abs_y(&(widget)->object) - (dialog)->object.y))

void dialog_default_mouse_down(dialog_t *dialog, int x, int y, enum mouse_button button,
      int clicks)
{
   widget_t *widget = widget_find_in_chain(dialog->object.first, x, y);

   dialog->dragged = widget;
   dialog_set_focus(dialog, widget);
   if (widget && widget->ops->mouse_down)
      widget->ops->mouse_down(widget, to_widget_x(dialog, widget, x),
            to_widget_y(dialog, widget, y), button, clicks);
}

void dialog_default_mouse_up(dialog_t *dialog, int x, int y, enum mouse_button button,
      int clicks)
{
   widget_t *widget = dialog->dragged;

   if (dialog->focused && !(dialog->focused->object.flags & GUI_RETAIN_FOCUS))
      dialog_release_focus(dialog);
   /* The dialog may be gone after that. */
   dialog->dragged = NULL;
   if (widget && widget->ops->mouse_up)
      widget->ops->mouse_up(widget, to_widget_x(dialog, widget, x),
            to_widget_y(dialog, widget, y), button, clicks);
}

void dialog_default_mouse_wheel(dialog_t *dialog, int x, int y, int direction)
{
   widget_t *widget = widget_find_in_chain(dialog->object.first, x, y);

   if (!widget)
      widget = dialog->focused;
   if (widget && widget->ops->mouse_wheel)
      widget->ops->mouse_wheel(widget, to_widget_x(dialog, widget, x),
            to_widget_y(dialog, widget, y), direction);
}

void dialog_default_mouse_moved(dialog_t *dialog, int x, int y)
{
   widget_t *widget;

   if (dialog->focused && !dialog->dragged)
   {
      int widget_x   = to_widget_x(dialog, dialog->focused, x);
      int widget_y   = to_widget_y(dialog, dialog->focused, y);
      bool is_inside;

      widget    = dialog->focused;
      is_inside = widget_x >= 0 && widget_x < widget->object.w && widget_y >= 0 &&
         widget_y < widget->object.h;
      if (is_inside && dialog->hovered != widget)
      {
         if (dialog->hovered)
            widget_mouse_left(dialog->hovered);
         dialog->hovered = widget;
         widget_mouse_entered(widget);
      }
      else if (!is_inside && dialog->hovered == widget)
      {
         dialog->hovered = NULL;
         widget_mouse_left(widget);
      }
      if (widget->ops->mouse_moved)
         widget->ops->mouse_moved(widget, widget_x, widget_y);
   }

   /* While a button is held, only the widget it was pressed on takes part. */
   widget = dialog->dragged ? dialog->dragged :
      widget_find_in_chain(dialog->object.first, x, y);
   if (dialog->hovered != widget)
   {
      if (dialog->hovered)
         widget_mouse_left(dialog->hovered);
      if (widget)
         widget_mouse_entered(widget);
      dialog->hovered = widget;
   }
   if (widget && (widget->object.flags & GUI_TRACK_MOUSE) && widget->ops->mouse_moved)
      widget->ops->mouse_moved(widget, to_widget_x(dialog, widget, x),
            to_widget_y(dialog, widget, y));

#ifndef RETRON77
   tip_move(&dialog->tip, dialog->hovered, x, y);
#endif
}

bool dialog_default_mouse_repeats(dialog_t *dialog, int x, int y, enum mouse_button button)
{
   widget_t *widget = widget_find_in_chain(dialog->object.first, x, y);

   return widget && widget->ops->mouse_repeats &&
      widget->ops->mouse_repeats(widget, to_widget_x(dialog, widget, x),
            to_widget_y(dialog, widget, y), button);
}

#define find_joy_event(dialog, stick, button, axis, dir, hat, hat_dir) \
   joysticks_find_event(&(dialog)->stack->app->events.joysticks, EVENT_MODE_MENU, stick, button, \
         axis, dir, hat, hat_dir)

void dialog_default_joy_down(dialog_t *dialog, int stick, int button, bool is_long)
{
   widget_t *focused = dialog->focused;

   if (focused && focused->ops->joy_down && is_raw(focused, find_joy_event(dialog, stick,
               button, JOY_NONE, JOY_DIR_NONE, JOY_NONE, JOY_HAT_CENTER)))
      focused->ops->joy_down(focused, stick, button, is_long);
}

void dialog_default_joy_up(dialog_t *dialog, int stick, int button)
{
   int event = find_joy_event(dialog, stick, button, JOY_NONE, JOY_DIR_NONE, JOY_NONE,
         JOY_HAT_CENTER);

   if (!handle_event(dialog, event, false) && dialog->focused)
   {
      widget_t *focused = dialog->focused;

      if (!is_raw(focused, event))
         widget_event(focused, event);
      else if (focused->ops->joy_up)
         focused->ops->joy_up(focused, stick, button);
   }
}

int dialog_default_axis_event(dialog_t *dialog, int stick, int axis, int dir, int button)
{
   return find_joy_event(dialog, stick, button, axis, dir, JOY_NONE, JOY_HAT_CENTER);
}

void dialog_default_joy_axis(dialog_t *dialog, int stick, int axis, int dir, int button)
{
   int event = dialog->ops->axis_event ?
      dialog->ops->axis_event(dialog, stick, axis, dir, button) :
      dialog_default_axis_event(dialog, stick, axis, dir, button);

   if (!handle_event(dialog, event, false) && dialog->focused)
   {
      widget_t *focused = dialog->focused;

      if (is_raw(focused, event))
      {
         if (focused->ops->joy_axis)
            focused->ops->joy_axis(focused, stick, axis, dir, button);
      }
      else if (dir != JOY_DIR_NONE)
         widget_event(focused, event);
   }
}

bool dialog_default_joy_hat(dialog_t *dialog, int stick, int hat, int dir, int button)
{
   int event = find_joy_event(dialog, stick, button, JOY_NONE, JOY_DIR_NONE, hat, dir);

   if (!handle_event(dialog, event, false) && dialog->focused)
   {
      widget_t *focused = dialog->focused;

      if (!is_raw(focused, event))
         return widget_event(focused, event);
      return focused->ops->joy_hat && focused->ops->joy_hat(focused, stick, hat, dir, button);
   }
   return true;
}

/* -- The buttons at the bottom ----------------------------------------------- */

static widget_t *add_button(dialog_t *dialog, widget_list_t *list, const font_desc_t *font,
      int x, int w, const char *text, int command)
{
   int h            = dialog_button_height(dialog);
   button_t *button = button_new(&dialog->object, font, x,
         dialog->object.h - h - dialog_v_border(dialog), w, h, text, command, false);

   if (list)
      widget_list_add(list, &button->text.widget);
   return &button->text.widget;
}

/* There is room for two of them. */
static int button_size(dialog_t *dialog, int w, const char *text, const char *other)
{
   int text_w  = dialog_button_width(dialog, text);
   int other_w = dialog_button_width(dialog, other);
   int all;

   if (w < text_w)
      w = text_w;
   if (w < other_w)
      w = other_w;
   all = dialog_h_border(dialog) * 2 + w * 2 + dialog_button_gap(dialog);
   if (dialog->object.w < all)
      dialog->object.w = all;
   return w;
}

void dialog_add_ok(dialog_t *dialog, widget_list_t *list, const font_desc_t *font,
      const char *ok, int button_w)
{
   button_w          = button_size(dialog, button_w, ok, "Cancel");
   dialog->ok_button = add_button(dialog, list, font, (dialog->object.w - button_w) / 2,
         button_w, ok, GUI_COMMAND_CLOSE);
}

void dialog_add_ok_cancel(dialog_t *dialog, widget_list_t *list, const font_desc_t *font,
      const char *ok, const char *cancel, bool is_ok_first, int button_w)
{
   int defaults_w = dialog_button_width(dialog, "Defaults");
   int left;
   int right;

   button_w = button_size(dialog, button_w < defaults_w ? defaults_w : button_w, ok, cancel);
   right    = dialog->object.w - button_w - dialog_h_border(dialog);
   left     = right - button_w - dialog_button_gap(dialog);
#ifndef BSPF_MACOS
   dialog->ok_button     = add_button(dialog, NULL, font, left, button_w, ok, GUI_COMMAND_OK);
   dialog->cancel_button = add_button(dialog, NULL, font, right, button_w, cancel,
         GUI_COMMAND_CLOSE);
#else
   dialog->cancel_button = add_button(dialog, NULL, font, left, button_w, cancel,
         GUI_COMMAND_CLOSE);
   dialog->ok_button     = add_button(dialog, NULL, font, right, button_w, ok, GUI_COMMAND_OK);
#endif
   widget_list_add(list, is_ok_first ? dialog->ok_button : dialog->cancel_button);
   widget_list_add(list, is_ok_first ? dialog->cancel_button : dialog->ok_button);
}

void dialog_add_defaults_ok_cancel(dialog_t *dialog, widget_list_t *list,
      const font_desc_t *font, const char *defaults, const char *extra, int extra_command,
      const char *ok, const char *cancel, bool is_ok_first)
{
   int button_w = dialog_button_width(dialog, defaults);
   int x        = dialog_h_border(dialog);

   if (extra && button_w < dialog_button_width(dialog, extra))
      button_w = dialog_button_width(dialog, extra);
   dialog->default_button = add_button(dialog, list, font, x, button_w, defaults,
         GUI_COMMAND_DEFAULTS);
   if (extra)
      dialog->extra_button = add_button(dialog, list, font,
            x + button_w + dialog_button_gap(dialog), button_w, extra, extra_command);
   dialog_add_ok_cancel(dialog, list, font, ok, cancel, is_ok_first, button_w);
}
