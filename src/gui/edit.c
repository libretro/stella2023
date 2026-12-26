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

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

#include "edit.h"
#include "event_source_sdl.h"

/* In frames */
#define CARET_TIME 40

/* Of the menu that is opened with the right button */
#define EDIT_MENU GUI_COMMAND('E', 'D', 'm', 'n')

static const uint32_t arrow_small[] = {
   0x101, 0x183, 0x1c7, 0x0ee, 0x07c, 0x038, 0x010
};
static const uint32_t arrow_large[] = {
   0x1001, 0x1803, 0x1c07, 0x1e0f, 0x0f1e, 0x07bc, 0x03f8, 0x01f0, 0x00e0, 0x0040
};

/* -- The text ----------------------------------------------------------------- */

static bool filter_text(char c)
{
   return isprint((unsigned char)c) && c != '"';
}

#define is_allowed(edit, c) ((edit)->filter((char)tolower((unsigned char)(c))))

/* Room for that many characters */
static void reserve(edit_t *edit, int length)
{
   char *text;

   if (length < edit->capacity)
      return;
   length = length * 2 + 16;
   if (!(text = (char*)realloc(edit->text, length)))
      abort();
   edit->text     = text;
   edit->capacity = length;
}

static void erase(edit_t *edit, int pos, int count)
{
   memmove(edit->text + pos, edit->text + pos + count, edit->length - pos - count + 1);
   edit->length -= count;
}

/* Returns where there is room for them */
static char *insert(edit_t *edit, int pos, int count)
{
   reserve(edit, edit->length + count);
   memmove(edit->text + pos + count, edit->text + pos, edit->length - pos + 1);
   edit->length += count;
   return edit->text + pos;
}

void edit_replace(edit_t *edit, const char *text)
{
   int length = (int)strlen(text);

   reserve(edit, length);
   memmove(edit->text, text, length + 1);
   edit->length = length;
   if (edit->caret > length)
      edit->caret = length;
}

/* -- What can be undone ------------------------------------------------------- */

static void clear_undos(edit_t *edit)
{
   while (edit->num_undos)
      free(edit->undos[--edit->num_undos]);
   edit->num_redos = 0;
   edit->is_typing = false;
}

/* The text as it is now */
static void add_undo(edit_t *edit)
{
   int i;

   /* What was undone before is gone. */
   for (i = 0; i < edit->num_redos; i++)
      free(edit->undos[i]);
   edit->num_undos -= edit->num_redos;
   memmove(edit->undos, edit->undos + edit->num_redos, edit->num_undos * sizeof(*edit->undos));
   edit->num_redos  = 0;

   if (edit->num_undos == EDIT_MAX_UNDOS)
      free(edit->undos[--edit->num_undos]);
   memmove(edit->undos + 1, edit->undos, edit->num_undos * sizeof(*edit->undos));
   edit->undos[0] = NULL;
   gui_set_text(&edit->undos[0], edit->text);
   edit->num_undos++;
   edit->is_typing = false;
}

static void end_typing(edit_t *edit)
{
   if (edit->is_typing)
      add_undo(edit);
}

static void set_caret(edit_t *edit, int pos);

static bool undo(edit_t *edit, bool is_redo)
{
   const char *text;
   int old_length;
   int length;

   end_typing(edit);
   if (is_redo ? !edit->num_redos : edit->num_undos <= edit->num_redos + 1)
      return false;
   edit->num_redos += is_redo ? -1 : 1;
   text             = gui_text(edit->undos[edit->num_redos]);

   /* The caret is where the change ends. */
   length     = (int)strlen(text);
   old_length = edit->length;
   while (length && old_length && text[length - 1] == edit->text[old_length - 1])
   {
      length--;
      old_length--;
   }
   edit_replace(edit, text);
   edit->selection = 0;
   set_caret(edit, length);
   return true;
}

/* -- The caret and what is selected --------------------------------------------- */

static void get_rect(const edit_t *edit, video_rect_t *rect)
{
   edit->edit_ops->rect(edit, rect);
}

/* From the left of the text that is shown */
static int caret_x(const edit_t *edit)
{
   return font_text_width(edit->widget.font, edit->text, edit->caret) - edit->scroll;
}

void edit_scroll(edit_t *edit)
{
   video_rect_t rect;
   int x = caret_x(edit);

   get_rect(edit, &rect);
   if (x < 0)
      edit->scroll += x;
   else if (x >= rect.w)
      edit->scroll += x - rect.w;
   else if (edit->scroll > 0)
   {
      /* No more of it is hidden than has to be. */
      int w = font_text_width(edit->widget.font, edit->text, edit->length);

      if (w - edit->scroll < rect.w)
         edit->scroll = w > rect.w ? w - rect.w : 0;
   }
}

