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

#include <math.h>
#include <stdio.h>
#include <string.h>

#include <compat/strl.h>
#include <string/stdstring.h>

#include "display.h"
#include "logger.h"

#define MIN(a, b)          ((a) < (b) ? (a) : (b))
#define MAX(a, b)          ((a) > (b) ? (a) : (b))
#define CLAMP(a, min, max) ((a) < (min) ? (min) : (a) > (max) ? (max) : (a))

/* Two seconds, in frames */
#define MESSAGE_TIME  120
/* In characters */
#define MESSAGE_WIDTH 56
#define GAUGE_WIDTH   30

#define get_state(display)   (display)->host.state((display)->host.data)
#define get_console(display) (display)->host.console((display)->host.data)
/* As precise as it always was, so that the picture has the same size */
#define get_zoom(display)    ((double)(float)settings_get_double((display)->settings, "tia.zoom"))

/* The TIA is seen, perhaps behind a dialog. */
static bool has_picture(const display_t *display)
{
   const enum event_state state = get_state(display);

   return state != EVENT_STATE_DEBUGGER && state != EVENT_STATE_LAUNCHER &&
      state != EVENT_STATE_NONE;
}

static float get_frame_rate(const display_t *display)
{
   const console_t *console = get_console(display);

   return console ? console_frame_rate(console) : 0.0f;
}

/* ---------------------------------------------------------------------- */
/* Monitors                                                               */
/* ---------------------------------------------------------------------- */

static void find_monitors(display_t *display)
{
   int i;
   int width, height;
   /* For developers: use another size than that of the desktop */
   const bool has_size = sscanf(settings_get(display->settings, "maxres"), "%dx%d", &width,
         &height) == 2 && width > 0 && height > 0;

   for (i = 0; i < display->video.num_displays; i++)
   {
      display_monitor_t *monitor = &display->monitors[i];

      monitor->width     = MAX(has_size ? width : display->video.displays[i].window_width,
            DISPLAY_MIN_WIDTH);
      monitor->height    = MAX(has_size ? height : display->video.displays[i].window_height,
            DISPLAY_MIN_HEIGHT);
      monitor->can_scale = monitor->width / 2 >= DISPLAY_MIN_WIDTH &&
         monitor->height / 2 >= DISPLAY_MIN_HEIGHT;
      monitor->scale     = monitor->can_scale && settings_get_bool(display->settings, "hidpi") ?
         2 : 1;
   }
}

/* Where the settings have the monitor and the position of a window */
static const char *get_monitor_key(enum display_type type)
{
   static const char *const keys[] = { NULL, "launcherdisplay", "display", "dbg.display" };

   return keys[type];
}

static const char *get_position_key(enum display_type type)
{
   static const char *const keys[] = { NULL, "launcherpos", "windowedpos", "dbg.pos" };

   return keys[type];
}

int display_get_monitor(const display_t *display, enum display_type type)
{
   int monitor = 0;

   if (type != DISPLAY_NONE && type == display->type)
      monitor = video_get_display(&display->video);
   else
   {
      const char *key = get_monitor_key(type != DISPLAY_NONE ? type : display->type);

      if (key)
         monitor = settings_get_int(display->settings, key);
   }
   return CLAMP(monitor, 0, MAX(display->video.num_displays - 1, 0));
}

int display_get_scale(const display_t *display)
{
   return display->monitors[display_get_monitor(display, DISPLAY_NONE)].scale;
}

double display_max_zoom(const display_t *display)
{
   double zoom                      = 1.0;
   const display_monitor_t *monitor =
      &display->monitors[display_get_monitor(display, DISPLAY_EMULATOR)];

   while ((int)(TIA_VIEWABLE_WIDTH * bezel_ratio_x(&display->bezel) *
            (zoom + DISPLAY_ZOOM_STEP)) <= monitor->width &&
         (int)(TIA_VIEWABLE_HEIGHT * bezel_ratio_y(&display->bezel) *
            (zoom + DISPLAY_ZOOM_STEP)) <= monitor->height)
      zoom += DISPLAY_ZOOM_STEP;
   return zoom;
}

/* A desktop that is too small for the smallest one has the largest. */
static double limit_zoom(const display_t *display, double zoom)
{
   const double min = display_min_zoom(display);
   const double max = display_max_zoom(display);

   return CLAMP(zoom, min, max);
}

/* ---------------------------------------------------------------------- */
/* The window                                                             */
/* ---------------------------------------------------------------------- */

