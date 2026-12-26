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

#include <string/stdstring.h>

#include "menu.h"

#define MAX_LINES 18

static const uint32_t up_arrow[] = {
   0x18, 0x18, 0x3c, 0x3c, 0x7e, 0x7e, 0xff, 0xff
};
static const uint32_t down_arrow[] = {
   0xff, 0xff, 0x7e, 0x7e, 0x3c, 0x3c, 0x18, 0x18
};
static const uint32_t up_arrow_large[] = {
   0x060, 0x060, 0x0f0, 0x0f0, 0x1f8, 0x1f8, 0x3fc, 0x3fc, 0x7fe, 0x7fe, 0xfff, 0xfff
};
static const uint32_t down_arrow_large[] = {
   0xfff, 0xfff, 0x7fe, 0x7fe, 0x3fc, 0x3fc, 0x1f8, 0x1f8, 0x0f0, 0x0f0, 0x060, 0x060
};

#define is_small(menu)    ((menu)->dialog.font->height < 24)
#define text_border(menu) (is_small(menu) ? 2 : 4)
#define last_first(menu)  ((menu)->count - (menu)->rows)

/* -- The items ---------------------------------------------------------------- */

void menu_clear(menu_t *menu)
{
   while (menu->count)
   {
      menu->count--;
      free(menu->items[menu->count].name);
      free(menu->items[menu->count].tag);
   }
   menu->dialog.object.w = menu->min_w;
}

void menu_add(menu_t *menu, const char *name, const char *tag)
{
   menu_item_t *item;
   int w = font_text_width(menu->dialog.font, name, strlen(name)) + text_border(menu) * 2 + 2;

   if (menu->count == menu->capacity)
   {
      int capacity       = menu->capacity * 2 + 8;
      menu_item_t *items = (menu_item_t*)realloc(menu->items, capacity * sizeof(*items));

      if (!items)
         abort();
      menu->items    = items;
      menu->capacity = capacity;
   }
   item       = &menu->items[menu->count++];
   item->name = NULL;
   item->tag  = NULL;
   gui_set_text(&item->name, name);
   gui_set_text(&item->tag, tag);
   if (w > menu->dialog.object.w)
      menu->dialog.object.w = w;
}

void menu_select(menu_t *menu, int index)
{
   menu->selected = index >= 0 && index < menu->count ? index : -1;
}

static bool select_tag(menu_t *menu, const char *tag)
{
   int i;

   for (i = 0; i < menu->count; i++)
      if (string_is_equal_noncase(gui_text(menu->items[i].tag), tag))
      {
         menu->selected = i;
         return true;
      }
   return false;
}

void menu_select_tag(menu_t *menu, const char *tag, const char *other)
{
   if (!*tag || !select_tag(menu, tag))
      select_tag(menu, other);
}

const char *menu_name(const menu_t *menu)
{
   return menu->selected >= 0 && menu->selected < menu->count ?
      gui_text(menu->items[menu->selected].name) : "";
}

const char *menu_tag(const menu_t *menu)
{
   return menu->selected >= 0 && menu->selected < menu->count ?
      gui_text(menu->items[menu->selected].tag) : "";
}

void menu_rename(menu_t *menu, const char *name)
{
   if (menu->selected >= 0 && menu->selected < menu->count)
      gui_set_text(&menu->items[menu->selected].name, name);
}

static void send(menu_t *menu)
{
   gui_command(menu->target, menu->command ? menu->command : MENU_SELECTED, menu->selected, -1);
}

bool menu_step_to(menu_t *menu, int index)
{
   if (menu_is_shown(menu) || index < 0 || index >= menu->count)
      return false;
   menu->selected = index;
   send(menu);
   return true;
}

bool menu_step(menu_t *menu, int direction)
{
   return menu_step_to(menu, menu->selected + direction);
}

/* -- Moving around ------------------------------------------------------------ */

static void mark(menu_t *menu, int line)
{
   if (menu->marked == line)
      return;
   menu->marked = line;
   gui_set_dirty(&menu->dialog.object);
}

static void scroll(menu_t *menu, int distance)
{
   int first = menu->first + distance;

   if (first > last_first(menu))
      first = last_first(menu);
   if (first < 0)
      first = 0;
   if (first == menu->first)
      return;
   menu->first = first;
   gui_set_dirty(&menu->dialog.object);
}

/* Both ends of the items that are shown */
#define top_line(menu)    ((menu)->can_scroll ? 1 : 0)
#define bottom_line(menu) (top_line(menu) + (menu)->rows - 1)

static void move(menu_t *menu, int direction)
{
   int line = menu->marked + direction;

   if (line >= top_line(menu) && line <= bottom_line(menu))
      mark(menu, line);
   else
      scroll(menu, direction);
}

static void move_to_end(menu_t *menu, bool is_last)
{
   scroll(menu, is_last ? menu->count : -menu->count);
   mark(menu, is_last ? bottom_line(menu) : top_line(menu));
}