static void set_caret(edit_t *edit, int pos)
{
   edit->caret          = pos;
   edit->caret_timer    = 0;
   edit->is_caret_shown = true;
   edit_scroll(edit);
}

/* The other end of what is selected stays where it is. */
static void select_to(edit_t *edit, int pos)
{
   edit->selection += edit->caret - pos;
   set_caret(edit, pos);
}

#define selection_start(edit) \
   ((edit)->selection < 0 ? (edit)->caret + (edit)->selection : (edit)->caret)
#define selection_length(edit) abs((edit)->selection)

static int pos_at(const edit_t *edit, int x)
{
   int pos;

   x += edit->scroll;
   for (pos = 0; pos < edit->length; pos++)
   {
      x -= font_char_width(edit->widget.font, (uint8_t)edit->text[pos]);
      if (x <= 0)
         break;
   }
   return pos;
}

static bool is_separator(char c)
{
   return strchr(" ,.;:+-*&/\\'", c) != NULL;
}

/* The beginning of the next word, or of the one before */
static int find_word(const edit_t *edit, int direction)
{
   bool was_in_word = false;
   int pos          = edit->caret;

   while (direction < 0 ? pos > 0 : pos < edit->length)
   {
      if (pos > 0 && is_separator(edit->text[pos - 1]))
      {
         if (was_in_word)
            break;
      }
      else
         was_in_word = true;
      pos += direction;
   }
   return pos;
}

static void select_word(edit_t *edit)
{
   int start = edit->caret;
   int end   = edit->caret;

   while (end < edit->length && !is_separator(edit->text[end]))
      end++;
   while (start > 0 && !is_separator(edit->text[start - 1]))
      start--;
   edit->caret     = start;
   edit->selection = end - start;
}

/* -- Changing it ---------------------------------------------------------------- */

/* From the caret up to 'pos' */
static bool erase_to(edit_t *edit, int pos)
{
   int count = abs(pos - edit->caret);

   if (!count)
      return false;
   end_typing(edit);
   if (pos < edit->caret)
   {
      if (edit->selection < 0)
         edit->selection = edit->selection + count > 0 ? 0 : edit->selection + count;
      edit->caret = pos;
   }
   else if (edit->selection > 0)
      edit->selection = edit->selection > count ? edit->selection - count : 0;
   erase(edit, edit->caret, count);
   set_caret(edit, edit->caret);
   add_undo(edit);
   return true;
}

static bool erase_selection(edit_t *edit, bool can_undo)
{
   int start = selection_start(edit);
   int count = selection_length(edit);

   if (!count)
      return false;
   end_typing(edit);
   edit->selection = 0;
   erase(edit, start, count);
   set_caret(edit, start);
   if (can_undo)
      add_undo(edit);
   return true;
}

/* False if there is nothing to copy; then the clipboard stays as it is. */
static bool copy(edit_t *edit)
{
   char *end = edit->text + selection_start(edit) + selection_length(edit);
   char old  = *end;

   if (!edit->selection)
      return false;
   *end = '\0';
   event_source_copy_text(edit->text + selection_start(edit));
   *end = old;
   return true;
}

static bool cut(edit_t *edit)
{
   return copy(edit) && erase_selection(edit, true);
}

/* There is one '_' for all that isn't allowed at one place. */
static bool paste(edit_t *edit)
{
   char *pasted       = event_source_paste_text();
   bool has_selection = edit->selection != 0;
   bool has_text      = pasted && *pasted;
   bool was_allowed   = true;
   int count          = 0;

   end_typing(edit);
   erase_selection(edit, false);
   if (has_text)
   {
      const char *in;
      char *out;

      for (in = pasted; *in; in++)
      {
         bool allowed = is_allowed(edit, *in);

         if (allowed || was_allowed)
            pasted[count++] = allowed ? *in : '_';
         was_allowed = allowed;
      }
      if (edit->max_length && count > edit->max_length - edit->length)
         count = edit->max_length > edit->length ? edit->max_length - edit->length : 0;
      out = insert(edit, edit->caret, count);
      memcpy(out, pasted, count);
      set_caret(edit, edit->caret + count);
   }
   event_source_free_text(pasted);
   if (!has_selection && !has_text)
      return false;
   add_undo(edit);
   return true;
}

