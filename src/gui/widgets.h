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

#ifndef GUI_WIDGETS_H
#define GUI_WIDGETS_H

#include "icons.h"
#include "gui_widget.h"

RETRO_BEGIN_DECLS

/* -- Text ------------------------------------------------------------------- */

/* What a text with a link sends when it is clicked */
#define TEXT_CLICKED  GUI_COMMAND('S', 'T', 'c', 'l')
#define TEXT_OPEN_URL GUI_COMMAND('S', 'T', 'o', 'u')

typedef struct text_widget
{
   widget_t widget;
   char *text;
   char *url;
   enum text_align align;
   int command;
   size_t link_start;         /* or TEXT_NO_LINK */
   int link_length;
   bool is_link_underlined;
   bool is_editable;          /* for those that are more than a text */
} text_widget_t;

extern const widget_ops_t text_widget_ops;

/* With a width of -1 it is as large as the text. */
text_widget_t *text_widget_new(gui_object_t *boss, const font_desc_t *font, int x, int y,
      int w, int h, const char *text, enum text_align align, uint32_t shadow);
void text_widget_set(text_widget_t *widget, const char *text);
void text_widget_set_link(text_widget_t *widget, size_t start, int length, bool is_underlined);
/* 'text' is what of the text leads to 'url', which is it itself if that is empty,
   and it replaces the 'placeholder' if there is one. Without an URL it is the one
   in the text. Returns whether there is one. */
bool text_widget_set_url(text_widget_t *widget, const char *url, const char *text,
      const char *placeholder);

/* -- Button ----------------------------------------------------------------- */

typedef struct button
{
   text_widget_t text;
   icon_t icon;               /* no bitmap if there is only a text */
   int icon_gap;
   bool has_text;
   bool is_repeated;          /* as long as it is held */
} button_t;

extern const widget_ops_t button_ops;

button_t *button_new(gui_object_t *boss, const font_desc_t *font, int x, int y, int w, int h,
      const char *text, int command, bool is_repeated);
/* With both; the width is that of what isn't one of them */
button_t *button_new_icon(gui_object_t *boss, const font_desc_t *font, int x, int y, int w,
      int h, const icon_t *icon, int gap, const char *text, int command, bool is_repeated);
void button_set_icon(button_t *button, const icon_t *icon);

/* -- Checkbox --------------------------------------------------------------- */

enum checkbox_fill
{
   CHECKBOX_NORMAL,
   CHECKBOX_INACTIVE,
   CHECKBOX_CIRCLE            /* only for small fonts */
};

typedef struct checkbox
{
   button_t button;
   const uint32_t *images[2]; /* normal and inactive */
   const uint32_t *image;
   int box_y;
   int text_y;
   int box_size;
   bool is_checked;
   bool is_changed;           /* shown in another color */
   bool has_box;
} checkbox_t;

extern const widget_ops_t checkbox_ops;

#define checkbox_box_size(font) ((font)->height < 24 ? 14 : 22)
/* To the left of the text */
#define checkbox_prefix_size(font) \
   ((int)(checkbox_box_size(font) + (font)->maxwidth * 0.75))

checkbox_t *checkbox_new(gui_object_t *boss, const font_desc_t *font, int x, int y,
      const char *text, int command);
void checkbox_set_editable(checkbox_t *checkbox, bool is_editable);
void checkbox_set_fill(checkbox_t *checkbox, enum checkbox_fill fill);
void checkbox_set(checkbox_t *checkbox, bool is_checked, bool is_changed);

/* -- Radio button ----------------------------------------------------------- */

/* One of several buttons is always chosen. The group belongs to them, and is gone with
   the last one. */
typedef struct radio_group
{
   widget_list_t buttons;
   int selected;
} radio_group_t;

typedef struct radio
{
   checkbox_t checkbox;
   radio_group_t *group;
} radio_t;

extern const widget_ops_t radio_ops;

radio_group_t *radio_group_new(void);
void radio_group_select(radio_group_t *group, int index);
radio_t *radio_new(gui_object_t *boss, const font_desc_t *font, int x, int y, const char *text,
      radio_group_t *group, int command);

/* -- Slider ----------------------------------------------------------------- */

typedef struct slider
{
   button_t button;
   char *value_text;
   char *unit;
   int value;
   int step;
   int min;
   int max;
   int text_width;
   int value_width;
   int value_gap;
   int ticks;                 /* intervals */
   bool has_sign;             /* "+" as well */
   bool is_dragged;
} slider_t;

extern const widget_ops_t slider_ops;

/* 'w' is that of the slider alone. The widths of the text and the value may be 0:
   as wide as the text, and no value. */
slider_t *slider_new(gui_object_t *boss, const font_desc_t *font, int x, int y, int w, int h,
      const char *text, int text_width, int command, int value_width, const char *unit,
      int value_gap, bool has_sign);