static void save_position(display_t *display)
{
   if (!display->video.window || display->type == DISPLAY_NONE)
      return;
   settings_set_int(display->settings, get_monitor_key(display->type),
         video_get_display(&display->video));
   if (video_is_positioned(&display->video))
   {
      int x, y;
      char text[40];

      video_get_position(&display->video, &x, &y);
      sprintf(text, "%dx%d", x, y);
      settings_set(display->settings, get_position_key(display->type), text);
   }
}

void display_save(display_t *display)
{
   save_position(display);
}

static int round_up(double value)
{
   return (int)(value + 0.5);
}

/* Where the image is in the window, and how large both are */
static void find_mode(display_t *display)
{
   video_rect_t surround;
   int w                      = display->image_width;
   int h                      = display->image_height;
   const settings_t *settings = display->settings;
   const bezel_t *bezel       = &display->bezel;
   display_mode_t *mode       = &display->mode;
   const double ratio_x       = bezel_ratio_x(bezel);
   const double ratio_y       = bezel_ratio_y(bezel);

   mode->is_fullscreen  = settings_get_bool(settings, "fullscreen");
   mode->is_stretched   = false;
   mode->zoom           = 1.0;
   mode->description[0] = '\0';
   if (mode->is_fullscreen)
   {
      const int monitor = display_get_monitor(display, DISPLAY_NONE);

      mode->width  = display->video.displays[monitor].width;
      mode->height = display->video.displays[monitor].height;
      if (has_picture(display))
      {
         const double overscan = 1.0 - settings_get_int(settings, "tia.fs_overscan") / 100.0;
         const double part_x   = w / (mode->width / ratio_x);
         const double part_y   = h / (mode->height / ratio_y);

         mode->zoom = 1.0 / MAX(part_x, part_y);
         /* Every pixel should have the same size then. */
         if (!settings_get_bool(settings, "tia.correct_aspect"))
            mode->zoom = (int)mode->zoom;

         mode->is_stretched = settings_get_bool(settings, "tia.fs_stretch");
         if (mode->is_stretched)
         {
            w = round_up(mode->width * overscan / ratio_x);
            h = round_up(mode->height * overscan / ratio_y);
            strcpy(mode->description, "Fullscreen: Ignore aspect, full stretch");
         }
         else
         {
            w = round_up(w * overscan * mode->zoom);
            h = round_up(h * overscan * mode->zoom);
            strcpy(mode->description, "Fullscreen: Preserve aspect, no stretch");
         }
      }
   }
   else if (has_picture(display))
   {
      mode->zoom   = get_zoom(display);
      w            = (int)(w * mode->zoom);
      h            = (int)(h * mode->zoom);
      mode->width  = round_up(w * ratio_x);
      mode->height = round_up(h * ratio_y);
      sprintf(mode->description, "%g%%", mode->zoom * 100);
   }
   else
   {
      mode->width  = w;
      mode->height = h;
   }
   w = MIN(w, mode->width);
   h = MIN(h, mode->height);

   /* The bezel is in the center, and the image within it. */
   surround.w    = MIN(mode->width, round_up(w * ratio_x));
   surround.h    = MIN(mode->height, round_up(h * ratio_y));
   surround.x    = (mode->width - surround.w) / 2;
   surround.y    = (mode->height - surround.h) / 2;
   mode->image.x = surround.x + bezel->window.x * w / bezel->window.w;
   mode->image.y = surround.y + bezel->window.y * h / bezel->window.h;
   mode->image.w = w;
   mode->image.h = h;
}

static bool apply_mode(display_t *display)
{
   video_mode_t mode;
   bool was_paused, ok;
   settings_t *settings       = display->settings;
   const display_host_t *host = &display->host;
   const console_t *console   = get_console(display);

   if (has_picture(display))
      bezel_load(display);
   find_mode(display);

   memset(&mode, 0, sizeof(mode));
   mode.width         = display->mode.width;
   mode.height        = display->mode.height;
   mode.is_fullscreen = display->mode.is_fullscreen;
   mode.refresh_rate  = console ? console_refresh_rate(console) : 0;
   if (display->type != DISPLAY_NONE)
   {
      mode.display = settings_get_int(settings, get_monitor_key(display->type));
      if (sscanf(settings_get(settings, get_position_key(display->type)), "%dx%d", &mode.x,
               &mode.y) != 2)
         mode.x = mode.y = 0;
   }

   /* It can take some time, and the last sound would be repeated until then. */
   was_paused = host->pause_sound(host->data, true);
   if ((ok = video_set_mode(&display->video, &mode)))
   {
      /* What it is now, which may not be what was asked for */
      settings_set(settings, "fullscreen", video_is_fullscreen(&display->video) ? "1" : "0");
      if (has_picture(display))
      {
         tia_view_open(display);
         if (video_is_fullscreen(&display->video))
            settings_set(settings, "tia.fs_stretch", display->mode.is_stretched ? "1" : "0");
         else
            settings_set_double(settings, "tia.zoom", display->mode.zoom);
         bezel_place(display);
      }
      video_reload_surfaces(&display->video);
      display_update(display, DISPLAY_REDRAW);
      display_update_cursor(display);
      display->is_pending = true;
   }
   else
      logger_error("ERROR: Couldn't initialize video subsystem");
   host->pause_sound(host->data, was_paused);
   return ok;
}