void edit_set(edit_t *edit, const char *text)
{
   int length = (int)strlen(text);
   int count  = 0;
   bool is_other;
   video_rect_t rect;
   char *new_text = (char*)malloc(length + 1);
   int i;

   if (!new_text)
      abort();
   for (i = 0; i < length && (!edit->max_length || count < edit->max_length); i++)
      if (is_allowed(edit, text[i]))
         new_text[count++] = text[i];
   new_text[count] = '\0';

   gui_set_text(&edit->backup, text);
   is_other = strcmp(new_text, edit->text) != 0;
   free(edit->text);
   edit->text     = new_text;
   edit->length   = count;
   edit->capacity = length + 1;
   if (is_other)
      widget_set_dirty(&edit->widget);

   clear_undos(edit);
   add_undo(edit);
   edit->caret     = count;
   edit->selection = 0;
   get_rect(edit, &rect);
   edit->scroll    = font_text_width(edit->widget.font, edit->text, count) - rect.w;
   if (edit->scroll < 0)
      edit->scroll = 0;
}

void edit_set_editable(edit_t *edit, bool is_editable, bool is_marked)
{
   edit->is_editable     = is_editable;
   edit->widget.bg_color = is_marked && !is_editable ? UI_BGCOLOR_HI : UI_WID_COLOR;
   if (is_editable)
      gui_set_flags(&edit->widget.object, GUI_WANTS_RAW | GUI_RETAIN_FOCUS, true);
   else
      gui_clear_flags(&edit->widget.object, GUI_WANTS_RAW | GUI_RETAIN_FOCUS, true);
}

void edit_default_start(edit_t *edit)
{
   gui_set_flags(&edit->widget.object, GUI_WANTS_RAW, true);
}

void edit_default_accept(edit_t *edit)
{
   gui_clear_flags(&edit->widget.object, GUI_WANTS_RAW, true);
   edit_commit(edit);
}

void edit_default_cancel(edit_t *edit)
{
   gui_clear_flags(&edit->widget.object, GUI_WANTS_RAW, true);
   edit_set(edit, gui_text(edit->backup));
}

/* -- What the widgets do ----------------------------------------------------------- */

void *edit_new(gui_object_t *boss, size_t size, const widget_ops_t *ops,
      const edit_ops_t *edit_ops, const font_desc_t *font, int x, int y, int w, int h)
{
   edit_t *edit = (edit_t*)widget_new(boss, size, ops, font, x, y, w, h);

   edit->edit_ops             = edit_ops;
   edit->filter               = filter_text;
   edit->is_caret_shown       = true;
   edit->is_editable          = true;
   edit->is_editing           = true;
   edit->widget.bg_color_lo   = UI_DLG_COLOR;
   edit->widget.text_color_hi = UI_TEXT_COLOR;
   reserve(edit, 0);
   *edit->text                = '\0';
   return edit;
}

void edit_destroy(widget_t *widget)
{
   edit_t *edit = (edit_t*)widget;

   clear_undos(edit);
   menu_free(edit->menu);
   free(edit->text);
   free(edit->backup);
   widget_free(widget, NULL);
}

bool edit_wants_focus(const widget_t *widget)
{
   return ((const edit_t*)widget)->is_editable;
}

#define is_active(edit) \
   ((edit)->widget.has_focus && (edit)->is_editable && (edit)->is_editing)

bool edit_wants_tip(const widget_t *widget)
{
   return !is_active((const edit_t*)widget) && widget_default_wants_tip(widget);
}

void edit_tick(widget_t *widget)
{
   edit_t *edit = (edit_t*)widget;

   if (is_active(edit) && gui_is_visible(&widget->object) && gui_is_visible(widget->boss) &&
         ++edit->caret_timer > CARET_TIME)
   {
      edit->caret_timer    = 0;
      edit->is_caret_shown = !edit->is_caret_shown;
      widget_set_dirty(widget);
   }
   widget_default_tick(widget);
}

void edit_focus_changed(widget_t *widget, bool has_focus)
{
   edit_t *edit = (edit_t*)widget;

   if (has_focus)
   {
      edit->caret_timer    = 0;
      edit->is_caret_shown = true;
      tip_hide(&widget->object.dialog->tip);
   }
   else
   {
      clear_undos(edit);
      edit->selection = 0;
   }
}