static void move_page(menu_t *menu, int direction)
{
   if (menu->first == (direction < 0 ? 0 : last_first(menu)))
      move_to_end(menu, direction > 0);
   else
      scroll(menu, direction * menu->rows);
}

static void choose(menu_t *menu)
{
   int item = menu->first + menu->marked;

   if (menu->can_scroll)
   {
      if (menu->marked == 0 || menu->marked > menu->rows)
      {
         scroll(menu, menu->marked == 0 ? -1 : 1);
         return;
      }
      if (menu->is_scrolling)
         return;
      item--;
   }
   if (item >= menu->count)
      return;
   /* What is done then may open something else. */
   dialog_close(&menu->dialog);
   menu->selected = item;
   send(menu);
}

/* -- The dialog ---------------------------------------------------------------- */

void menu_show(menu_t *menu, int x, int y, int item)
{
   const display_t *display = &menu->dialog.stack->app->display;
   const video_rect_t *boss = &menu->target->dialog->surface.dst;
   int line_h               = font_line_height(menu->dialog.font);
   int lines                = (display->mode.image.h - 2) / line_h;
   int scale                = display_get_scale(display);

   menu->screen_x = boss->x + x * scale;
   menu->screen_y = boss->y + y * scale;
   if (menu->screen_x < boss->x || menu->screen_x >= boss->x + boss->w ||
         menu->screen_y < boss->y || menu->screen_y >= boss->y + boss->h)
      return;

   if (lines > MAX_LINES)
      lines = MAX_LINES;
   menu->can_scroll = menu->count > lines;
   if (!menu->can_scroll)
      lines = menu->count;
   menu->rows            = menu->can_scroll ? lines - 2 : lines;
   menu->is_scrolling    = false;
   menu->dialog.object.h = lines * line_h + 2;

   dialog_open(&menu->dialog);
   menu_select(menu, item);
   if (menu->selected >= 0)
   {
      int max     = last_first(menu);

      menu->first = menu->selected < max ? menu->selected : max;
      mark(menu, menu->selected - menu->first + top_line(menu));
   }
   else
   {
      /* It is where it was the last time. */
      if (menu->first > last_first(menu))
         menu->first = last_first(menu);
      if (menu->marked > bottom_line(menu))
         menu->marked = bottom_line(menu);
      if (menu->marked < top_line(menu))
         menu->marked = top_line(menu);
   }
}

/* Where the mouse was, but all of it has to be in the window */
static void menu_place(dialog_t *dialog)
{
   const menu_t *menu         = (const menu_t*)dialog;
   const display_mode_t *mode = &dialog->stack->app->display.mode;
   video_rect_t *dst          = &dialog->surface.dst;

   dst->x = menu->screen_x;
   dst->y = menu->screen_y;
   if (dst->x > mode->width - dst->w)
      dst->x = mode->width - dst->w;
   if (dst->y > mode->height - dst->h)
      dst->y = mode->height - dst->h;
   if (dst->x < 0)
      dst->x = 0;
   if (dst->y < 0)
      dst->y = 0;
}

static void draw_scroll_line(const menu_t *menu, surface_t *surface, const uint32_t *arrow, int y,
      bool is_active)
{
   const gui_object_t *obj = &menu->dialog.object;
   int size                = is_small(menu) ? 8 : 12;

   surface_draw_bitmap(surface, arrow, ((obj->w - obj->x) >> 1) - 4,
         (font_line_height(menu->dialog.font) >> 1) + y - 4, is_active ? UI_SCROLL_COLOR : UI_COLOR,
         size, size);
}

static void menu_draw(dialog_t *dialog)
{
   const menu_t *menu = (const menu_t*)dialog;
   gui_object_t *obj  = &dialog->object;
   surface_t *surface = &dialog->surface.image;
   int line_h         = font_line_height(dialog->font);
   int x              = obj->x + 1;
   int y              = obj->y + 1;
   int w              = obj->w - 2;
   int i;

   surface_fill(surface, x, y, w, obj->h - 2, UI_WID_COLOR);
   surface_draw_frame(surface, obj->x, obj->y, obj->w, obj->h, UI_TEXT_COLOR, false);
   if (menu->can_scroll)
   {
      surface_draw_hline(surface, x, y + line_h - 1, w + 2, UI_COLOR);
      draw_scroll_line(menu, surface, is_small(menu) ? up_arrow : up_arrow_large, y,
            menu->first > 0);
      y += line_h;
   }
   for (i = 0; i < menu->rows; i++)
   {
      bool is_marked = i == menu->marked - top_line(menu);

      if (is_marked)
         surface_fill(surface, x, y, w, line_h, UI_TEXT_COLOR_HI);
      gui_draw_text(surface, dialog->font, gui_text(menu->items[menu->first + i].name),
            x + text_border(menu), y + 2, w, is_marked ? UI_TEXT_COLOR_INV : UI_TEXT_COLOR,
            TEXT_LEFT);
      y += line_h;
   }
   if (menu->can_scroll)
   {
      surface_draw_hline(surface, x, y, w + 2, UI_COLOR);
      draw_scroll_line(menu, surface, is_small(menu) ? down_arrow : down_arrow_large, y,
            menu->first < last_first(menu));
   }
   obj->is_dirty = false;
}

