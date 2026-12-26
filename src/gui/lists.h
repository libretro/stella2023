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

#ifndef GUI_LISTS_H
#define GUI_LISTS_H

#include "edit.h"

RETRO_BEGIN_DECLS

/* The data is the index of the item, or the first one that is shown for LIST_SCROLLED. */
#define LIST_DOUBLE_CLICKED GUI_COMMAND('L', 'I', 'd', 'b')
#define LIST_LONG_PRESSED   GUI_COMMAND('L', 'I', 'l', 'b')
#define LIST_ACTIVATED      GUI_COMMAND('L', 'I', 'a', 'c')
#define LIST_DATA_CHANGED   GUI_COMMAND('L', 'I', 'c', 'h')
#define LIST_SELECTED       GUI_COMMAND('L', 's', 'c', 'h')
#define LIST_SCROLLED       GUI_COMMAND('L', 's', 'c', 'l')
#define LIST_PARENT         GUI_COMMAND('L', 'p', 'd', 'r')
#define LIST_CHECKED        GUI_COMMAND('L', 'I', 'c', 't')

/* Any number of texts, all in one piece of memory */
typedef struct texts
{
   char *data;
   size_t size;
   size_t capacity;
   size_t *starts;
   int count;
   int max_count;             /* there is room for */
} texts_t;

#define texts_get(texts, index) ((texts)->data + (texts)->starts[index])
#define texts_clear(texts)      ((void)((texts)->count = 0), (void)((texts)->size = 0))
void texts_free(texts_t *texts);
/* It must not be one of the texts. */
void texts_add(texts_t *texts, const char *text);
void texts_replace(texts_t *texts, int index, const char *text);

/**
  A list of texts, one of which is selected and can be changed if the list is
  editable. After the texts were changed, list_update() has to be called.
*/
typedef struct list
{
   edit_t edit;
   texts_t texts;
   int rows;
   int row_h;
   int first;                 /* that is shown */
   int selected;              /* or -1 */
   int highlighted;           /* or -1; for list_highlight() */
   scroll_bar_t *bar;         /* or NULL */
   bool shows_selected;
   /* Draws something to the left of a text, and returns how wide it is; or NULL */
   int (*draw_icon)(struct list *list, int index, int x, int y, uint32_t color);
} list_t;

list_t *list_new(gui_object_t *boss, const font_desc_t *font, int x, int y, int w, int h,
      bool shows_selected, bool has_bar);
void list_update(list_t *list);
void list_set_height(list_t *list, int h);
/* Including the scroll bar */
int list_width(const widget_t *widget);

/* The item at this place of the dialog, or -1 */
int list_index_at(const list_t *list, int y);
/* Sends LIST_SELECTED, and shows it in the middle. */
void list_select(list_t *list, int index);
/* The first one if there is none with this text */
void list_select_text(list_t *list, const char *text);
/* Shows it, as something that is followed */
void list_highlight(list_t *list, int index);
/* Shows it as the first one */
void list_scroll_to(list_t *list, int index);
void list_scroll_to_end(list_t *list);

/**
  The same with a checkbox for each text
*/
typedef struct check_list
{
   list_t list;
   checkbox_t **boxes;        /* one for each row */
   bool *is_checked;          /* one for each text */
   int num_checked;           /* there is room for */
} check_list_t;

check_list_t *check_list_new(gui_object_t *boss, const font_desc_t *font, int x, int y, int w,
      int h);
/* Instead of texts_add() and list_update() */
void check_list_add(check_list_t *list, const char *text, bool is_checked);
void check_list_update(check_list_t *list);

RETRO_END_DECLS

#endif /* GUI_LISTS_H */