static void show_menu(edit_t *edit, int x, int y)
{
#ifdef BSPF_MACOS
   static const char cut_text[]   = " Cut      Cmd+X ";
   static const char copy_text[]  = " Copy     Cmd+C ";
   static const char paste_text[] = " Paste    Cmd+V ";
#else
   static const char cut_text[]   = " Cut     Ctrl+X ";
   static const char copy_text[]  = " Copy    Ctrl+C ";
   static const char paste_text[] = " Paste   Ctrl+V ";
#endif

   if (!edit->menu)
      edit->menu = menu_new(&edit->widget.object, edit->widget.font, EDIT_MENU, 0);
   menu_clear(edit->menu);
   if (edit->is_editable)
      menu_add(edit->menu, cut_text, "cut");
   menu_add(edit->menu, copy_text, "copy");
   if (edit->is_editable)
      menu_add(edit->menu, paste_text, "paste");
   menu_show(edit->menu, x + gui_abs_x(&edit->widget.object),
         y + gui_abs_y(&edit->widget.object), -1);
}

void edit_command(widget_t *widget, int cmd, int data, int id)
{
   edit_t *edit    = (edit_t*)widget;
   bool is_changed = false;
   const char *tag;

   if (cmd != EDIT_MENU || !edit->menu)
   {
      gui_command(widget->boss, cmd, data, id);
      return;
   }
   tag = menu_tag(edit->menu);
   if (!strcmp(tag, "cut"))
      is_changed = cut(edit);
   else if (!strcmp(tag, "paste"))
      is_changed = paste(edit);
   else
   {
      /* Of what can't be changed, nothing can be selected either. */
      if (!edit->is_editable)
      {
         edit->caret     = 0;
         edit->selection = edit->length;
      }
      copy(edit);
   }
   if (is_changed)
      widget_send(widget, EDIT_CHANGED, 0);
   widget_set_dirty(widget);
}

void edit_move_to(edit_t *edit, int x, int text_x)
{
   edit->selection = 0;
   set_caret(edit, pos_at(edit, x - text_x));
   widget_set_dirty(&edit->widget);
}

void edit_mouse_down(widget_t *widget, int x, int y, enum mouse_button button, int clicks)
{
   edit_t *edit = (edit_t*)widget;

   if (!widget_is_enabled(widget))
      return;
   if (button == MOUSE_BUTTON_RIGHT)
      show_menu(edit, x, y);
   else if (button == MOUSE_BUTTON_LEFT)
   {
      edit->is_dragged = true;
      if (clicks == 2)
         select_word(edit);
   }
}

void edit_mouse_up(widget_t *widget, int x, int y, enum mouse_button button, int clicks)
{
   (void)x;
   (void)y;
   (void)button;
   (void)clicks;
   ((edit_t*)widget)->is_dragged = false;
}

void edit_mouse_moved(widget_t *widget, int x, int y)
{
   edit_t *edit = (edit_t*)widget;
   int pos;

   (void)y;
   if (!edit->is_editable || !edit->is_dragged)
      return;
   pos = pos_at(edit, x);
   if (pos != edit->caret)
   {
      select_to(edit, pos);
      widget_set_dirty(widget);
   }
}

bool edit_text_typed(widget_t *widget, char text)
{
   edit_t *edit = (edit_t*)widget;

   if (!edit->is_editable)
      return true;
   if (!is_allowed(edit, text))
      return false;
   erase_selection(edit, true);
   if (edit->max_length && edit->length >= edit->max_length)
      return false;
   edit->is_typing                = true;
   *insert(edit, edit->caret, 1) = text;
   set_caret(edit, edit->caret + 1);
   widget_send(widget, EDIT_CHANGED, 0);
   widget_set_dirty(widget);
   return true;
}