static void open_messages(display_t *display)
{
   const font_desc_t *font = display->font;
   const font_desc_t *info = display_get_scale(display) > 1 ? display->info_font : font;

   if (!font)
      return;
   if (!display->message.surface.video)
      video_surface_init(&display->message.surface, &display->video,
            font->maxwidth * MESSAGE_WIDTH + (int)(font->maxwidth * 1.25 / 2.0) * 2,
            (int)(font->height * 1.5), VIDEO_NEAREST);
   display->message.is_shown = false;

   if (!display->stats.video)
   {
      display->stats_width  = info->maxwidth * 40 + 3;
      display->stats_height = (info->height + 2) * 3;
      video_surface_init(&display->stats, &display->video, display->stats_width,
            display->stats_height, VIDEO_NEAREST);
      display->stats.is_blended = true;
      display->stats.alpha      = 92;
   }
}

enum display_status display_open(display_t *display, const char *title, enum display_type type,
      int width, int height, bool is_scaled)
{
   bool ok;
   char old_text[500], text[500];
   const display_monitor_t *monitor;

   video_set_title(&display->video, title);
   /* Perhaps it is still the same window. */
   save_position(display);
   display->type = type;

   monitor = &display->monitors[display_get_monitor(display, DISPLAY_NONE)];
   if (is_scaled)
   {
      width  *= display_get_scale(display);
      height *= display_get_scale(display);
   }
#ifndef WINDOWED_SUPPORT
   /* A window can be larger than the desktop, but this one can't. */
   if (width > monitor->width / monitor->scale || height > monitor->height / monitor->scale)
      return DISPLAY_TOO_LARGE;
#else
   (void)monitor;
#endif

   if (type == DISPLAY_EMULATOR)
   {
      /* How far the picture can be zoomed depends on the bezel. */
      bezel_load(display);
      settings_set_double(display->settings, "tia.zoom", limit_zoom(display, get_zoom(display)));
   }
   open_messages(display);
   display->image_width  = width;
   display->image_height = height;

   video_describe(&display->video, old_text, sizeof(old_text));
   ok = apply_mode(display);
   if (has_picture(display) && get_console(display))
      console_set_phosphor(get_console(display));
   if (!ok)
      return DISPLAY_NOT_SUPPORTED;

   video_describe(&display->video, text, sizeof(text));
   if (!display->has_logged || strcmp(text, old_text))
      logger_info(text);
   display->has_logged = true;
   return DISPLAY_OK;
}

/* ---------------------------------------------------------------------- */
/* Messages                                                               */
/* ---------------------------------------------------------------------- */

#define get_border_x(font) ((int)((font)->maxwidth * 1.25 / 2.0))
#define get_border_y(font) ((font)->height / 4)
#define get_text_width(font, text) font_text_width(font, text, strlen(text))

static void show_message(display_t *display, const char *text, enum message_position position,
      int width, bool is_forced)
{
   const font_desc_t *font    = display->font;
   display_message_t *message = &display->message;
   const int time             = (int)get_frame_rate(display) * 2;
   const int scale            = display_get_scale(display);

   if (!message->surface.video ||
         !(is_forced || settings_get_bool(display->settings, "uimessages")))
      return;

   strlcpy(message->text, text, sizeof(message->text));
   message->counter    = time ? MIN(time, MESSAGE_TIME) : MESSAGE_TIME;
   message->position   = position;
   message->width      = MIN(width, message->surface.image.width);
   message->height     = font->height + get_border_y(font) * 2;
   message->is_shown   = true;
   message->is_changed = true;

   message->surface.src.w = message->width;
   message->surface.src.h = message->height;
   message->surface.dst.w = message->width * scale;
   message->surface.dst.h = message->height * scale;
}

void display_say_at(display_t *display, const char *text, enum message_position position,
      bool is_forced)
{
   const font_desc_t *font = display->font;
   int border, width;

   if (!font)
      return;
   border = get_border_x(font);
   width  = get_text_width(font, text) + border * 2;
   display->message.has_gauge = false;
   show_message(display, text, position, MIN(width, font->maxwidth * MESSAGE_WIDTH - border * 2),
         is_forced);
}