/* -1 if it isn't inside */
static int line_at(const menu_t *menu, int x, int y)
{
   const gui_object_t *obj = &menu->dialog.object;

   if (x < 0 || x >= obj->w || y < 0 || y >= obj->h)
      return -1;
   return (y - 4) / font_line_height(menu->dialog.font);
}

static void menu_mouse_down(dialog_t *dialog, int x, int y, enum mouse_button button, int clicks)
{
   menu_t *menu = (menu_t*)dialog;
   int line     = line_at(menu, x, y);

   (void)clicks;
   if (button != MOUSE_BUTTON_LEFT)
      return;
   if (line < 0)
   {
      dialog_close(dialog);
      return;
   }
   menu->is_scrolling = menu->can_scroll && (line == 0 || line > menu->rows);
   choose(menu);
}

static void menu_mouse_moved(dialog_t *dialog, int x, int y)
{
   int line = line_at((menu_t*)dialog, x, y);

   if (line >= 0)
      mark((menu_t*)dialog, line);
}

static void menu_mouse_wheel(dialog_t *dialog, int x, int y, int direction)
{
   int lines = settings_get_int(&dialog->stack->app->settings, "mwheel");

   (void)x;
   (void)y;
   if (((menu_t*)dialog)->can_scroll)
      scroll((menu_t*)dialog, direction < 0 ? -lines : lines);
}

static bool menu_mouse_repeats(dialog_t *dialog, int x, int y, enum mouse_button button)
{
   (void)dialog;
   (void)x;
   (void)y;
   (void)button;
   return true;
}

static void menu_event(dialog_t *dialog, int event)
{
   menu_t *menu = (menu_t*)dialog;

   switch (event)
   {
      case EVENT_UISelect:
         choose(menu);
         break;
      case EVENT_UIUp:
      case EVENT_UILeft:
         move(menu, -1);
         break;
      case EVENT_UIDown:
      case EVENT_UIRight:
         move(menu, 1);
         break;
      case EVENT_UIPgUp:
         move_page(menu, -1);
         break;
      case EVENT_UIPgDown:
         move_page(menu, 1);
         break;
      case EVENT_UIHome:
         move_to_end(menu, false);
         break;
      case EVENT_UIEnd:
         move_to_end(menu, true);
         break;
      case EVENT_UICancel:
      case EVENT_UIOK:
         dialog_close(dialog);
         break;
      default:
         break;
   }
}

static void menu_key_down(dialog_t *dialog, int key, int modifiers, bool is_repeated)
{
   (void)is_repeated;
   menu_event(dialog, keyboard_find_event(&dialog->stack->app->events.keyboard, EVENT_MODE_MENU,
            key, modifiers));
}

static void joy_event(dialog_t *dialog, int stick, int button, int axis, int axis_dir, int hat,
      int hat_dir)
{
   menu_event(dialog, joysticks_find_event(&dialog->stack->app->events.joysticks,
            EVENT_MODE_MENU, stick, button, axis, axis_dir, hat, hat_dir));
}

static void menu_joy_up(dialog_t *dialog, int stick, int button)
{
   joy_event(dialog, stick, button, JOY_NONE, JOY_DIR_NONE, JOY_NONE, JOY_HAT_CENTER);
}

static void menu_joy_axis(dialog_t *dialog, int stick, int axis, int dir, int button)
{
   if (dir != JOY_DIR_NONE)
      joy_event(dialog, stick, button, axis, dir, JOY_NONE, JOY_HAT_CENTER);
}

static bool menu_joy_hat(dialog_t *dialog, int stick, int hat, int dir, int button)
{
   joy_event(dialog, stick, button, JOY_NONE, JOY_DIR_NONE, hat, dir);
   return true;
}

static void menu_destroy(dialog_t *dialog)
{
   menu_free((menu_t*)dialog);
}

static const dialog_ops_t menu_ops =
{
   menu_destroy, NULL, menu_place, menu_draw, NULL, NULL, NULL, NULL, NULL,
   menu_event, NULL, menu_key_down, NULL,
   menu_mouse_down, NULL, menu_mouse_moved, menu_mouse_wheel, menu_mouse_repeats,
   NULL, menu_joy_up, menu_joy_axis, menu_joy_hat, NULL
};

menu_t *menu_new(gui_object_t *boss, const font_desc_t *font, int command, int min_w)
{
   menu_t *menu = (menu_t*)dialog_new(boss->dialog->stack, sizeof(*menu), &menu_ops, font, "",
         0, 0, min_w, 1);

   menu->dialog.has_no_shade = true;
   menu->target              = boss;
   menu->command             = command;
   menu->min_w               = min_w;
   menu->selected            = -1;
   return menu;
}

void menu_free(menu_t *menu)
{
   if (!menu)
      return;
   menu_clear(menu);
   free(menu->items);
   dialog_free(&menu->dialog);
}