bool edit_key_down(widget_t *widget, int key, int modifiers)
{
   edit_t *edit    = (edit_t*)widget;
   bool is_handled = true;
   bool is_changed = false;
   bool is_change  = true;    /* what was pressed is for one */
   int event;

   if (!edit->is_editable)
      return false;
   event = keyboard_find_event(&widget->object.dialog->stack->app->events.keyboard,
         EVENT_MODE_EDIT, key, modifiers);
   switch (event)
   {
      case EVENT_Backspace:
         is_changed = erase_selection(edit, true) ||
            erase_to(edit, edit->caret > 0 ? edit->caret - 1 : 0);
         break;
      case EVENT_Delete:
         is_changed = erase_selection(edit, true) ||
            erase_to(edit, edit->caret < edit->length ? edit->caret + 1 : edit->length);
         break;
      case EVENT_DeleteLeftWord:
         is_changed = erase_to(edit, find_word(edit, -1));
         break;
      case EVENT_DeleteRightWord:
         is_changed = erase_to(edit, find_word(edit, 1));
         break;
      case EVENT_DeleteHome:
         is_changed = erase_to(edit, 0);
         break;
      case EVENT_DeleteEnd:
         is_changed = erase_to(edit, edit->length);
         break;
      case EVENT_Cut:
         is_changed = cut(edit);
         break;
      case EVENT_Paste:
         is_changed = paste(edit);
         break;
      case EVENT_Undo:
      case EVENT_Redo:
         is_changed = undo(edit, event == EVENT_Redo);
         break;
      default:
         is_change = false;
         break;
   }
   if (is_change)
   {
      if (is_changed)
         widget_send(widget, EDIT_CHANGED, key);
      is_handled = is_changed;
   }
   else
   {
      switch (event)
      {
         case EVENT_MoveLeftChar:
            if (edit->selection)
               set_caret(edit, selection_start(edit));
            else if (edit->caret > 0)
               set_caret(edit, edit->caret - 1);
            edit->selection = 0;
            break;
         case EVENT_MoveRightChar:
            if (edit->selection)
               set_caret(edit, selection_start(edit) + selection_length(edit));
            else if (edit->caret < edit->length)
               set_caret(edit, edit->caret + 1);
            edit->selection = 0;
            break;
         case EVENT_MoveLeftWord:
         case EVENT_MoveRightWord:
            set_caret(edit, find_word(edit, event == EVENT_MoveLeftWord ? -1 : 1));
            edit->selection = 0;
            break;
         case EVENT_MoveHome:
         case EVENT_MoveEnd:
            set_caret(edit, event == EVENT_MoveHome ? 0 : edit->length);
            edit->selection = 0;
            break;
         case EVENT_SelectLeftChar:
            if (edit->caret > 0)
               select_to(edit, edit->caret - 1);
            break;
         case EVENT_SelectRightChar:
            if (edit->caret < edit->length)
               select_to(edit, edit->caret + 1);
            break;
         case EVENT_SelectLeftWord:
         case EVENT_SelectRightWord:
            select_to(edit, find_word(edit, event == EVENT_SelectLeftWord ? -1 : 1));
            break;
         case EVENT_SelectHome:
         case EVENT_SelectEnd:
            select_to(edit, event == EVENT_SelectHome ? 0 : edit->length);
            break;
         case EVENT_SelectAll:
            set_caret(edit, edit->length);
            edit->selection = -edit->length;
            break;
         case EVENT_Copy:
            is_handled = copy(edit);
            break;
         case EVENT_EndEdit:
            edit->edit_ops->accept(edit);
            widget_send(widget, EDIT_ACCEPTED, 0);
            break;
         case EVENT_AbortEdit:
            is_handled = edit_is_changed(edit);
            edit->edit_ops->cancel(edit);
            widget_send(widget, EDIT_CANCELED, 0);
            break;
         default:
            return false;
      }
   }
   if (is_handled)
   {
      end_typing(edit);
      widget_set_dirty(widget);
   }
   return is_handled;
}

/* A part of a line, as it is */
static void draw_part(surface_t *surface, const font_desc_t *font, const char *text, int length,
      int x, int y, int w, uint32_t color, int scroll)
{
   text_style_t style;

   style.color         = color;
   style.shadow        = 0;
   style.link_color    = UI_TEXT_COLOR_LINK;
   style.align         = TEXT_LEFT;
   style.scroll        = scroll;
   style.has_ellipsis  = false;
   style.is_underlined = false;
   style.link_start    = TEXT_NO_LINK;
   style.link_length   = 0;
   surface_draw_text(surface, font, text, length, x, y, w, &style);
}

void edit_draw_text(edit_t *edit, int x, int y, int w, uint32_t color)
{
   edit_scroll(edit);
   draw_part(widget_surface(&edit->widget), edit->widget.font, edit->text, edit->length, x, y, w,
         color, -edit->scroll);
}

