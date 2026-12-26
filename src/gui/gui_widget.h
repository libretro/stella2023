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

#ifndef GUI_WIDGET_H
#define GUI_WIDGET_H

#include <stddef.h>
#include <stdint.h>

#include <boolean.h>
#include <retro_common_api.h>

#include "event_handler.h"
#include "fonts.h"
#include "ui_palette.h"

RETRO_BEGIN_DECLS

/* What the numbers of commands are made of */
#define GUI_COMMAND(a, b, c, d) (((a) << 24) | ((b) << 16) | ((c) << 8) | (d))

/* Those of the buttons that most dialogs have, and of what can be moved */
#define GUI_COMMAND_OK           GUI_COMMAND('O', 'K', ' ', ' ')
#define GUI_COMMAND_CLOSE        GUI_COMMAND('C', 'L', 'O', 'S')
#define GUI_COMMAND_NEXT         GUI_COMMAND('N', 'E', 'X', 'T')
#define GUI_COMMAND_PREVIOUS     GUI_COMMAND('P', 'R', 'E', 'V')
#define GUI_COMMAND_DEFAULTS     GUI_COMMAND('D', 'E', 'F', 'A')
#define GUI_COMMAND_SET_POSITION GUI_COMMAND('S', 'E', 'T', 'P')

enum gui_flag
{
   GUI_ENABLED      = 1 << 0,
   GUI_INVISIBLE    = 1 << 1,
   GUI_HIGHLIGHTED  = 1 << 2,
   GUI_BORDER       = 1 << 3,
   GUI_CLEARS_BG    = 1 << 4,
   GUI_TRACK_MOUSE  = 1 << 5,    /* wants to know where it is without a button */
   GUI_RETAIN_FOCUS = 1 << 6,
   GUI_WANTS_TAB    = 1 << 7,
   GUI_WANTS_RAW    = 1 << 8,    /* keys and buttons which are mapped, too */
   GUI_NO_BG        = 1 << 9,
   GUI_MOUSE_FOCUS  = 1 << 10
};

/* The longest tip is TIP_COLUMNS wide and has TIP_ROWS lines. */
#define TIP_COLUMNS    60
#define TIP_ROWS       5
#define TIP_MAX_LENGTH (TIP_COLUMNS * TIP_ROWS)
/* With the keys, and what a debugger may add */
#define TIP_SIZE       1024

struct dialog;
struct widget;

/* All are lent. */
typedef struct widget_list
{
   struct widget **items;
   int count;
   int capacity;
} widget_list_t;

void widget_list_add(widget_list_t *list, struct widget *widget);
void widget_list_append(widget_list_t *list, const widget_list_t *other);
int widget_list_find(const widget_list_t *list, const struct widget *widget);
#define widget_list_clear(list) ((list)->count = 0)
void widget_list_free(widget_list_t *list);

/* What the help on something is: a text of the documentation, or any page */
enum gui_help
{
   GUI_HELP_NONE,
   GUI_HELP_DOCS,
   GUI_HELP_DEBUGGER_DOCS,
   GUI_HELP_URL
};

/**
  What widgets and dialogs have in common: a place, and widgets inside. The
  place is relative to the one it is in.
*/
typedef struct gui_object
{
   struct dialog *dialog;     /* it is in, or is */
   struct widget *first;      /* the one that was added last */
   widget_list_t focus;       /* those that can have the focus, in order */
   char *help;
   void *owner;               /* the C++ object, if there is one */
   int x;
   int y;
   int w;
   int h;
   int child_y;               /* where the widgets inside begin */
   unsigned flags;            /* enum gui_flag */
   enum gui_help help_kind;
   bool is_widget;
   bool is_dirty;
   bool is_chain_dirty;       /* one of the widgets inside is */
} gui_object_t;

/* What a kind of widget does; all of these may be NULL. The position of the mouse
   is relative to the widget. */
typedef struct widget_ops
{
   void (*destroy)(struct widget *widget);
   void (*draw)(struct widget *widget, bool is_highlighted);
   void (*tick)(struct widget *widget);
   /* What it shows is in the settings. */
   void (*load)(struct widget *widget);
   void (*focus_changed)(struct widget *widget, bool has_focus);
   /* The widget at that place; itself by default */
   struct widget *(*find)(struct widget *widget, int x, int y);
   /* Including what belongs to it; the one it has by default */
   int (*width)(const struct widget *widget);
   bool (*wants_focus)(const struct widget *widget);

   /* From the widgets inside; goes to the next outer one by default */
   void (*command)(struct widget *widget, int cmd, int data, int id);

   /* True if that was for the widget */
   bool (*event)(struct widget *widget, int event);
   bool (*text)(struct widget *widget, char text);
   bool (*key_down)(struct widget *widget, int key, int modifiers);
   bool (*key_up)(struct widget *widget, int key, int modifiers);

   void (*mouse_down)(struct widget *widget, int x, int y, enum mouse_button button,
         int clicks);
   void (*mouse_up)(struct widget *widget, int x, int y, enum mouse_button button, int clicks);
   /* Highlight it by default */
   void (*mouse_entered)(struct widget *widget);
   void (*mouse_left)(struct widget *widget);
   void (*mouse_moved)(struct widget *widget, int x, int y);
   void (*mouse_wheel)(struct widget *widget, int x, int y, int direction);
   /* Whether a button that is held is pressed again and again */
   bool (*mouse_repeats)(struct widget *widget, int x, int y, enum mouse_button button);

   void (*joy_down)(struct widget *widget, int stick, int button, bool is_long);
   void (*joy_up)(struct widget *widget, int stick, int button);
   void (*joy_axis)(struct widget *widget, int stick, int axis, int dir, int button);
   bool (*joy_hat)(struct widget *widget, int stick, int hat, int dir, int button);

   bool (*has_tip)(const struct widget *widget);
   bool (*wants_tip)(const struct widget *widget);
   /* For that place; the text and the keys that were set by default */
   void (*tip)(const struct widget *widget, int x, int y, char *text, size_t size);
   /* Whether there is another one now */
   bool (*tip_changes)(const struct widget *widget, int x, int y, int new_x, int new_y);
} widget_ops_t;