void display_say(display_t *display, const char *text)
{
   display_say_at(display, text, MESSAGE_BOTTOM_CENTER, false);
}

void display_gauge(display_t *display, const char *what, const char *text, float value, float min,
      float max)
{
   int width;
   const font_desc_t *font    = display->font;
   display_message_t *message = &display->message;

   if (!font)
      return;
   message->has_gauge = true;
   message->value     = max != min ? (value - min) / (max - min) * 100.0f : 100.0f;
   strlcpy(message->value_text, text, sizeof(message->value_text));
   width = get_text_width(font, what) + font->maxwidth * (GAUGE_WIDTH + 2) +
      get_text_width(font, message->value_text);
   show_message(display, what, MESSAGE_BOTTOM_CENTER,
         MIN(width, font->maxwidth * MESSAGE_WIDTH) + get_border_x(font) * 2, false);
}

static void hide_message(display_t *display)
{
   display->is_pending       = display->message.is_shown;
   display->message.is_shown = false;
}

static void draw_gauge(display_t *display, int text_width)
{
   int i;
   const font_desc_t *font    = display->font;
   display_message_t *message = &display->message;
   surface_t *surface         = &message->surface.image;
   const int space            = font->maxwidth * (MESSAGE_WIDTH - 2) - text_width -
      get_text_width(font, message->value_text);
   const int width            = MIN(font->maxwidth * GAUGE_WIDTH, space);
   const int height           = font->height / 2;
   const int filled           = (int)(width * message->value / 100.0f);
   const int x                = get_border_x(font) + text_width + font->maxwidth;
   const int y                = get_border_y(font) + font->ascent - height;
   text_style_t style;

   surface_fill(surface, x - 1, y, width + 2, height, UI_SLIDER_BGCOLOR);
   surface_fill(surface, x, y + 1, filled, height - 2, UI_SLIDER_COLOR);
   for (i = 1; i < 4; i++)
   {
      const int mark = width * i / 4;

      surface_draw_vline(surface, x + mark, y + height / 2, y + height - 1,
            filled < mark ? UI_CHECK_COLOR : UI_SLIDER_BGCOLOR);
   }

   memset(&style, 0, sizeof(style));
   style.color        = UI_BTN_TEXT_COLOR;
   style.has_ellipsis = true;
   style.link_start   = TEXT_NO_LINK;
   surface_draw_text(surface, font, message->value_text, strlen(message->value_text),
         x + width + font->maxwidth, get_border_y(font), message->width, &style);
}

static void draw_message(display_t *display)
{
   text_style_t style;
   const font_desc_t *font    = display->font;
   display_message_t *message = &display->message;
   surface_t *surface         = &message->surface.image;
   const video_rect_t *image  = &display->mode.image;
   video_rect_t *dst          = &message->surface.dst;

   switch (message->position % 3)
   {
      case 0:
         dst->x = 5;
         break;
      case 1:
         dst->x = (image->w - dst->w) / 2;
         break;
      case 2:
         dst->x = image->w - dst->w - 5;
         break;
   }
   switch (message->position / 3)
   {
      case 0:
         dst->y = 5;
         break;
      case 1:
         dst->y = (image->h - dst->h) / 2;
         break;
      case 2:
         dst->y = image->h - dst->h - 5;
         break;
   }
   dst->x += image->x;
   dst->y += image->y;

   memset(&style, 0, sizeof(style));
   style.color        = UI_BTN_TEXT_COLOR;
   style.has_ellipsis = true;
   style.link_start   = TEXT_NO_LINK;
   surface_fill(surface, 0, 0, message->width, message->height, UI_COLOR);
   surface_fill(surface, 1, 1, message->width - 2, message->height - 2, UI_BTN_COLOR);
   surface_draw_text(surface, font, message->text, strlen(message->text), get_border_x(font),
         get_border_y(font), message->width, &style);
   if (message->has_gauge)
      draw_gauge(display, get_text_width(font, message->text));
}

/* Returns whether there is something new. */
static bool render_message(display_t *display)
{
   display_message_t *message = &display->message;
   const bool is_changed      = message->is_changed;

   if (!message->counter)
   {
      hide_message(display);
      return false;
   }
   if (is_changed)
      draw_message(display);
   else
      message->counter--;
   message->is_changed = false;
   video_surface_render(&message->surface);
   return is_changed;
}

/* ---------------------------------------------------------------------- */
/* Statistics                                                             */
/* ---------------------------------------------------------------------- */