void edit_draw_caret(edit_t *edit)
{
   const widget_t *widget = &edit->widget;
   surface_t *surface     = widget_surface(widget);
   video_rect_t rect;
   int x;
   int y;

   if (!edit->is_editable || !widget->has_focus || !gui_is_visible(&widget->object) ||
         !gui_is_visible(widget->boss))
      return;
   get_rect(edit, &rect);
   x = widget->object.x + rect.x;
   y = widget->object.y + rect.y;

   if (edit->selection)
   {
      int char_w = widget->font->maxwidth;
      int start  = selection_start(edit);
      int length = selection_length(edit);
      int text_x = start * char_w - edit->scroll;
      int text_w = length * char_w + 1;
      int skip   = 0;
      int w;

      if (text_x < 0)
      {
         /* It begins to the left of what is shown. */
         skip    = (1 - text_x) / char_w;
         if (skip > length)
            skip = length;
         text_w += text_x;
         text_x  = 0;
      }
      w = rect.w - text_x + 1;
      if (w > text_w)
         w = text_w;
      surface_fill(surface, x + text_x - 1, y + 1, w + 1, rect.h - 3, UI_TEXT_COLOR_HI);
      draw_part(surface, widget->font, edit->text + start + skip, length - skip, x + text_x,
            y + 1 + edit->text_dy, w, UI_TEXT_COLOR_INV, 0);
   }

   if (edit->is_caret_shown != (edit->selection != 0))
   {
      uint32_t color = edit->is_caret_shown ? UI_TEXT_COLOR_HI : UI_TEXT_COLOR_INV;

      x += caret_x(edit);
      surface_draw_vline(surface, x, y + 1, y + rect.h - 3, color);
      surface_draw_vline(surface, x - 1, y + 1, y + rect.h - 3, color);
   }
}

const widget_ops_t edit_ops_base =
{
   edit_destroy, NULL, edit_tick, NULL, edit_focus_changed, NULL, NULL, edit_wants_focus,
   edit_command,
   NULL, edit_text_typed, edit_key_down, NULL,
   edit_mouse_down, edit_mouse_up, NULL, NULL, edit_mouse_moved, NULL, NULL,
   NULL, NULL, NULL, NULL,
   NULL, edit_wants_tip, NULL, NULL
};

/* -- One line of text ------------------------------------------------------------- */

static void line_rect(const edit_t *edit, video_rect_t *rect)
{
   rect->x = edit_border(edit->widget.font);
   rect->y = 1;
   rect->w = edit->widget.object.w - 2 * rect->x;
   rect->h = edit->widget.object.h - 1;
}

/* It is always being edited. */
static void keep_editing(edit_t *edit)
{
   (void)edit;
}

static void line_cancel(edit_t *edit)
{
   edit_set(edit, gui_text(edit->backup));
}

static const edit_ops_t line_edit_ops =
{
   line_rect, keep_editing, keep_editing, line_cancel
};

static void line_draw(widget_t *widget, bool is_highlighted)
{
   edit_t *edit            = (edit_t*)widget;
   const gui_object_t *obj = &widget->object;
   surface_t *surface      = widget_surface(widget);
   bool is_enabled         = widget_is_enabled(widget);
   bool is_changed         = ((edit_line_t*)widget)->is_changed;
   uint32_t color          = !is_enabled ? UI_COLOR :
      is_changed ? UI_DBG_CHANGED_TEXT_COLOR : widget->text_color;
   int x                   = obj->x + edit_border(widget->font);
   int w                   = obj->w - 2 * edit_border(widget->font);

   if (is_changed)
      surface_fill(surface, obj->x, obj->y, obj->w, obj->h, UI_DBG_CHANGED_COLOR);
   else if (!edit->is_editable || !is_enabled)
      surface_fill(surface, obj->x, obj->y, obj->w, obj->h, UI_DLG_COLOR);
   surface_draw_frame(surface, obj->x, obj->y, obj->w, obj->h,
         is_highlighted && edit->is_editable && is_enabled ? UI_WID_COLOR_HI : UI_COLOR, false);

   if (edit->is_editable)
      edit_draw_text(edit, x, obj->y + 2, w, color);
   else
      gui_draw_text(surface, widget->font, edit->text, x, obj->y + 2, w, color, TEXT_LEFT);
   edit_draw_caret(edit);
}

static void line_mouse_down(widget_t *widget, int x, int y, enum mouse_button button,
      int clicks)
{
   edit_t *edit = (edit_t*)widget;

   if (button == MOUSE_BUTTON_LEFT)
   {
      if (!edit->is_editable)
         return;
      edit_move_to(edit, x, 0);
   }
   edit_mouse_down(widget, x, y, button, clicks);
}

static void line_focus_changed(widget_t *widget, bool has_focus)
{
   edit_focus_changed(widget, has_focus);
   if (!has_focus)
      edit_commit((edit_t*)widget);
}

static const widget_ops_t line_ops =
{
   edit_destroy, line_draw, edit_tick, NULL, line_focus_changed, NULL, NULL, edit_wants_focus,
   edit_command,
   NULL, edit_text_typed, edit_key_down, NULL,
   line_mouse_down, edit_mouse_up, NULL, NULL, edit_mouse_moved, NULL, NULL,
   NULL, NULL, NULL, NULL,
   NULL, edit_wants_tip, NULL, NULL
};

