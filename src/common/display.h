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

#ifndef DISPLAY_H
#define DISPLAY_H

#include <stddef.h>
#include <stdint.h>

#include <boolean.h>
#include <retro_common_api.h>

#include "audio_settings.h"
#include "bezel.h"
#include "console.h"
#include "event_handler.h"
#include "input_host.h"
#include "palette.h"
#include "picture.h"
#include "settings.h"
#include "state_manager.h"
#include "ui_palette.h"
#include "video_sdl.h"

RETRO_BEGIN_DECLS

/* The smallest window that the dialogs can be shown in */
#define DISPLAY_MIN_WIDTH  640
#define DISPLAY_MIN_HEIGHT 480
/* From one size of the window to the next */
#define DISPLAY_ZOOM_STEP  0.25

enum display_type
{
   DISPLAY_NONE,
   DISPLAY_LAUNCHER,
   DISPLAY_EMULATOR,
   DISPLAY_DEBUGGER
};

enum display_status
{
   DISPLAY_OK,
   DISPLAY_TOO_LARGE,
   DISPLAY_NOT_SUPPORTED
};

enum message_position
{
   MESSAGE_TOP_LEFT,
   MESSAGE_TOP_CENTER,
   MESSAGE_TOP_RIGHT,
   MESSAGE_MIDDLE_LEFT,
   MESSAGE_MIDDLE_CENTER,
   MESSAGE_MIDDLE_RIGHT,
   MESSAGE_BOTTOM_LEFT,
   MESSAGE_BOTTOM_CENTER,
   MESSAGE_BOTTOM_RIGHT
};

/* What is shown even if nothing has changed */
#define DISPLAY_REDRAW   1     /* all of it is drawn again */
#define DISPLAY_RERENDER 2     /* as it was drawn */

typedef struct display_host
{
   void *data;
   enum event_state (*state)(void *data);
   /* NULL if there is none */
   console_t *(*console)(void *data);
   /* Returns whether it was paused. */
   bool (*pause_sound)(void *data, bool pause);
   /* The program needs a new window for what it does now. */
   void (*reopen)(void *data);
   void (*end_playback)(void *data);
   void (*take_snapshot)(void *data);
   /* False if there is no such file, or if it can't be used */
   bool (*load_image)(void *data, const char *path, video_surface_t *surface);
   void (*load_palette)(void *data, palette_t *palette);
   const char *(*bezel_directory)(void *data);

   /* The dialogs of a state; the first returns whether they must be drawn. */
   bool (*update_dialogs)(void *data);
   void (*draw_dialogs)(void *data, bool all);
   void (*render_dialogs)(void *data);
   /* They can be shown in a window of another size. */
   bool (*can_resize_dialogs)(void *data);

   const audio_settings_t *audio_settings;   /* lent */
   state_manager_t *states;                  /* lent */
} display_host_t;

/* What can be adjusted of the custom palette and the filter */
enum palette_adjustable
{
   PALETTE_PHASE_SHIFT,
   PALETTE_RED_SCALE,
   PALETTE_GREEN_SCALE,
   PALETTE_BLUE_SCALE,
   PALETTE_RED_SHIFT,
   PALETTE_GREEN_SHIFT,
   PALETTE_BLUE_SHIFT,
   PALETTE_HUE,               /* from here on, of all palettes */
   PALETTE_SATURATION,
   PALETTE_CONTRAST,
   PALETTE_BRIGHTNESS,
   PALETTE_GAMMA,
   PALETTE_NUM_ADJUSTABLES
};

#define FILTER_NUM_ADJUSTABLES 5

/**
  The picture of the TIA, with all that a TV does to it. See tia_view.c.
*/
typedef struct tia_view
{
   picture_t picture;
   palette_t palette;
   enum palette_adjustable palette_adjustable;
   int filter_adjustable;

   video_surface_t image;     /* its pixels are only those of the GPU */
   video_surface_t lines;     /* the scanlines or the mask of the tube */
   video_surface_t shade;     /* darkens it */

   /* A snapshot is to be taken of the next picture; with phosphor it is a mix of
      this one and the one before. */
   bool has_snapshot;
   uint32_t *before;
} tia_view_t;

typedef struct display_message
{
   char text[256];
   char value_text[32];       /* of the gauge */
   bool has_gauge;
   float value;               /* in percent */
   int width;
   int height;
   enum message_position position;
   video_surface_t surface;
   int counter;               /* frames until it is gone */
   bool is_shown;
   bool is_changed;
} display_message_t;

/* The size of a display of the computer */
typedef struct display_monitor
{
   int width;                 /* for a window */
   int height;
   int scale;                 /* 2 with 'hidpi', for all but the TIA */
   bool can_scale;
} display_monitor_t;

typedef struct display_mode
{
   video_rect_t image;        /* within the window */
   int width;                 /* of the window */
   int height;
   bool is_fullscreen;
   bool is_stretched;         /* over all of it */
   double zoom;
   char description[48];
} display_mode_t;

