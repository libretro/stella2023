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

#include "lists.h"
#include "stella_keys.h"

/* -- Texts ---------------------------------------------------------------------- */

static void *grow(void *memory, size_t count, size_t size)
{
   if (!(memory = realloc(memory, count * size)))
      abort();
   return memory;
}

void texts_free(texts_t *texts)
{
   free(texts->data);
   free(texts->starts);
   memset(texts, 0, sizeof(*texts));
}

static size_t store(texts_t *texts, const char *text)
{
   size_t start = texts->size;
   size_t size  = strlen(text) + 1;

   if (start + size > texts->capacity)
   {
      texts->capacity = (start + size) * 2;
      texts->data     = (char*)grow(texts->data, texts->capacity, 1);
   }
   memcpy(texts->data + start, text, size);
   texts->size = start + size;
   return start;
}

void texts_add(texts_t *texts, const char *text)
{
   if (texts->count == texts->max_count)
   {
      texts->max_count = texts->max_count * 2 + 32;
      texts->starts    = (size_t*)grow(texts->starts, texts->max_count, sizeof(*texts->starts));
   }
   texts->starts[texts->count++] = store(texts, text);
}

void texts_replace(texts_t *texts, int index, const char *text)
{
   char *old = texts_get(texts, index);

   if (strlen(text) <= strlen(old))
      strcpy(old, text);
   else
      texts->starts[index] = store(texts, text);
}

/* -- What is selected and shown --------------------------------------------------- */

#define list_widget(list) (&(list)->edit.widget)
#define list_count(list)  ((list)->texts.count)

static void set_first(list_t *list, int first)
{
   if (first > list_count(list) - list->rows)
      first = list_count(list) - list->rows;
   list->first = first < 0 ? 0 : first;
}

static void update_bar(list_t *list)
{
   int old;

   if (!list->bar)
      return;
   old            = list->bar->pos;
   list->bar->pos = list->first;
   scroll_bar_update(list->bar);
   widget_set_dirty(list_widget(list));
   if (old != list->first)
      widget_send(list_widget(list), LIST_SCROLLED, list->first);
}

/* Only as far as it has to be */
static void show_item(list_t *list, int index)
{
   int first = list->first;

   if (index < first)
      first = index;
   else if (index >= first + list->rows)
      first = index - list->rows + 1;
   set_first(list, first);
   update_bar(list);
}

static void cancel(list_t *list)
{
   if (list->edit.is_editing)
      list->edit.edit_ops->cancel(&list->edit);
}

void list_update(list_t *list)
{
   set_first(list, list->first);
   if (list->selected >= list_count(list))
      list->selected = list_count(list) - 1;
   if (list->selected < 0)
      list->selected = 0;

   if (list->bar)
   {
      list->bar->count    = list_count(list);
      list->bar->per_page = list->rows;
      list->bar->pos      = list->first;
      scroll_bar_update(list->bar);
      widget_send(list_widget(list), LIST_SCROLLED, list->first);
   }
   list->edit.edit_ops->cancel(&list->edit);
   widget_set_dirty(list_widget(list));
}

void list_set_height(list_t *list, int h)
{
   widget_resize(list_widget(list), list_widget(list)->object.w, h);
   if (list->bar)
      widget_resize(&list->bar->widget, list->bar->widget.object.w, h);
   list->rows = (h - 2) / list->row_h;
   list_update(list);
}

int list_width(const widget_t *widget)
{
   return widget->object.w + scroll_bar_width(widget->font);
}

void list_select(list_t *list, int index)
{
   widget_set_dirty(list_widget(list));
   if (index < 0 || index >= list_count(list) || !widget_is_enabled(list_widget(list)))
      return;
   cancel(list);
   list->selected = index;
   widget_send(list_widget(list), LIST_SELECTED, index);
   list->first    = list->selected - list->rows / 2;
   show_item(list, list->selected);
}

void list_select_text(list_t *list, const char *text)
{
   int i;

   for (i = 0; *text && i < list_count(list); i++)
      if (!strcmp(texts_get(&list->texts, i), text))
      {
         list_select(list, i);
         return;
      }
   list_select(list, 0);
}

void list_highlight(list_t *list, int index)
{
   if (index < -1 || index >= list_count(list) || !widget_is_enabled(list_widget(list)))
      return;
   cancel(list);
   list->highlighted = index;
   /* A new page only if the end of this one is reached */
   if (!list->first)
      list->first = index;
   else if (index == list->first + list->rows)
      list->first += list->rows;
   show_item(list, index);
}