static void draw_stats(display_t *display, float frames_per_second)
{
   int x;
   char text[200];
   text_style_t style;
   console_t *console         = get_console(display);
   const tia_t *tia           = &console->machine->tia;
   const uint32_t lines       = tia_frame_buffer_scanlines_last_frame(tia);
   const settings_t *settings = display->settings;
   const int scale            = display_get_scale(display);
   const font_desc_t *font    = scale > 1 ? display->info_font : display->font;
   const int line_height      = font->height + 2;
   surface_t *surface         = &display->stats.image;
   video_rect_t *dst          = &display->stats.dst;
   const video_rect_t *image  = &display->mode.image;

   memset(&style, 0, sizeof(style));
   style.shadow       = UI_BGCOLOR;
   style.has_ellipsis = true;
   style.link_start   = TEXT_NO_LINK;
   surface_clear(surface, 0, 0, surface->width, surface->height);

   style.color = lines != display->last_scanlines ? UI_DBG_COLOR_RED : UI_COLOR_INFO;
   sprintf(text, "%u / %.1fHz => %.100s", (unsigned)lines, console_frame_rate(console),
         console_format_text(console));
   surface_draw_text(surface, font, text, strlen(text), 2, 0, display->stats_width, &style);

   style.color = UI_COLOR_INFO;
   sprintf(text, "%.1ffps @ %.0f%% speed", frames_per_second, 100 *
         (settings_get_bool(settings, "turbo") ? 50.0 : settings_get_double(settings, "speed")));
   surface_draw_text(surface, font, text, strlen(text), 2, line_height, display->stats_width,
         &style);

   strlcpy(text, console->config.cart->about, sizeof(text));
   x = surface_draw_text(surface, font, text, strlen(text), 2, line_height * 2,
         display->stats_width, &style);
   if (settings_get_bool(settings, "dev.settings"))
   {
      const bool ok = frame_manager_vsync_correct(&console->machine->frame_manager);

      x = surface_draw_text(surface, font, "| ", 2, x, line_height * 2, display->stats_width,
            &style);
      strcpy(text, ok ? "Developer" : "VSYNC!");
      if (!ok)
         style.color = UI_DBG_COLOR_RED;
      surface_draw_text(surface, font, text, strlen(text), x, line_height * 2,
            display->stats_width, &style);
   }

   dst->x = image->x + image->w / 64;
   dst->y = image->y + image->h / 64;
   dst->w = display->stats_width * scale;
   dst->h = display->stats_height * scale;
   video_surface_render(&display->stats);
}

void display_show_stats(display_t *display, bool show)
{
   display->has_stats   = show;
   display->shows_stats = show;
}

void display_enable_messages(display_t *display, bool enable)
{
   display->shows_stats = enable && display->has_stats;
   if (!enable)
   {
      hide_message(display);
      display_update(display, 0);
   }
}

/* ---------------------------------------------------------------------- */
/* Showing it                                                             */
/* ---------------------------------------------------------------------- */

static void render_tia(display_t *display, bool clear, bool is_shaded)
{
   if (clear)
      video_clear(&display->video);
   tia_view_render(display, is_shaded);
   if (display->bezel.has_surface)
      video_surface_render(&display->bezel.surface);
}

void display_show_frame(display_t *display, float frames_per_second)
{
   const console_t *console = get_console(display);

   render_tia(display, true, false);
   if (display->shows_stats && display->stats.video)
      draw_stats(display, frames_per_second);
   display->last_scanlines = tia_frame_buffer_scanlines_last_frame(&console->machine->tia);
   display->pause_counter  = 0;
   if (display->message.is_shown)
      render_message(display);
   video_present(&display->video);
}

/* The states that are kept, one after another. Returns whether to draw. */
static bool play_back(display_t *display, bool redraw)
{
   int64_t frame_cycles, interval, distance;
   uint64_t cycles;
   bool ok;
   console_t *console         = get_console(display);
   const display_host_t *host = &display->host;
   const rewind_buffer_t *r   = &host->states->rewind;

   if (--display->playback_counter > 0)
      return true;

   cycles       = rewind_current_cycles(r);
   ok           = state_manager_forward(host->states, console, 1);
   frame_cycles = 76 * (int64_t)MAX(tia_scanlines_last_frame(&console->machine->tia), 240);
   interval     = r->interval / frame_cycles;
   distance     = (int64_t)(rewind_current_cycles(r) - cycles) / frame_cycles;

   /* The farther they are apart, the faster; then there is nothing to hear. */
   display->playback_counter = round_up(sqrt((double)MAX(distance, 0)));
   host->pause_sound(host->data, distance > interval || display->playback_counter >
         (int)(audio_settings_buffer_size((audio_settings_t*)host->audio_settings) / 2 + 1));

   if (ok)
      return true;
   if (redraw)
      render_tia(display, false, false);
   display->playback_counter = 0;
   host->pause_sound(host->data, true);
   host->end_playback(host->data);
   return false;
}