/**
  All that is seen: the window with the picture of the TIA, the bezel around it,
  the dialogs, and the messages above all of them.
*/
typedef struct display
{
   settings_t *settings;      /* lent */
   display_host_t host;
   video_t video;
   display_monitor_t monitors[VIDEO_MAX_DISPLAYS];
   bool has_logged;

   enum display_type type;
   int image_width;           /* before it is zoomed */
   int image_height;
   display_mode_t mode;

   tia_view_t view;
   bezel_t bezel;

   /* Both are lent; there are no messages without. */
   const font_desc_t *font;
   const font_desc_t *info_font;
   double min_zoom;           /* so that the dialogs fit */
   uint32_t palette[UI_NUM_COLORS];

   display_message_t message;
   video_surface_t stats;
   int stats_width;
   int stats_height;
   bool has_stats;            /* wanted, and also shown now */
   bool shows_stats;
   uint32_t last_scanlines;

   int pause_counter;         /* until "Paused" is shown again */
   int playback_counter;      /* until the next state */
   bool is_pending;           /* it has to be rendered again */
   bool is_grabbed;           /* the mouse */
} display_t;

/* False if there is no video. 'host' is copied. It may not be moved. */
bool display_init(display_t *display, settings_t *settings, const display_host_t *host);
void display_free(display_t *display);
void display_set_fonts(display_t *display, const font_desc_t *font, const font_desc_t *info_font,
      double min_zoom);

/* A window for something with this size; 'is_scaled' if that is for a normal
   resolution. */
enum display_status display_open(display_t *display, const char *title, enum display_type type,
      int width, int height, bool is_scaled);
void display_save(display_t *display);

/* Not for the emulation; 'flags' are those above. */
void display_update(display_t *display, int flags);
void display_show_frame(display_t *display, float frames_per_second);
void display_state_changed(display_t *display);

/* What a window of this type is on, or was the last time; with DISPLAY_NONE, what
   the current one is wanted on */
int display_get_monitor(const display_t *display, enum display_type type);
/* For the dialogs */
int display_get_scale(const display_t *display);
double display_max_zoom(const display_t *display);
#define display_min_zoom(display) ((display)->min_zoom * display_get_scale(display))

/* Messages */
void display_say(display_t *display, const char *text);
void display_say_at(display_t *display, const char *text, enum message_position position,
      bool is_forced);
void display_gauge(display_t *display, const char *what, const char *text, float value, float min,
      float max);
void display_show_stats(display_t *display, bool show);
/* Hides all of them, or shows the ones that stay again */
void display_enable_messages(display_t *display, bool enable);

/* Colors: those of the TIA are 0x00RRGGBB. */
void display_set_palette(display_t *display, const uint32_t colors[256]);
void display_set_ui_palette(display_t *display);

/* The mouse */
void display_update_cursor(display_t *display);
bool display_can_grab_mouse(const display_t *display);

/* One of the hotkeys: the ones for the picture and the window. False if it is
   another one. */
bool display_adjust(display_t *display, enum adjustment what, int direction);

/* ---------------------------------------------------------------------- */
/* In tia_view.c                                                          */
/* ---------------------------------------------------------------------- */

bool tia_view_init(display_t *display);
void tia_view_free(display_t *display);
/* There is another window or console */
void tia_view_open(display_t *display);
void tia_view_render(display_t *display, bool is_shaded);
/* The settings may have changed */
void tia_view_update_scaling(display_t *display);

void tia_view_set_filter(display_t *display, enum ntsc_preset preset, bool say);
void tia_view_change_filter(display_t *display, int direction);
void tia_view_select_filter_adjustable(display_t *display, int direction);
/* 'which' is one of those of ntsc_setup_t, by its place, or -1 for the current one */
void tia_view_change_filter_adjustable(display_t *display, int which, int direction);
void tia_view_save_filter(display_t *display);

/* By the settings; does nothing if there is no console */
void tia_view_update_palette(display_t *display);
void tia_view_change_palette(display_t *display, int direction);
void tia_view_select_palette_adjustable(display_t *display, int direction);
void tia_view_change_palette_adjustable(display_t *display, int which, int direction);
void tia_view_save_palette(display_t *display);

/* For the dialogs: percent, or tenths of a degree for the shifts */
int palette_get_adjustable(const palette_t *palette, enum palette_adjustable which,
      enum console_timing timing);
void palette_set_adjustable(palette_t *palette, enum palette_adjustable which,
      enum console_timing timing, int value);
int filter_get_adjustable(const ntsc_setup_t *setup, int which);
void filter_set_adjustable(ntsc_setup_t *setup, int which, int percent);

void tia_view_change_scanlines(display_t *display, int direction);
void tia_view_change_mask(display_t *display, int direction);

/* The picture again, but without messages and with a better phosphor */
void tia_view_render_snapshot(display_t *display);
/* Just the pixels, each twice as wide as high. The surface is to be freed; false
   if there is no memory. */
bool tia_view_copy(display_t *display, surface_t *surface);
void tia_view_describe(display_t *display, char *text, size_t size);

RETRO_END_DECLS

#endif /* DISPLAY_H */