void list_scroll_to(list_t *list, int index)
{
   if (index >= list_count(list))
      index = list_count(list) - 1;
   if (index < 0)
      index = 0;
   if (index == list->first)
      return;
   list->first = index;
   update_bar(list);
}

void list_scroll_to_end(list_t *list)
{
   show_item(list, list_count(list));
}

/* -- Changing a text ---------------------------------------------------------------- */

static void list_start(edit_t *edit)
{
   list_t *list = (list_t*)edit;

   if (!edit->is_editable || edit->is_editing || list->selected < 0 ||
         list->selected >= list_count(list))
      return;
   edit->is_editing = true;
   edit_set(edit, texts_get(&list->texts, list->selected));
   edit_default_start(edit);
}

static void list_accept(edit_t *edit)
{
   list_t *list = (list_t*)edit;

   if (!edit->is_editing)
      return;
   edit->is_editing = false;
   texts_replace(&list->texts, list->selected, edit->text);
   widget_send(&edit->widget, LIST_DATA_CHANGED, list->selected);
   edit_default_accept(edit);
}

static void list_cancel(edit_t *edit)
{
   edit->is_editing = false;
   edit_default_cancel(edit);
}

/* Of the line that is selected */
static void list_rect(const edit_t *edit, video_rect_t *rect)
{
   const list_t *list = (const list_t*)edit;
   int y              = (list->selected - list->first) * list->row_h;

   rect->x = edit_border(edit->widget.font);
   rect->y = 1 + (y < 0 ? 0 : y);
   rect->w = edit->widget.object.w - 2 * rect->x;
   rect->h = list->row_h - 1;
}

static const edit_ops_t list_edit_ops =
{
   list_rect, list_start, list_accept, list_cancel
};

/* -- What happens ------------------------------------------------------------------- */

static int index_at(const list_t *list, int y)
{
   return (y - 1) / list->row_h + list->first;
}

static void list_mouse_down(widget_t *widget, int x, int y, enum mouse_button button,
      int clicks)
{
   list_t *list = (list_t*)widget;
   int index    = index_at(list, y);

   (void)x;
   (void)button;
   (void)clicks;
   if (!widget_is_enabled(widget))
      return;
   list->edit.selection = 0;
   if (index >= list_count(list) || index == list->selected)
      return;
   cancel(list);
   list->selected = index;
   widget_send(widget, LIST_SELECTED, index);
   widget_set_dirty(widget);
}

static void list_mouse_up(widget_t *widget, int x, int y, enum mouse_button button, int clicks)
{
   list_t *list = (list_t*)widget;

   (void)x;
   (void)button;
   if (clicks != 2 || list->selected != index_at(list, y))
      return;
   widget_send(widget, LIST_DOUBLE_CLICKED, list->selected);
   if (list->edit.is_editable && !list->edit.is_editing)
      list->edit.edit_ops->start(&list->edit);
}

static void list_mouse_wheel(widget_t *widget, int x, int y, int direction)
{
   (void)x;
   (void)y;
   if (((list_t*)widget)->bar)
      scroll_bar_wheel(((list_t*)widget)->bar, direction);
}

static bool list_text(widget_t *widget, char text)
{
   return !((list_t*)widget)->edit.is_editing || edit_text_typed(widget, text);
}

#if defined(BSPF_MACOS) || defined(MACOS_KEYS)
#define KEY_ALT KBDM_GUI
#else
#define KEY_ALT KBDM_ALT
#endif

static bool list_key_down(widget_t *widget, int key, int modifiers)
{
   list_t *list = (list_t*)widget;

   if (modifiers & KEY_ALT)
      return false;
   if (list->edit.is_editing)
      return edit_key_down(widget, key, modifiers);
   if (key != KBDK_SPACE)
      return false;
   /* Back to what is followed */
   if (list->highlighted >= 0)
   {
      list->first = list->highlighted;
      show_item(list, list->highlighted);
   }
   return true;
}

static void list_joy_down(widget_t *widget, int stick, int button, bool is_long)
{
   (void)stick;
   (void)button;
   if (is_long)
      widget_send(widget, LIST_LONG_PRESSED, ((list_t*)widget)->selected);
}

static void list_joy_up(widget_t *widget, int stick, int button)
{
   widget_event(widget, joysticks_find_event(
            &widget->object.dialog->stack->app->events.joysticks, EVENT_MODE_MENU, stick, button,
            JOY_NONE, JOY_DIR_NONE, JOY_NONE, JOY_HAT_CENTER));
}