edit_line_t *edit_line_new(gui_object_t *boss, const font_desc_t *font, int x, int y, int w,
      int h, const char *text)
{
   edit_line_t *line = (edit_line_t*)edit_new(boss, sizeof(*line), &line_ops, &line_edit_ops,
         font, x, y, w, h + 2);

   line->edit.widget.object.flags = GUI_ENABLED | GUI_CLEARS_BG | GUI_RETAIN_FOCUS |
      GUI_TRACK_MOUSE | GUI_WANTS_RAW;
   edit_replace(&line->edit, text);
   return line;
}

void edit_line_set(edit_line_t *line, const char *text, bool is_changed)
{
   edit_set(&line->edit, text);
   if (line->is_changed != is_changed)
   {
      line->is_changed = is_changed;
      widget_set_dirty(&line->edit.widget);
   }
}

/* -- One of several texts ----------------------------------------------------------- */

/* Those of the degree sign and the ellipsis are in the fonts. */
static bool filter_popup(char c)
{
   return filter_text(c) || c == 0x1c || c == 0x1d;
}

static void popup_rect(const edit_t *edit, video_rect_t *rect)
{
   const font_desc_t *font = edit->widget.font;
   int label_w             = ((const popup_t*)edit)->label_w;

   rect->x = label_w + edit_border(font);
   rect->y = 1;
   rect->w = edit->widget.object.w - label_w - 2 * edit_border(font) - popup_extra_width(font);
   rect->h = edit->widget.object.h - 1;
}

static const edit_ops_t popup_edit_ops =
{
   popup_rect, edit_default_start, keep_editing, keep_editing
};

static void popup_destroy(widget_t *widget)
{
   popup_t *popup = (popup_t*)widget;

   menu_free(popup->menu);
   free(popup->label);
   edit_destroy(widget);
}

static void popup_draw(widget_t *widget, bool is_highlighted)
{
   popup_t *popup          = (popup_t*)widget;
   edit_t *edit            = &popup->edit;
   const gui_object_t *obj = &widget->object;
   const font_desc_t *font = widget->font;
   surface_t *surface      = widget_surface(widget);
   bool is_small           = font->height < 24;
   bool is_enabled         = widget_is_enabled(widget);
   bool is_active          = is_enabled && is_highlighted;
   uint32_t bg_color       = edit->is_editable ? UI_WID_COLOR : UI_DLG_COLOR;
   uint32_t color          = !is_enabled ? UI_COLOR :
      popup->is_changed ? UI_DBG_CHANGED_TEXT_COLOR : UI_TEXT_COLOR;
   int arrow_w             = is_small ? 9 : 13;
   int arrow_h             = is_small ? 7 : 10;
   int button_w            = arrow_w * 2 - 1;
   int text_y              = obj->y + (obj->h - font->height) / 2;
   int x                   = obj->x + popup->label_w;
   int w                   = obj->w - popup->label_w;

   if (popup->label_w > 0)
      gui_draw_text(surface, font, gui_text(popup->label), obj->x, text_y, popup->label_w,
            is_enabled ? widget->text_color : UI_COLOR, TEXT_LEFT);

   surface_draw_frame(surface, x, obj->y, w, obj->h, is_active ? UI_WID_COLOR_HI : UI_COLOR,
         false);
   if (is_active)
      surface_draw_frame(surface, x + w - button_w, obj->y, button_w, obj->h, UI_WID_COLOR_HI,
            false);
   surface_fill(surface, x + 1, obj->y + 1, w - button_w, obj->h - 2,
         popup->is_changed ? UI_DBG_CHANGED_COLOR : bg_color);
   surface_fill(surface, x + w - button_w + 1, obj->y + 1, button_w - 2, obj->h - 2,
         is_active ? UI_BTN_COLOR_HI : bg_color);
   surface_draw_bitmap(surface, is_small ? arrow_small : arrow_large,
         (int)(x + w - (arrow_w * 1.5 - 1)), obj->y + (obj->h - arrow_h) / 2 + 1,
         is_enabled ? UI_TEXT_COLOR : UI_COLOR, arrow_w, arrow_h);

   w -= popup_extra_width(font);
   x += edit_border(font);
   if (edit->is_editable)
   {
      edit_draw_text(edit, x, text_y, w, color);
      edit_draw_caret(edit);
   }
   else
      gui_draw_text(surface, font, edit->text, x, text_y, w, color,
            font_text_width(font, edit->text, edit->length) > w ? TEXT_RIGHT : TEXT_LEFT);
}