void display_update(display_t *display, int flags)
{
   const display_host_t *host   = &display->host;
   const enum event_state state = get_state(display);
   const bool all               = (flags & DISPLAY_REDRAW) != 0;
   bool redraw                  = all;
   /* Something above was closed */
   const bool rerender          = flags || display->is_pending;

   /* The emulation shows its frames itself. */
   if (state == EVENT_STATE_NONE || state == EVENT_STATE_EMULATION)
   {
      display->is_pending = false;
      return;
   }
   display->is_pending = false;

   switch (state)
   {
      case EVENT_STATE_PAUSE:
      {
         const bool is_shaded = settings_get_bool(display->settings, "pausedim");

         /* At once, and then every seven seconds */
         if (display->message.counter < MESSAGE_TIME && display->pause_counter-- <= 0)
         {
            display->pause_counter = (int)(7 * get_frame_rate(display));
            display_say_at(display, "Paused", MESSAGE_MIDDLE_CENTER, false);
            render_tia(display, false, is_shaded);
         }
         if (rerender)
            render_tia(display, false, is_shaded);
         break;
      }

      case EVENT_STATE_PLAYBACK:
         redraw = play_back(display, redraw);
         if (redraw)
            render_tia(display, false, false);
         break;

      default:
         redraw |= host->update_dialogs(host->data);
         if (!redraw && !rerender)
            break;
         if (state != EVENT_STATE_LAUNCHER && state != EVENT_STATE_DEBUGGER)
            render_tia(display, true, state != EVENT_STATE_TIME_MACHINE);
         if (redraw)
            host->draw_dialogs(host->data, all);
         else
            host->render_dialogs(host->data);
         break;
   }

   if (display->message.is_shown)
      redraw |= render_message(display);
   if (redraw || rerender)
      video_present(&display->video);
}

void display_state_changed(display_t *display)
{
   /* The message of the change itself stays. */
   if (display->message.counter < MESSAGE_TIME - 1)
      hide_message(display);
   display_update(display, 0);
}

/* ---------------------------------------------------------------------- */
/* Colors                                                                 */
/* ---------------------------------------------------------------------- */

void display_set_palette(display_t *display, const uint32_t colors[256])
{
   int i;

   for (i = 0; i < 256; i++)
      display->palette[i] = colors[i] | 0xff000000;
   picture_set_palette(&display->view.picture, colors, display->palette);
}

void display_set_ui_palette(display_t *display)
{
   int i;
   const settings_t *settings = display->settings;
   const uint32_t *colors     = ui_palette_get(settings_get(settings,
            settings_get_bool(settings, "altuipalette") ? "uipalette2" : "uipalette"));

   for (i = 0; i < UI_NUM_OWN_COLORS; i++)
      display->palette[UI_COLOR + i] = colors[i] | 0xff000000;
}

/* ---------------------------------------------------------------------- */
/* The mouse                                                              */
/* ---------------------------------------------------------------------- */

static bool has_lightgun(const console_t *console)
{
   return console->controllers[0]->type == CONTROLLER_LIGHTGUN ||
      console->controllers[1]->type == CONTROLLER_LIGHTGUN;
}

static bool is_analog(controller_t *controller)
{
   if (controller->type == CONTROLLER_QUAD_TARI)
      controller = controller_attached(controller, 0);
   return controller->ops->is_analog;
}

/* Only if it is used for the emulation, and isn't seen then */
bool display_can_grab_mouse(const display_t *display)
{
   const console_t *console = get_console(display);

   if (get_state(display) != EVENT_STATE_EMULATION ||
         (settings_get_int(display->settings, "cursor") & 1))
      return false;
   return string_is_equal_noncase(settings_get(display->settings, "usemouse"), "always") ||
      (console && (has_lightgun(console) || is_analog(console->controllers[0]) ||
                   is_analog(console->controllers[1])));
}

void display_update_cursor(display_t *display)
{
   const bool is_emulation  = get_state(display) == EVENT_STATE_EMULATION;
   const console_t *console = get_console(display);
   /* 1 for the emulation, 2 for everything else */
   int cursor               = settings_get_int(display->settings, "cursor");

   display->is_grabbed = settings_get_bool(display->settings, "grabmouse");
   /* One has to see where to aim. */
   if (is_emulation && console && has_lightgun(console) && !display->is_grabbed)
      cursor |= 1;
   video_show_cursor((cursor & (is_emulation ? 1 : 2)) != 0);

   display->is_grabbed = display->is_grabbed && display_can_grab_mouse(display);
   video_grab_mouse(display->is_grabbed);
}

/* ---------------------------------------------------------------------- */
/* Hotkeys                                                                */
/* ---------------------------------------------------------------------- */

