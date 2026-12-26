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

#ifndef GUI_MENU_H
#define GUI_MENU_H

#include "gui_dialog.h"

RETRO_BEGIN_DECLS

/* What a menu sends if it has no command of its own; the data is the index */
#define MENU_SELECTED GUI_COMMAND('C', 'M', 's', 'l')

typedef struct menu_item
{
   char *name;
   char *tag;                 /* what it is for the program */
} menu_item_t;

/**
  A list of items that is shown above a dialog, and closed as soon as one of them is
  chosen. It can also be stepped through while it isn't shown.
*/
typedef struct menu
{
   dialog_t dialog;
   gui_object_t *target;      /* of its command */
   int command;

   menu_item_t *items;
   int count;
   int capacity;
   int selected;              /* or -1 */

   /* If there are too many, the first and the last line are for scrolling. */
   int min_w;
   int rows;                  /* of items */
   int first;
   int marked;                /* line */
   bool can_scroll;
   bool is_scrolling;         /* a button is held on one of these lines */
   int screen_x;
   int screen_y;
} menu_t;

menu_t *menu_new(gui_object_t *boss, const font_desc_t *font, int command, int min_w);
void menu_free(menu_t *menu);
void menu_clear(menu_t *menu);
/* Both are copied. */
void menu_add(menu_t *menu, const char *name, const char *tag);

/* At this place of the dialog that the boss is in, if that is inside; the item is
   selected, or none with -1 */
void menu_show(menu_t *menu, int x, int y, int item);
#define menu_is_shown(menu) ((menu)->dialog.is_visible)

/* None if there is no such item */
void menu_select(menu_t *menu, int index);
/* The one with this tag, or else the one with the other; none of both changes
   nothing */
void menu_select_tag(menu_t *menu, const char *tag, const char *other);
/* Lent; empty if nothing is selected */
const char *menu_name(const menu_t *menu);
const char *menu_tag(const menu_t *menu);
void menu_rename(menu_t *menu, const char *name);

/* Selects another one and sends the command. False if the menu is shown, or if there
   is no other one in that direction. */
bool menu_step(menu_t *menu, int direction);
bool menu_step_to(menu_t *menu, int index);

RETRO_END_DECLS

#endif /* GUI_MENU_H */
