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

#ifndef GUI_EDIT_H
#define GUI_EDIT_H

#include "gui_widget.h"
#include "menu.h"

RETRO_BEGIN_DECLS

/* The text was accepted, abandoned or changed; for the last one, the data is the key
   if there was one. */
#define EDIT_ACCEPTED GUI_COMMAND('E', 'D', 'a', 'c')
#define EDIT_CANCELED GUI_COMMAND('E', 'D', 'c', 'l')
#define EDIT_CHANGED  GUI_COMMAND('E', 'D', 'c', 'h')

#define EDIT_MAX_UNDOS 100

struct edit;

/* What the widgets with a text do in their own way */
typedef struct edit_ops
{
   /* Where the text is within the widget */
   void (*rect)(const struct edit *edit, video_rect_t *rect);
   void (*start)(struct edit *edit);
   void (*accept)(struct edit *edit);
   void (*cancel)(struct edit *edit);
} edit_ops_t;

/**
  What all widgets have in common that show a text which can be changed, or at least
  be copied.
*/
typedef struct edit
{
   widget_t widget;
   const edit_ops_t *edit_ops;

   char *text;                /* never NULL */
   int length;
   int capacity;
   int max_length;            /* or 0 */
   char *backup;              /* for when it is canceled */
   /* Whether a character (in lower case) may be typed */
   bool (*filter)(char c);

   /* The newest first, and 'num_redos' of them were undone. What is typed is one
      change until something else is done. */
   char *undos[EDIT_MAX_UNDOS];
   int num_undos;
   int num_redos;
   bool is_typing;

   int caret;
   int caret_timer;
   int selection;             /* from the caret; negative to the left of it */
   int scroll;                /* in pixels */
   int text_dy;               /* of what is selected */
   bool is_caret_shown;
   bool is_editable;
   bool is_editing;           /* otherwise it is something else, such as a list */
   bool is_dragged;

   menu_t *menu;
} edit_t;

/* For those which are based on it */
void *edit_new(gui_object_t *boss, size_t size, const widget_ops_t *ops,
      const edit_ops_t *edit_ops, const font_desc_t *font, int x, int y, int w, int h);
void edit_destroy(widget_t *widget);
/* It does nothing on its own, but all functions below are used. */
extern const widget_ops_t edit_ops_base;

/* It can be undone from here on, and is what is there when it is canceled. */
void edit_set(edit_t *edit, const char *text);
/* Only what is shown */
void edit_replace(edit_t *edit, const char *text);
void edit_set_editable(edit_t *edit, bool is_editable, bool is_marked);
#define edit_is_changed(edit) (strcmp((edit)->text, gui_text((edit)->backup)) != 0)
#define edit_commit(edit)     ((void)gui_set_text(&(edit)->backup, (edit)->text))
/* What 'edit_ops' are if there is nothing else to do */
void edit_default_start(edit_t *edit);
void edit_default_accept(edit_t *edit);
void edit_default_cancel(edit_t *edit);

/* The caret is at this place of the widget, and nothing is selected. */
void edit_move_to(edit_t *edit, int x, int text_x);
/* So that the caret can be seen */
void edit_scroll(edit_t *edit);
/* The text itself, where a caret can be */
void edit_draw_text(edit_t *edit, int x, int y, int w, uint32_t color);
/* What is selected, or else the caret; after the text was drawn */
void edit_draw_caret(edit_t *edit);

void edit_tick(widget_t *widget);
void edit_focus_changed(widget_t *widget, bool has_focus);
void edit_command(widget_t *widget, int cmd, int data, int id);
bool edit_text_typed(widget_t *widget, char text);
bool edit_key_down(widget_t *widget, int key, int modifiers);
void edit_mouse_down(widget_t *widget, int x, int y, enum mouse_button button, int clicks);
void edit_mouse_up(widget_t *widget, int x, int y, enum mouse_button button, int clicks);
void edit_mouse_moved(widget_t *widget, int x, int y);
bool edit_wants_focus(const widget_t *widget);
bool edit_wants_tip(const widget_t *widget);

/* -- One line of text --------------------------------------------------------- */

/* The space on both sides of the text */
#define edit_border(font)              ((font)->height < 24 ? 3 : 5)
#define edit_line_width(font, length)  ((length) * (font)->maxwidth + 2 * edit_border(font))

typedef struct edit_line
{
   edit_t edit;
   bool is_changed;           /* shown in another color */
} edit_line_t;

/* It is 2 pixels higher than 'h'. */
edit_line_t *edit_line_new(gui_object_t *boss, const font_desc_t *font, int x, int y, int w,
      int h, const char *text);
void edit_line_set(edit_line_t *line, const char *text, bool is_changed);

/* -- One of several texts ------------------------------------------------------ */

/**
  Shows the item of a menu that is selected. It sends the command of the menu, and
  can also be a text that is changed.
*/
typedef struct popup
{
   edit_t edit;
   menu_t *menu;
   char *label;
   int label_w;
   bool is_changed;
} popup_t;

/* Without the text */
#define popup_extra_width(font) ((font)->height < 24 ? 21 : 33)

popup_t *popup_new(gui_object_t *boss, const font_desc_t *font, int x, int y, int w, int h,
      const char *label, int label_w, int command);
/* After something else was selected in its menu */
void popup_update(popup_t *popup);
void popup_set_changed(popup_t *popup, bool is_changed);

RETRO_END_DECLS

#endif /* GUI_EDIT_H */