static void change_fullscreen(display_t *display, int direction)
{
   char text[80];
   bool is_fullscreen           = video_is_fullscreen(&display->video);
   const enum event_state state = get_state(display);

   if (state != EVENT_STATE_LAUNCHER && state != EVENT_STATE_EMULATION &&
         state != EVENT_STATE_PAUSE && state != EVENT_STATE_DEBUGGER)
      return;

   if (direction)
   {
      is_fullscreen = !is_fullscreen;
#ifdef WINDOWED_SUPPORT
      /* Dialogs can't change their size while they are open. */
      if (state == EVENT_STATE_EMULATION || state == EVENT_STATE_PAUSE ||
            display->host.can_resize_dialogs(display->host.data))
      {
         settings_set(display->settings, "fullscreen", is_fullscreen ? "1" : "0");
         save_position(display);
         apply_mode(display);
      }
#endif
   }

   if (state == EVENT_STATE_LAUNCHER)
      return;
   if (state == EVENT_STATE_DEBUGGER)
      strcpy(text, is_fullscreen ? "Fullscreen enabled" : "Fullscreen disabled");
   else if (is_fullscreen)
      sprintf(text, "Fullscreen enabled (%d Hz, Zoom %d%%)", video_refresh_rate(&display->video),
            round_up(display->mode.zoom * 100));
   else
      sprintf(text, "Fullscreen disabled (Zoom %d%%)", round_up(display->mode.zoom * 100));
   display_say(display, text);
}

static void change_adapt_refresh(display_t *display, int direction)
{
   char text[80];
   bool is_adapted = settings_get_bool(display->settings, "tia.fs_refresh");

   if (display->type != DISPLAY_EMULATOR)
      return;
   if (direction)
   {
      is_adapted = !is_adapted;
      settings_set(display->settings, "tia.fs_refresh", is_adapted ? "1" : "0");
      display->host.reopen(display->host.data);
   }
   sprintf(text, "Adapt refresh rate %s (%d Hz)", is_adapted ? "enabled" : "disabled",
         video_refresh_rate(&display->video));
   display_say(display, text);
}

static void change_overscan(display_t *display, int direction)
{
   char text[20];
   const int old = settings_get_int(display->settings, "tia.fs_overscan");
   const int now = CLAMP(old + direction, 0, 10);

   if (!video_is_fullscreen(&display->video))
      return;
   if (now != old)
   {
      settings_set_int(display->settings, "tia.fs_overscan", now);
      display->host.reopen(display->host.data);
   }
   if (now)
      sprintf(text, "+%d%%", now);
   else
      strcpy(text, "Off");
   display_gauge(display, "Overscan", text, (float)now, 0.0f, 10.0f);
}

/* The size of the window; with a full screen, whether the picture is stretched */
static void change_zoom(display_t *display, int direction)
{
   settings_t *settings = display->settings;
   const double min     = display_min_zoom(display);
   const double max     = display_max_zoom(display);

   if (!has_picture(display))
      return;
   if (video_is_fullscreen(&display->video))
   {
      if (direction)
         settings_set(settings, "tia.fs_stretch",
               settings_get_bool(settings, "tia.fs_stretch") ? "0" : "1");
   }
   else
   {
      const double zoom = get_zoom(display) + direction * DISPLAY_ZOOM_STEP;

      settings_set_double(settings, "tia.zoom", zoom < min ? max : zoom > max ? min : zoom);
   }

   save_position(display);
   if (direction && !apply_mode(display))
      return;
   if (video_is_fullscreen(&display->video))
      display_say(display, display->mode.description);
   else
      display_gauge(display, "Zoom", display->mode.description, (float)display->mode.zoom,
            (float)min, (float)max);
}

static void change_bezel(display_t *display, int direction)
{
   settings_t *settings = display->settings;
   bool is_shown        = settings_get_bool(settings, "bezel.show");

   if (direction && display->type == DISPLAY_EMULATOR)
   {
      if (!video_is_fullscreen(&display->video) && !settings_get_bool(settings, "bezel.windowed"))
      {
         display_say(display, "Bezels in windowed mode are not enabled");
         return;
      }
      is_shown = !is_shown;
      settings_set(settings, "bezel.show", is_shown ? "1" : "0");
      if (!bezel_load(display) && is_shown)
      {
         settings_set(settings, "bezel.show", "0");
         return;
      }
      settings_set_double(settings, "tia.zoom", limit_zoom(display, get_zoom(display)));
      save_position(display);
      apply_mode(display);
   }
   display_say(display, is_shown ? "Bezel enabled" : "Bezel disabled");
}