static bool list_event(widget_t *widget, int event)
{
   list_t *list = (list_t*)widget;
   int selected = list->selected;

   if (!widget_is_enabled(widget) || list->edit.is_editing)
      return false;
   switch (event)
   {
      case EVENT_UISelect:
         if (selected >= 0)
         {
            if (list->edit.is_editable)
               list->edit.edit_ops->start(&list->edit);
            else
               widget_send(widget, LIST_ACTIVATED, selected);
         }
         return true;
      case EVENT_UIPrevDir:
         widget_send(widget, LIST_PARENT, selected);
         return true;
      case EVENT_UIUp:
         selected--;
         break;
      case EVENT_UIDown:
         selected++;
         break;
      case EVENT_UIPgUp:
      case EVENT_UILeft:
         selected -= list->rows - 1;
         break;
      case EVENT_UIPgDown:
      case EVENT_UIRight:
         selected += list->rows - 1;
         break;
      case EVENT_UIHome:
         selected = 0;
         break;
      case EVENT_UIEnd:
         selected = list_count(list) - 1;
         break;
      default:
         return false;
   }
   if (selected >= list_count(list))
      selected = list_count(list) - 1;
   if (selected < 0)
      selected = 0;
   if (selected != list->selected)
   {
      list->selected = selected;
      show_item(list, selected);
      widget_send(widget, LIST_SELECTED, selected);
   }
   return true;
}

/* From the scroll bar */
static void list_command(widget_t *widget, int cmd, int data, int id)
{
   list_t *list = (list_t*)widget;

   (void)id;
   if (cmd != GUI_COMMAND_SET_POSITION || data == list->first)
      return;
   list->first = data;
   widget_set_dirty(widget);
   widget_send(widget, LIST_SCROLLED, data);
}

/* It looks different then. */
static void list_focus_changed(widget_t *widget, bool has_focus)
{
   (void)has_focus;
   widget_set_dirty(widget);
}

static bool always(const widget_t *widget)
{
   (void)widget;
   return true;
}

int list_index_at(const list_t *list, int y)
{
   int index = (y - gui_abs_y(&list->edit.widget.object)) / list->row_h + list->first;

   return index < list_count(list) ? index : -1;
}

/* The whole text if there is no room for it */
static void list_tip(const widget_t *widget, int x, int y, char *text, size_t size)
{
   const list_t *list = (const list_t*)widget;
   int index          = list_index_at(list, y);
   const char *item;
   video_rect_t rect;

   (void)x;
   *text = '\0';
   if (index < 0)
      return;
   item = texts_get(&list->texts, index);
   list_rect(&list->edit, &rect);
   snprintf(text, size, "%s%s", gui_text(widget->tip),
         font_text_width(widget->font, item, strlen(item)) > rect.w ? item : "");
}

static bool list_tip_changes(const widget_t *widget, int x, int y, int new_x, int new_y)
{
   char text[TIP_SIZE];
   char new_text[TIP_SIZE];

   if (list_index_at((const list_t*)widget, y) == list_index_at((const list_t*)widget, new_y))
      return false;
   widget_get_tip(widget, x, y, text, sizeof(text));
   widget_get_tip(widget, new_x, new_y, new_text, sizeof(new_text));
   return strcmp(text, new_text) != 0;
}

/* -- Drawing -------------------------------------------------------------------------- */

static void draw_item(const list_t *list, int index, int x, int y, int w, uint32_t color)
{
   surface_t *surface      = widget_surface(list_widget(list));
   const font_desc_t *font = list_widget(list)->font;

   if (index == list->selected && list->edit.is_editing)
      edit_draw_text((edit_t*)&list->edit, x, y, w, color);
   else
      gui_draw_text(surface, font, texts_get(&list->texts, index), x, y, w, color, TEXT_LEFT);
}

static void draw_caret(list_t *list)
{
   if (list->edit.is_editing && list->selected >= list->first &&
         list->selected < list->first + list->rows)
      edit_draw_caret(&list->edit);
}