#define slider_value(slider) \
   ((slider)->value < (slider)->min ? (slider)->min : \
    (slider)->value > (slider)->max ? (slider)->max : (slider)->value)
void slider_set(slider_t *slider, int value);
void slider_set_min(slider_t *slider, int min);
void slider_set_max(slider_t *slider, int max);
void slider_set_step(slider_t *slider, int step);
/* Instead of the value itself, as long as that is the same */
void slider_set_value_text(slider_t *slider, const char *text);
void slider_set_value_number(slider_t *slider, int number);
void slider_set_unit(slider_t *slider, const char *unit);
void slider_set_ticks(slider_t *slider, int intervals);

/* -- Time line --------------------------------------------------------------- */

/* Like a slider, but its steps are not equally far apart. */
typedef struct time_line
{
   button_t button;
   int *steps;                /* where they are, from the left */
   int count;
   int capacity;
   int value;                 /* index of a step */
   int min;
   int max;
   int text_width;
   bool is_dragged;
} time_line_t;

extern const widget_ops_t time_line_ops;

time_line_t *time_line_new(gui_object_t *boss, const font_desc_t *font, int x, int y, int w,
      int h, const char *text, int command);
void time_line_set(time_line_t *line, int value);
/* In any unit; the last one is at the right end */
void time_line_set_steps(time_line_t *line, const int *steps, int count);

/* -- Color -------------------------------------------------------------------- */

/* Shows one of the palette */
typedef struct color_box
{
   widget_t widget;
   uint32_t color;
   bool has_frame;
   bool is_crossed;           /* out */
} color_box_t;

extern const widget_ops_t color_box_ops;

color_box_t *color_box_new(gui_object_t *boss, const font_desc_t *font, int x, int y, int w,
      int h, bool has_frame);
void color_box_set(color_box_t *box, uint32_t color);
void color_box_cross(color_box_t *box, bool is_crossed);

/* -- Scroll bar ------------------------------------------------------------- */

enum scroll_part
{
   SCROLL_NONE,
   SCROLL_UP,
   SCROLL_DOWN,
   SCROLL_SLIDER,
   SCROLL_PAGE_UP,
   SCROLL_PAGE_DOWN
};

/* Sends GUI_COMMAND_SET_POSITION. After a change of the first three,
   scroll_bar_update() has to be called. */
typedef struct scroll_bar
{
   widget_t widget;
   int count;
   int per_page;
   int pos;
   int wheel_lines;           /* 0 for those of the settings */

   enum scroll_part part;     /* that the mouse is at */
   enum scroll_part dragged;
   int slider_h;
   int slider_y;
   int drag_y;                /* within the slider */
} scroll_bar_t;

extern const widget_ops_t scroll_bar_ops;

#define scroll_bar_width(font) ((font)->height < 24 ? 15 : 23)

scroll_bar_t *scroll_bar_new(gui_object_t *boss, const font_desc_t *font, int x, int y, int w,
      int h);
void scroll_bar_update(scroll_bar_t *bar);
void scroll_bar_wheel(scroll_bar_t *bar, int direction);

/* -- Tabs ------------------------------------------------------------------- */

/* Sent with the ID of the widget when another tab is shown */
#define TABS_CHANGED GUI_COMMAND('T', 'B', 'C', 'H')

/* Widths of a tab: as wide as the others, or as its title */
#define TAB_NO_WIDTH   0
#define TAB_AUTO_WIDTH -1

typedef struct tab
{
   char *title;
   widget_t *first;           /* while it isn't the active one */
   widget_t *parent;          /* lent; this one is loaded when the tab is shown */
   int width;
   bool is_disabled;
} tab_t;

/* The widgets that are added belong to the active tab, which is the last one that
   was added. */
typedef struct tabs
{
   widget_t widget;
   tab_t *tabs;
   int count;
   int active;                /* or -1 */
   int tab_width;
   int tab_height;
   bool was_loaded;
} tabs_t;

extern const widget_ops_t tabs_ops;

tabs_t *tabs_new(gui_object_t *boss, const font_desc_t *font, int x, int y, int w, int h);
/* Returns its index */
int tabs_add(tabs_t *tabs, const char *title, int width);
/* With 'show', the dialog is told. */
void tabs_activate(tabs_t *tabs, int index, bool show);
/* All of them once, so that the dialog knows their widgets */
void tabs_announce(tabs_t *tabs);
void tabs_cycle(tabs_t *tabs, int direction);
/* Never NULL; without one, an empty widget is made for it. */
widget_t *tabs_get_parent(tabs_t *tabs, int index);

RETRO_END_DECLS

#endif /* GUI_WIDGETS_H */
