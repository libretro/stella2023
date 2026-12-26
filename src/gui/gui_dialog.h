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

#ifndef GUI_DIALOG_H
#define GUI_DIALOG_H

#include "app.h"
#include "app_gui.h"
#include "video_sdl.h"
#include "gui_widget.h"
#include "widgets.h"

RETRO_BEGIN_DECLS

#define GUI_COMMAND_HELP GUI_COMMAND('D', 'l', 'H', 'p')

/**
  The text that is shown for the widget which the mouse has been at for a while.
*/
typedef struct tip
{
   struct dialog *dialog;
   const font_desc_t *font;   /* lent */
   const widget_t *widget;    /* that it is for */
   const widget_t *hovered;   /* that the mouse is at */
   int timer;
   int mouse_x;
   int mouse_y;
   int x;                     /* where the mouse was when it was shown */
   int y;
   bool is_shown;
   bool has_surface;
   video_surface_t surface;
} tip_t;

void tip_init(tip_t *tip, struct dialog *dialog, const font_desc_t *font);
void tip_free(tip_t *tip);
void tip_set_font(tip_t *tip, const font_desc_t *font);
/* For each frame that the widget at the mouse wants one */
void tip_request(tip_t *tip);
void tip_hide(tip_t *tip);
void tip_move(tip_t *tip, const widget_t *hovered, int x, int y);
void tip_render(tip_t *tip);

/* What a kind of dialog does. Those which are NULL do what the function
   dialog_default_..() does, or nothing if there is none. The position of the mouse
   is relative to the dialog. */
typedef struct dialog_ops
{
   void (*destroy)(struct dialog *dialog);
   /* What it shows is in the settings. */
   void (*load)(struct dialog *dialog);
   void (*place)(struct dialog *dialog);
   void (*draw)(struct dialog *dialog);
   /* It was shown; anything above it can be, too. */
   void (*rendered)(struct dialog *dialog);
   void (*tick)(struct dialog *dialog);
   void (*command)(struct dialog *dialog, int cmd, int data, int id);
   void (*cancel)(struct dialog *dialog);
   /* Whether a joystick control that is held is sent again and again */
   bool (*joy_repeats)(struct dialog *dialog);

   void (*event)(struct dialog *dialog, int event);
   void (*text)(struct dialog *dialog, char text);
   void (*key_down)(struct dialog *dialog, int key, int modifiers, bool is_repeated);
   void (*key_up)(struct dialog *dialog, int key, int modifiers);
   void (*mouse_down)(struct dialog *dialog, int x, int y, enum mouse_button button,
         int clicks);
   void (*mouse_up)(struct dialog *dialog, int x, int y, enum mouse_button button, int clicks);
   void (*mouse_moved)(struct dialog *dialog, int x, int y);
   void (*mouse_wheel)(struct dialog *dialog, int x, int y, int direction);
   bool (*mouse_repeats)(struct dialog *dialog, int x, int y, enum mouse_button button);
   void (*joy_down)(struct dialog *dialog, int stick, int button, bool is_long);
   void (*joy_up)(struct dialog *dialog, int stick, int button);
   void (*joy_axis)(struct dialog *dialog, int stick, int axis, int dir, int button);
   bool (*joy_hat)(struct dialog *dialog, int stick, int hat, int dir, int button);
   /* What an axis is for */
   int (*axis_event)(struct dialog *dialog, int stick, int axis, int dir, int button);
} dialog_ops_t;

/* The widgets of a tab that can have the focus, and the one that had it last */
typedef struct tab_focus
{
   widget_t *widget;
   widget_list_t list;
} tab_focus_t;

typedef struct tabs_focus
{
   tabs_t *tabs;              /* or NULL */
   tab_focus_t *pages;
   int count;
   int current;
} tabs_focus_t;

/**
  A dialog: widgets with a surface of their own.
*/
typedef struct dialog
{
   gui_object_t object;
   const dialog_ops_t *ops;
   app_dialogs_t *stack;      /* it is shown in */
   const font_desc_t *font;   /* lent */
   char *title;
   int title_h;               /* included in the height */

   widget_t *hovered;
   widget_t *focused;
   widget_t *dragged;         /* that the button was pressed on */
   widget_t *default_button;
   widget_t *extra_button;
   widget_t *ok_button;
   widget_t *cancel_button;
   button_t *help_button;

   /* What the order of the focus is made of: that of the active tabs, those of
      the dialog itself, then the buttons */
   tabs_focus_t *tab_groups;
   int num_tab_groups;
   int tab_group;
   widget_list_t own;
   widget_list_t buttons;

   int max_w;                 /* that it wants */
   int max_h;
   int layer;
   bool is_visible;
   bool can_cancel;           /* without a button for it */
   bool has_no_shade;         /* doesn't darken the one below it */
   bool has_surface;
   bool has_shade;
   video_surface_t surface;
   video_surface_t shade;
   tip_t tip;
} dialog_t;

/* The sizes that all dialogs are made of */
#define dialog_line_height(dialog)   font_line_height((dialog)->font)
#define dialog_button_height(dialog) ((int)(dialog_line_height(dialog) * 1.25))
#define dialog_button_gap(dialog)    ((dialog)->font->maxwidth)
#define dialog_h_border(dialog)      ((int)((dialog)->font->maxwidth * 1.25))
#define dialog_v_border(dialog)      ((dialog)->font->height / 2)
#define dialog_v_gap(dialog)         ((dialog)->font->height / 4)
#define dialog_indent(dialog)        ((dialog)->font->maxwidth * 2)
int dialog_button_width(const dialog_t *dialog, const char *text);