static void popup_open(popup_t *popup)
{
   const gui_object_t *obj = &popup->edit.widget.object;

   if (widget_is_enabled(&popup->edit.widget) && !menu_is_shown(popup->menu))
      menu_show(popup->menu, gui_abs_x(obj) + popup->label_w, gui_abs_y(obj) + obj->h,
            popup->menu->selected);
}

static void popup_mouse_down(widget_t *widget, int x, int y, enum mouse_button button,
      int clicks)
{
   popup_t *popup = (popup_t*)widget;

   if (button == MOUSE_BUTTON_LEFT)
   {
      popup->edit.selection = 0;
      if (!popup->edit.is_editable ||
            x > widget->object.w - popup_extra_width(widget->font))
         popup_open(popup);
      else
         edit_move_to(&popup->edit, x, popup->label_w);
   }
   edit_mouse_down(widget, x, y, button, clicks);
}

static void popup_mouse_moved(widget_t *widget, int x, int y)
{
   edit_mouse_moved(widget, x - ((popup_t*)widget)->label_w, y);
}

static void popup_mouse_wheel(widget_t *widget, int x, int y, int direction)
{
   (void)x;
   (void)y;
   if (widget_is_enabled(widget))
      menu_step(((popup_t*)widget)->menu, direction < 0 ? -1 : 1);
}

static bool popup_event(widget_t *widget, int event)
{
   popup_t *popup = (popup_t*)widget;

   if (!widget_is_enabled(widget))
      return false;
   switch (event)
   {
      case EVENT_UISelect:
         popup_open(popup);
         return true;
      case EVENT_UIUp:
      case EVENT_UILeft:
      case EVENT_UIPgUp:
         return menu_step(popup->menu, -1);
      case EVENT_UIDown:
      case EVENT_UIRight:
      case EVENT_UIPgDown:
         return menu_step(popup->menu, 1);
      case EVENT_UIHome:
         return menu_step_to(popup->menu, 0);
      case EVENT_UIEnd:
         return menu_step_to(popup->menu, popup->menu->count - 1);
      default:
         return false;
   }
}

static void popup_command(widget_t *widget, int cmd, int data, int id)
{
   popup_t *popup = (popup_t*)widget;

   if (cmd == EDIT_MENU)
   {
      edit_command(widget, cmd, data, id);
      return;
   }
   popup_update(popup);
   gui_set_dirty(&widget->object.dialog->object);
   widget_send(widget, cmd, data);
}

static bool always(const widget_t *widget)
{
   (void)widget;
   return true;
}

static const widget_ops_t popup_ops =
{
   popup_destroy, popup_draw, edit_tick, NULL, edit_focus_changed, NULL, NULL, always,
   popup_command,
   popup_event, edit_text_typed, edit_key_down, NULL,
   popup_mouse_down, edit_mouse_up, NULL, NULL, popup_mouse_moved, popup_mouse_wheel, NULL,
   NULL, NULL, NULL, NULL,
   NULL, edit_wants_tip, NULL, NULL
};

popup_t *popup_new(gui_object_t *boss, const font_desc_t *font, int x, int y, int w, int h,
      const char *label, int label_w, int command)
{
   popup_t *popup;

   if (*label && !label_w)
      label_w = font_text_width(font, label, strlen(label));
   w    += popup_extra_width(font);
   popup = (popup_t*)edit_new(boss, sizeof(*popup), &popup_ops, &popup_edit_ops, font, x, y - 1,
         w + label_w, h + 2);
   gui_set_text(&popup->label, label);
   popup->label_w                  = label_w;
   popup->edit.filter              = filter_popup;
   popup->edit.is_editable         = false;
   popup->edit.widget.object.flags = GUI_ENABLED | GUI_RETAIN_FOCUS | GUI_TRACK_MOUSE;
   popup->edit.widget.bg_color_hi  = UI_DLG_COLOR;
   popup->menu                     = menu_new(&popup->edit.widget.object, font, command, w);
   return popup;
}

void popup_update(popup_t *popup)
{
   edit_set(&popup->edit, menu_name(popup->menu));
}

void popup_set_changed(popup_t *popup, bool is_changed)
{
   if (popup->is_changed == is_changed)
      return;
   popup->is_changed = is_changed;
   widget_set_dirty(&popup->edit.widget);
}