static void change_grab_mouse(display_t *display, int direction)
{
   bool is_wanted = settings_get_bool(display->settings, "grabmouse");

   if (direction)
   {
      if (!display_can_grab_mouse(display))
      {
         display_say(display, "Grab mouse not allowed");
         return;
      }
      is_wanted = !is_wanted;
      settings_set(display->settings, "grabmouse", is_wanted ? "1" : "0");
      display_update_cursor(display);
   }
   display_say(display, is_wanted ? "Grab mouse enabled" : "Grab mouse disabled");
}

static void change_stats(display_t *display, int direction)
{
   if (direction)
   {
      display_show_stats(display, !display->has_stats);
      settings_mode_set(display->settings, "stats", display->has_stats ? "1" : "0");
   }
   display_say(display, display->has_stats ? "Console info enabled" : "Console info disabled");
}

bool display_adjust(display_t *display, enum adjustment what, int direction)
{
   static const uint8_t palette[] = {
      PALETTE_PHASE_SHIFT, PALETTE_RED_SCALE, PALETTE_RED_SHIFT, PALETTE_GREEN_SCALE,
      PALETTE_GREEN_SHIFT, PALETTE_BLUE_SCALE, PALETTE_BLUE_SHIFT, PALETTE_HUE,
      PALETTE_SATURATION, PALETTE_CONTRAST, PALETTE_BRIGHTNESS, PALETTE_GAMMA
   };

   if (what >= ADJUST_PALETTE_PHASE && what <= ADJUST_PALETTE_GAMMA)
   {
      tia_view_change_palette_adjustable(display, palette[what - ADJUST_PALETTE_PHASE], direction);
      return true;
   }
   if (what >= ADJUST_NTSC_SHARPNESS && what <= ADJUST_NTSC_BLEEDING)
   {
      tia_view_change_filter_adjustable(display, what - ADJUST_NTSC_SHARPNESS, direction);
      return true;
   }

   switch (what)
   {
      case ADJUST_ZOOM:
      case ADJUST_FS_ASPECT:
         change_zoom(display, direction);
         break;
      case ADJUST_FULLSCREEN:
         change_fullscreen(display, direction);
         break;
      case ADJUST_ADAPT_REFRESH:
         change_adapt_refresh(display, direction);
         break;
      case ADJUST_OVERSCAN:
         change_overscan(display, direction);
         break;
      case ADJUST_BEZEL:
         change_bezel(display, direction);
         break;
      case ADJUST_GRAB_MOUSE:
         change_grab_mouse(display, direction);
         break;
      case ADJUST_STATS:
         change_stats(display, direction);
         break;

      case ADJUST_PALETTE:
         tia_view_change_palette(display, direction);
         break;
      case ADJUST_PALETTE_ATTRIBUTE:
         tia_view_change_palette_adjustable(display, -1, direction);
         break;
      case ADJUST_PALETTE_ATTRIBUTE_SELECT:
         tia_view_select_palette_adjustable(display, direction);
         break;

      case ADJUST_NTSC_PRESET:
         tia_view_change_filter(display, direction);
         break;
      case ADJUST_NTSC_SELECT:
         tia_view_set_filter(display, (enum ntsc_preset)direction, true);
         break;
      case ADJUST_NTSC_ATTRIBUTE:
         tia_view_change_filter_adjustable(display, -1, direction);
         break;
      case ADJUST_NTSC_ATTRIBUTE_SELECT:
         tia_view_select_filter_adjustable(display, direction);
         break;

      case ADJUST_SCANLINES:
         tia_view_change_scanlines(display, direction);
         break;
      case ADJUST_SCANLINE_MASK:
         tia_view_change_mask(display, direction);
         break;

      default:
         return false;
   }
   return true;
}

/* ---------------------------------------------------------------------- */

bool display_init(display_t *display, settings_t *settings, const display_host_t *host)
{
   memset(display, 0, sizeof(*display));
   display->settings        = settings;
   display->host            = *host;
   display->min_zoom        = 2.0;
   display->message.counter = -1;
   bezel_init(&display->bezel);
   if (!video_init(&display->video, settings))
      return false;

   find_monitors(display);
   display_set_ui_palette(display);
   surface_set_palette(display->palette);
   return tia_view_init(display);
}

void display_free(display_t *display)
{
   tia_view_free(display);
   bezel_free(&display->bezel);
   video_surface_free(&display->message.surface);
   video_surface_free(&display->stats);
   video_free(&display->video);
}

void display_set_fonts(display_t *display, const font_desc_t *font, const font_desc_t *info_font,
      double min_zoom)
{
   display->font      = font;
   display->info_font = info_font;
   display->min_zoom  = min_zoom;
}