/* It begins with a dialog and has 'size' bytes, the others are 0. */
void *dialog_new(app_dialogs_t *stack, size_t size, const dialog_ops_t *ops,
      const font_desc_t *font, const char *title, int x, int y, int w, int h);
/* What dialog_new() made, without the C++ object that owns it */
void dialog_free(dialog_t *dialog);
/* Without widgets */
void dialog_clear(dialog_t *dialog);

void dialog_open(dialog_t *dialog);
void dialog_close(dialog_t *dialog);
void dialog_set_title(dialog_t *dialog, const char *title);
void dialog_set_size(dialog_t *dialog, int w, int h, int max_w, int max_h);
/* 1 to 4 are the corners; everything else is the center */
void dialog_place_at(dialog_t *dialog, int position);
/* The largest size; false if the window is smaller than all of them are for */
bool dialog_get_bounds(const dialog_t *dialog, int *w, int *h);
/* Whether it doesn't fit any more, or could be larger; with these bounds */
bool dialog_should_resize(const dialog_t *dialog, int *w, int *h);

/* The button is there if there is any help. */
void dialog_update_help(dialog_t *dialog);

/* Which widgets can have the focus, in order */
void dialog_add_focus(dialog_t *dialog, widget_t *widget);
int dialog_add_focus_list(dialog_t *dialog, const widget_list_t *list);
int dialog_add_tab_focus_list(dialog_t *dialog, const widget_list_t *list, const tabs_t *tabs,
      int tab);
void dialog_add_tabs(dialog_t *dialog, tabs_t *tabs);
void dialog_set_focus(dialog_t *dialog, const widget_t *widget);
void dialog_release_focus(dialog_t *dialog);

/* The buttons at the bottom, in the order of the focus; they are added to the list,
   too. There is an extra one if it has a text. */
void dialog_add_ok(dialog_t *dialog, widget_list_t *list, const font_desc_t *font,
      const char *ok, int button_w);
void dialog_add_ok_cancel(dialog_t *dialog, widget_list_t *list, const font_desc_t *font,
      const char *ok, const char *cancel, bool is_ok_first, int button_w);
void dialog_add_defaults_ok_cancel(dialog_t *dialog, widget_list_t *list,
      const font_desc_t *font, const char *defaults, const char *extra, int extra_command,
      const char *ok, const char *cancel, bool is_ok_first);

void dialog_redraw(dialog_t *dialog, bool all);
void dialog_render(dialog_t *dialog);
void dialog_tick(dialog_t *dialog);
void dialog_command(dialog_t *dialog, int cmd, int data, int id);

void dialog_default_place(dialog_t *dialog);
void dialog_default_draw(dialog_t *dialog);
void dialog_default_tick(dialog_t *dialog);
void dialog_default_command(dialog_t *dialog, int cmd, int data, int id);
void dialog_default_text(dialog_t *dialog, char text);
void dialog_default_key_down(dialog_t *dialog, int key, int modifiers, bool is_repeated);
void dialog_default_key_up(dialog_t *dialog, int key, int modifiers);
void dialog_default_mouse_down(dialog_t *dialog, int x, int y, enum mouse_button button,
      int clicks);
void dialog_default_mouse_up(dialog_t *dialog, int x, int y, enum mouse_button button,
      int clicks);
void dialog_default_mouse_moved(dialog_t *dialog, int x, int y);
void dialog_default_mouse_wheel(dialog_t *dialog, int x, int y, int direction);
bool dialog_default_mouse_repeats(dialog_t *dialog, int x, int y, enum mouse_button button);
void dialog_default_joy_down(dialog_t *dialog, int stick, int button, bool is_long);
void dialog_default_joy_up(dialog_t *dialog, int stick, int button);
void dialog_default_joy_axis(dialog_t *dialog, int stick, int axis, int dir, int button);
bool dialog_default_joy_hat(dialog_t *dialog, int stick, int hat, int dir, int button);
int dialog_default_axis_event(dialog_t *dialog, int stick, int axis, int dir, int button);

/* -- All that are shown ------------------------------------------------------ */

#define DIALOGS_MAX 50

/**
  The dialogs of a state of the program, each above the one before. What happens is
  for the last one. The functions of app_gui.h are for these.
*/
struct app_dialogs
{
   app_t *app;
   /* The first one, which is made if it isn't there */
   dialog_t *(*base)(app_dialogs_t *stack);
   void *owner;               /* the C++ object */
   dialog_t *dialogs[DIALOGS_MAX];
   int count;

   uint64_t time;             /* now; all of these are in milliseconds */

   /* What is held: when it is to be sent again */
   enum mouse_button button;
   int button_x;
   int button_y;
   uint64_t button_time;

   int joy_stick;             /* or -1 */
   int joy_button;
   uint64_t joy_time;
   uint64_t joy_long_time;
   bool ignore_joy_up;

   int axis_stick;            /* or -1 */
   int axis;
   int axis_dir;
   uint64_t axis_time;

   int hat_stick;             /* or -1 */
   int hat;
   int hat_dir;
   uint64_t hat_time;

   int clicks;
   int click_x;
   int click_y;
   uint64_t click_time;
};

void dialogs_init(app_dialogs_t *stack, app_t *app, dialog_t *(*base)(app_dialogs_t *stack),
      void *owner);
#define dialogs_top(stack) ((stack)->count ? (stack)->dialogs[(stack)->count - 1] : NULL)
/* Another one instead of one that is gone */
/* Returns how many there are then */
int dialogs_push(app_dialogs_t *stack, dialog_t *dialog);
void dialogs_replace(app_dialogs_t *stack, const dialog_t *old, dialog_t *dialog);

RETRO_END_DECLS

#endif /* GUI_DIALOG_H */