static void list_draw(widget_t *widget, bool is_highlighted)
{
   list_t *list            = (list_t*)widget;
   const gui_object_t *obj = &widget->object;
   surface_t *surface      = widget_surface(widget);
   int border              = edit_border(widget->font);
   int i;

   surface_draw_frame(surface, obj->x, obj->y, obj->w + 1, obj->h,
         is_highlighted && list->shows_selected ? UI_WID_COLOR_HI : UI_COLOR, false);
   if (!widget_is_enabled(widget))
      surface_fill(surface, obj->x + 1, obj->y + 1, obj->w - 1, obj->h - 2, UI_DLG_COLOR);

   for (i = 0; i < list->rows && list->first + i < list_count(list); i++)
   {
      int index      = list->first + i;
      int y          = obj->y + 1 + list->row_h * i;
      int icon_w     = 0;
      uint32_t color = UI_TEXT_COLOR;

      if (index == list->selected && list->shows_selected)
      {
         if (widget->has_focus && !list->edit.is_editing)
         {
            surface_fill(surface, obj->x + 1, y, obj->w - 1, list->row_h, UI_TEXT_COLOR_HI);
            color = UI_TEXT_COLOR_INV;
         }
         else
            surface_draw_frame(surface, obj->x + 1, y, obj->w - 1, list->row_h, UI_WID_COLOR_HI,
                  false);
      }
      if (list->draw_icon)
         icon_w = list->draw_icon(list, index, obj->x, y, color);
      draw_item(list, index, obj->x + icon_w + border, y + 1, obj->w - 2 * border - icon_w,
            color);
   }
   draw_caret(list);
}

/* -- The list -------------------------------------------------------------------------- */

static void list_destroy(widget_t *widget)
{
   texts_free(&((list_t*)widget)->texts);
   edit_destroy(widget);
}

static const widget_ops_t list_ops =
{
   list_destroy, list_draw, edit_tick, NULL, list_focus_changed, NULL, list_width, always,
   list_command,
   list_event, list_text, list_key_down, NULL,
   list_mouse_down, list_mouse_up, NULL, NULL, NULL, list_mouse_wheel, NULL,
   list_joy_down, list_joy_up, NULL, NULL,
   always, edit_wants_tip, list_tip, list_tip_changes
};

static void *new_list(gui_object_t *boss, size_t size, const widget_ops_t *ops,
      const edit_ops_t *edit_ops, const font_desc_t *font, int x, int y, int w, int h,
      int row_h, bool has_bar)
{
   int bar_w    = has_bar ? scroll_bar_width(font) : 1;
   list_t *list = (list_t*)edit_new(boss, size, ops, edit_ops, font, x, y, w - bar_w, h + 2);

   list->edit.is_editing               = false;
   list->edit.widget.object.flags      = GUI_ENABLED | GUI_CLEARS_BG | GUI_RETAIN_FOCUS;
   list->row_h                         = row_h;
   list->rows                          = h / row_h;
   list->selected                      = -1;
   list->highlighted                   = -1;
   if (has_bar)
   {
      list->bar                = scroll_bar_new(boss, font, x + w - bar_w, y, bar_w, h + 2);
      list->bar->widget.target = &list->edit.widget.object;
   }
   return list;
}

list_t *list_new(gui_object_t *boss, const font_desc_t *font, int x, int y, int w, int h,
      bool shows_selected, bool has_bar)
{
   list_t *list = (list_t*)new_list(boss, sizeof(*list), &list_ops, &list_edit_ops, font, x, y,
         w, h, font_line_height(font), has_bar);

   list->shows_selected = shows_selected;
   return list;
}

/* -- With checkboxes ---------------------------------------------------------------------- */

#define BOX_COMMAND GUI_COMMAND('C', 'B', 'A', 'C')

static void check_list_rect(const edit_t *edit, video_rect_t *rect)
{
   const list_t *list = (const list_t*)edit;

   rect->x = checkbox_box_size(edit->widget.font) + 12;
   rect->y = 1 + (list->selected - list->first) * list->row_h;
   rect->w = edit->widget.object.w - 2 * rect->x + 17;
   rect->h = list->row_h - 1;
}

static const edit_ops_t check_list_edit_ops =
{
   check_list_rect, list_start, list_accept, list_cancel
};

static void check_list_destroy(widget_t *widget)
{
   check_list_t *checks = (check_list_t*)widget;

   free(checks->boxes);
   free(checks->is_checked);
   list_destroy(widget);
}