/* For one that does nothing itself, but may have others inside */
extern const widget_ops_t widget_plain_ops;

/**
  Something in a dialog. All widgets are owned by what they are in, and those of
  each kind begin with this.
*/
typedef struct widget
{
   gui_object_t object;
   const widget_ops_t *ops;
   gui_object_t *boss;        /* what it is in */
   gui_object_t *target;      /* of its commands; the boss, unless that is changed */
   struct widget *next;
   const font_desc_t *font;   /* lent */
   char *tip;
   int tip_events[2];         /* or EVENT_NoType: their keys are shown, too */
   int tip_mode;
   int id;                    /* for its commands */
   uint32_t bg_color;
   uint32_t bg_color_hi;
   uint32_t bg_color_lo;
   uint32_t text_color;
   uint32_t text_color_hi;
   uint32_t text_color_lo;
   uint32_t shadow_color;
   bool has_focus;
} widget_t;

/* Replaces a text that belongs to something. False if it is the same. */
bool gui_set_text(char **text, const char *new_text);
#define gui_text(text) ((text) ? (text) : "")

/* Where it is in the dialog */
int gui_abs_x(const gui_object_t *object);
int gui_abs_y(const gui_object_t *object);
bool gui_is_visible(const gui_object_t *object);
void gui_set_dirty(gui_object_t *object);
void gui_set_chain_dirty(gui_object_t *object);
void gui_draw_chain(gui_object_t *object);
/* Everything but the object itself */
void gui_free_children(gui_object_t *object);
void gui_free_chain(widget_t *first);
void gui_object_free(gui_object_t *object);
#define gui_needs_redraw(object) ((object)->is_dirty || (object)->is_chain_dirty)

void gui_set_flags(gui_object_t *object, unsigned flags, bool update);
void gui_clear_flags(gui_object_t *object, unsigned flags, bool update);

void gui_command(gui_object_t *object, int cmd, int data, int id);
void gui_set_help(gui_object_t *object, enum gui_help kind, const char *text);
/* False if there is none */
bool gui_help_url(const gui_object_t *object, char *url, size_t size);

/* Makes one that begins with a widget and has 'size' bytes, the others are 0.
   There is always enough memory. */
void *widget_new(gui_object_t *boss, size_t size, const widget_ops_t *ops,
      const font_desc_t *font, int x, int y, int w, int h);
/* What widget_new() made, without the C++ object that owns it */
void widget_free(widget_t *widget, const widget_ops_t *ops);

/* The surface of its dialog */
surface_t *widget_surface(const widget_t *widget);
#define widget_set_dirty(widget) gui_set_dirty(&(widget)->object)
#define widget_is_enabled(widget) (((widget)->object.flags & GUI_ENABLED) != 0)
void widget_enable(widget_t *widget, bool enable);
void widget_move(widget_t *widget, int x, int y);
void widget_resize(widget_t *widget, int w, int h);
void widget_set_focus(widget_t *widget, bool has_focus);
bool widget_wants_focus(const widget_t *widget);
int widget_width(const widget_t *widget);

/* To its target */
void widget_send(const widget_t *widget, int cmd, int data);

void widget_set_tip(widget_t *widget, const char *text, int event1, int event2, int mode);
void widget_get_tip(const widget_t *widget, int x, int y, char *text, size_t size);

/* What the widgets do that have no function of their own for it */
void widget_default_tick(widget_t *widget);
void widget_default_mouse_entered(widget_t *widget);
void widget_default_mouse_left(widget_t *widget);
bool widget_default_has_tip(const widget_t *widget);
bool widget_default_wants_tip(const widget_t *widget);
void widget_default_tip(const widget_t *widget, char *text, size_t size);

void widget_draw(widget_t *widget);
void widget_tick(widget_t *widget);
void widget_load(widget_t *widget);
bool widget_event(widget_t *widget, int event);
bool widget_key_down(widget_t *widget, int key, int modifiers);
void widget_mouse_entered(widget_t *widget);
void widget_mouse_left(widget_t *widget);

/* NULL if there is none at that place */
widget_t *widget_find_in_chain(widget_t *first, int x, int y);
void widget_set_chain_dirty(widget_t *first);
/* Moves the focus: to 'widget' if the direction is 0, or to the next or previous one
   that is enabled. Returns which one has it then. */
widget_t *widget_focus_in_list(gui_object_t *object, const widget_t *widget, int direction,
      bool has_events);

/* Left or centered text in one line; what doesn't fit ends with an ellipsis */
void gui_draw_text(surface_t *surface, const font_desc_t *font, const char *text, int x, int y,
      int w, uint32_t color, enum text_align align);

RETRO_END_DECLS

#endif /* GUI_WIDGET_H */