static void check_list_draw(widget_t *widget, bool is_highlighted)
{
   check_list_t *checks    = (check_list_t*)widget;
   list_t *list            = &checks->list;
   const gui_object_t *obj = &widget->object;
   surface_t *surface      = widget_surface(widget);
   video_rect_t rect;
   int i;

   check_list_rect(&list->edit, &rect);
   surface_draw_frame(surface, obj->x, obj->y, obj->w, obj->h,
         is_highlighted ? UI_WID_COLOR_HI : UI_COLOR, false);
   surface_draw_vline(surface, obj->x + rect.x - 7, obj->y, obj->y + obj->h - 1, UI_COLOR);

   for (i = 0; i < list->rows && list->first + i < list_count(list); i++)
   {
      int index      = list->first + i;
      int y          = obj->y + 1 + list->row_h * i;
      int w          = obj->w - rect.x;
      widget_t *box  = &checks->boxes[i]->button.text.widget;
      uint32_t color = UI_TEXT_COLOR;

      checkbox_set(checks->boxes[i], checks->is_checked[index], false);
      widget_set_dirty(box);
      widget_draw(box);

      if (index == list->selected)
      {
         if (widget->has_focus && !list->edit.is_editing)
         {
            surface_fill(surface, obj->x + rect.x - 3, y, w, list->row_h, UI_TEXT_COLOR_HI);
            color = UI_TEXT_COLOR_INV;
         }
         else
            surface_draw_frame(surface, obj->x + rect.x - 3, y, w, list->row_h,
                  UI_TEXT_COLOR_HI, false);
      }
      draw_item(list, index, obj->x + rect.x, y + 3, rect.w, color);
   }
   draw_caret(list);
}

static bool check_list_event(widget_t *widget, int event)
{
   check_list_t *checks = (check_list_t*)widget;
   int row              = checks->list.selected - checks->list.first;

   if (event != EVENT_UISelect)
      return list_event(widget, event);
   if (row >= 0 && row < checks->list.rows)
      widget_event(&checks->boxes[row]->button.text.widget, event);
   return true;
}

static void check_list_command(widget_t *widget, int cmd, int data, int id)
{
   check_list_t *checks = (check_list_t*)widget;
   int index            = checks->list.first + id;

   if (cmd != BOX_COMMAND)
   {
      list_command(widget, cmd, data, id);
      return;
   }
   if (index >= list_count(&checks->list))
      return;
   checks->is_checked[index] = data != 0;
   widget_send(widget, LIST_CHECKED, index);
}

static void check_list_focus_changed(widget_t *widget, bool has_focus)
{
   if (has_focus)
      edit_focus_changed(widget, has_focus);
   else
      list_cancel((edit_t*)widget);
}

static const widget_ops_t check_list_ops =
{
   check_list_destroy, check_list_draw, edit_tick, NULL, check_list_focus_changed, NULL,
   list_width, edit_wants_focus, check_list_command,
   check_list_event, list_text, list_key_down, NULL,
   list_mouse_down, list_mouse_up, NULL, NULL, NULL, list_mouse_wheel, NULL,
   list_joy_down, list_joy_up, NULL, NULL,
   NULL, edit_wants_tip, NULL, NULL
};

check_list_t *check_list_new(gui_object_t *boss, const font_desc_t *font, int x, int y, int w,
      int h)
{
   int box_h            = checkbox_box_size(font);
   int row_h            = font_line_height(font) > box_h ? font_line_height(font) : box_h;
   check_list_t *checks = (check_list_t*)new_list(boss, sizeof(*checks), &check_list_ops,
         &check_list_edit_ops, font, x, y, w, h, row_h, true);
   int i;

   checks->list.shows_selected = true;
   checks->boxes = (checkbox_t**)grow(NULL, checks->list.rows + 1, sizeof(*checks->boxes));
   for (i = 0; i < checks->list.rows; i++)
   {
      checkbox_t *box = checkbox_new(boss, font, x + 2, y + 2 + i * row_h, "", BOX_COMMAND);

      box->button.text.widget.target = &checks->list.edit.widget.object;
      box->button.text.widget.id     = i;
      checks->boxes[i]               = box;
   }
   return checks;
}

void check_list_add(check_list_t *checks, const char *text, bool is_checked)
{
   int index = list_count(&checks->list);

   if (index == checks->num_checked)
   {
      checks->num_checked = index * 2 + 16;
      checks->is_checked  = (bool*)grow(checks->is_checked, checks->num_checked,
            sizeof(*checks->is_checked));
   }
   checks->is_checked[index] = is_checked;
   texts_add(&checks->list.texts, text);
}

void check_list_update(check_list_t *checks)
{
   int i;

   /* Those without a text can't be clicked. */
   for (i = 0; i < checks->list.rows; i++)
      widget_enable(&checks->boxes[i]->button.text.widget, i < list_count(&checks->list));
   list_update(&checks->list);
}
