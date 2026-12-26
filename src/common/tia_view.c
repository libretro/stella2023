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

#include <compat/strl.h>

#include "display.h"

#define ARRAY_LENGTH(a)   ((int)(sizeof(a) / sizeof((a)[0])))
#define CLAMP(a, min, max) ((a) < (min) ? (min) : (a) > (max) ? (max) : (a))

/* A character of all fonts */
#define DEGREE '\x1c'

/* An adjustable from -1 to 1, or one from 0 to 2, and its percentage; not quite
   50, so that a number comes back as the same one */
#define to_percent(x)         ((int)(50.0001f * ((x) + 1.0f)))
#define from_percent(x)       ((float)(x) / 50.0f - 1.0f)
#define scale_to_percent(x)   ((int)(50.0001f * (x)))
#define scale_from_percent(x) ((float)(x) / 50.0f)

static tia_t *get_tia(const display_t *display)
{
   console_t *console = display->host.console(display->host.data);

   return console ? &console->machine->tia : NULL;
}

static int wrap(int value, int count)
{
   return value < 0 ? count - 1 : value >= count ? 0 : value;
}

/* ---------------------------------------------------------------------- */
/* What is above the picture                                              */
/* ---------------------------------------------------------------------- */

/* All of these only have an alpha and hardly any color, but for the aperture
   grille. The one of MAME is from
   https://wiki.arcadeotaku.com/w/MAME_CRT_Simulation, with the brightness as
   the alpha. */
static const uint32_t standard_mask[] = {
   0x00000000,
   0xaa000000, 0xff, 0xaa
};

static const uint32_t thin_mask[] = {
   0x00000000,
   0x00000000,
   0xff000000
};

static const uint32_t pixels_mask[] = {
   0x06000000, 0x01000000, 0x5a000000,
   0x06000000, 0x5a000000, 0x3d000000,
   0xb4000000, 0xb4000000, 0xb4000000,
   0x5a000000, 0x03000000, 0x03000000,
   0x03000000, 0x5a000000, 0x17000000,
   0xb4000000, 0xb4000000, 0xb4000000
};

static const uint32_t aperture_mask[] = {
   0x19f31d00, 0x0c00ffce, 0x101200a4, 0x19f31d00, 0x0c00ffce, 0x101200a4,
   0x317e0f00, 0x25005044, 0x37070067, 0x317e0f00, 0x25005044, 0x37070067,
   0xe00c0200, 0xf0000606, 0xf702000d, 0xe00c0200, 0xf0000606, 0xf702000d
};

static const uint32_t mame_mask[] = {
   0x4b000000, 0x5a000000, 0x3c000000,
   0x00000000, 0x0f000000, 0x0f000000,
   0x0f000000, 0x00000000, 0x1e000000,
   0xff000000, 0xff000000, 0xff000000,
   0x5a000000, 0x3c000000, 0x4b000000,
   0x0f000000, 0x0f000000, 0x00000000,
   0x00000000, 0x1e000000, 0x0f000000,
   0xff000000, 0xff000000, 0xff000000,
   0x3c000000, 0x4b000000, 0x5a000000,
   0x0f000000, 0x00000000, 0x0f000000,
   0x1e000000, 0x0f000000, 0x00000000,
   0xff000000, 0xff000000, 0xff000000
};

static const struct
{
   const char *name;
   const char *label;
   const uint32_t *pixels;
   int width;
   int height;
   int repeats;               /* times that a line of the TIA is within these */
} masks[] = {
   { "standard",  "Standard",          standard_mask,  1,  2, 1 },
   { "thin",      "Thin lines",        thin_mask,      1,  3, 1 },
   { "pixels",    "Pixelated",         pixels_mask,    3,  6, 2 },
   { "aperture",  "Aperture Grille",   aperture_mask,  6,  3, 1 },
   { "mame",      "MAME",              mame_mask,      3, 12, 3 }
};

static int get_mask(const display_t *display)
{
   int i;
   const char *name = settings_get(display->settings, "tv.scanmask");

   for (i = ARRAY_LENGTH(masks) - 1; i > 0; i--)
      if (!strcmp(name, masks[i].name))
         break;
   return i;
}

static enum video_scaling get_scaling(const display_t *display)
{
#ifdef RETRON77
   /* It has 720 lines, and the picture about 480 with interpolation: sharp
      scaling would make no difference there, but take too long. */
   if (settings_get_int(display->settings, "tv.filter"))
      return VIDEO_SMOOTH;
#endif
   return settings_get_bool(display->settings, "tia.inter") ? VIDEO_SMOOTH : VIDEO_SHARP;
}

static void update_scanlines(display_t *display)
{
   video_surface_t *lines = &display->view.lines;

   lines->alpha      = (unsigned)settings_get_int(display->settings, "tv.scanlines");
   lines->is_blended = true;
   lines->is_hidden  = !lines->alpha;
}

static void make_scanlines(display_t *display)
{
   int x, y;
   video_surface_t *lines = &display->view.lines;
   const int mask         = get_mask(display);
   const int mask_width   = masks[mask].width;
   const tia_t *tia       = get_tia(display);
   /* One that has the same color in each column doesn't have to be repeated. */
   const int width        = mask_width > 1 ? (int)TIA_FRAME_BUFFER_WIDTH * mask_width : 1;
   uint32_t *out;

   if (!tia || !video_surface_resize(lines, width,
            (int)tia_height(tia) * masks[mask].height / masks[mask].repeats))
      return;

   out = lines->image.pixels;
   for (y = 0; y < lines->image.height; y++)
   {
      const uint32_t *in = masks[mask].pixels + y % masks[mask].height * mask_width;

      for (x = 0; x < width; x++)
         *out++ = in[x % mask_width];
   }
   lines->dst = display->view.image.dst;
   update_scanlines(display);
}

void tia_view_change_scanlines(display_t *display, int direction)
{
   char text[20];
   const int alpha = CLAMP(settings_get_int(display->settings, "tv.scanlines") + direction * 2,
         0, 100);

   settings_set_int(display->settings, "tv.scanlines", alpha);
   update_scanlines(display);

   if (alpha)
      sprintf(text, "%d%%", alpha);
   else
      strcpy(text, "Off");
   display_gauge(display, "Scanline intensity", text, (float)alpha, 0.0f, 100.0f);
}

void tia_view_change_mask(display_t *display, int direction)
{
   char text[60];

   if (direction)
   {
      settings_set(display->settings, "tv.scanmask",
            masks[wrap(get_mask(display) + direction, ARRAY_LENGTH(masks))].name);
      make_scanlines(display);
   }
   sprintf(text, "Scanline data '%s'", masks[get_mask(display)].label);
   display_say(display, text);
}

/* ---------------------------------------------------------------------- */
/* The picture                                                            */
/* ---------------------------------------------------------------------- */

bool tia_view_init(display_t *display)
{
   tia_view_t *view = &display->view;

   picture_init(&view->picture);
   palette_init(&view->palette, display->settings);
   ntsc_filter_load_custom(&view->picture.ntsc, display->settings);
   ntsc_filter_enable_threads(&view->picture.ntsc, settings_get_bool(display->settings, "threads"));

   video_surface_init_stream(&view->image, &display->video, PICTURE_MAX_WIDTH, PICTURE_MAX_HEIGHT,
         get_scaling(display));
   if (!video_surface_init(&view->lines, &display->video, 1, 1, get_scaling(display)) ||
         !video_surface_init(&view->shade, &display->video, 1, 1, VIDEO_NEAREST))
      return false;
   *view->shade.image.pixels = 0xff000000;
   view->shade.is_blended    = true;
   view->shade.alpha         = 35;
   return true;
}

void tia_view_free(display_t *display)
{
   tia_view_t *view = &display->view;

   video_surface_free(&view->shade);
   video_surface_free(&view->lines);
   video_surface_free(&view->image);
   picture_free(&view->picture);
   free(view->before);
   view->before = NULL;
}

void tia_view_update_scaling(display_t *display)
{
   display->view.image.scaling = get_scaling(display);
   display->view.lines.scaling = get_scaling(display);
}

void tia_view_open(display_t *display)
{
   display->view.image.dst = display->mode.image;
   tia_view_update_palette(display);
   make_scanlines(display);
   tia_view_update_scaling(display);
   tia_view_set_filter(display,
         (enum ntsc_preset)settings_get_int(display->settings, "tv.filter"), false);
}

/* The size of the pictures that are shown from now on */
static uint32_t *lock_image(tia_view_t *view, const tia_t *tia, int *pitch)
{
   view->image.src.w = (int)picture_width(&view->picture, tia_width(tia));
   view->image.src.h = (int)tia_height(tia);
   return video_surface_lock(&view->image, pitch);
}

void tia_view_render(display_t *display, bool is_shaded)
{
   int pitch;
   uint32_t *pixels;
   tia_view_t *view   = &display->view;
   picture_t *picture = &view->picture;
   const tia_t *tia   = get_tia(display);

   if (!tia)
      return;

   if (view->has_snapshot && picture->previous)
   {
      const size_t size = (size_t)picture_width(picture, tia_width(tia)) * tia_height(tia) *
         sizeof(uint32_t);

      free(view->before);
      if ((view->before = (uint32_t*)malloc(size)))
         memcpy(view->before, picture->previous, size);
   }

   if ((pixels = lock_image(view, tia, &pitch)))
   {
      picture_render(picture, tia_frame_buffer(tia), tia_width(tia), tia_height(tia), pixels,
            (uint32_t)pitch);
      video_surface_unlock(&view->image);
   }
   video_surface_render(&view->image);
   video_surface_render(&view->lines);
   if (is_shaded)
   {
      view->shade.dst = view->image.dst;
      video_surface_render(&view->shade);
   }

   if (view->has_snapshot)
   {
      view->has_snapshot = false;
      display->host.take_snapshot(display->host.data);
      free(view->before);
      view->before = NULL;
   }
}

void tia_view_render_snapshot(display_t *display)
{
   int pitch;
   uint32_t x, y, *pixels;
   tia_view_t *view       = &display->view;
   const picture_t *picture = &view->picture;
   const uint32_t *before = view->before;
   const uint32_t *now    = picture->previous;
   const tia_t *tia       = get_tia(display);

   view->has_snapshot = false;
   if (!tia || !picture->phosphor || !now || !before)
   {
      tia_view_render(display, false);
      return;
   }

   if ((pixels = lock_image(view, tia, &pitch)))
   {
      for (y = tia_height(tia); y; y--, pixels += pitch)
         for (x = 0; x < (uint32_t)view->image.src.w; x++, now++, before++)
            /* The average of both */
            pixels[x] = (*now & *before) + (((*now ^ *before) & 0xfefefe) >> 1);
      video_surface_unlock(&view->image);
   }
   video_surface_render(&view->image);
   video_surface_render(&view->lines);
}

bool tia_view_copy(display_t *display, surface_t *surface)
{
   uint32_t x, y;
   const uint8_t *in;
   uint32_t *out;
   const uint32_t *palette = display->view.picture.palette;
   const tia_t *tia        = get_tia(display);

   if (!tia || !surface_init(surface, (int)tia_width(tia) * 2, (int)tia_height(tia)))
      return false;
   in  = tia_frame_buffer(tia);
   out = surface->pixels;
   for (y = tia_height(tia); y; y--)
      for (x = tia_width(tia); x; x--, out += 2)
         out[0] = out[1] = palette[*in++];
   return true;
}

void tia_view_describe(display_t *display, char *text, size_t size)
{
   char part[80];
   const settings_t *settings = display->settings;
   const picture_t *picture   = &display->view.picture;
   const int scanlines        = settings_get_int(settings, "tv.scanlines");

   strlcpy(text, picture->filtered ? ntsc_preset_name(picture->ntsc.preset) : "Disabled", size);
   if (picture->phosphor)
   {
      sprintf(part, ", phosphor=%d", picture->blend);
      strlcat(text, part, size);
   }
   else if (!picture->filtered)
      strlcat(text, ", normal mode", size);
   if (scanlines)
   {
      sprintf(part, ", scanlines=%d/%s", scanlines, masks[get_mask(display)].name);
      strlcat(text, part, size);
   }
   sprintf(part, ", inter=%s, aspect correction=%s",
         settings_get_bool(settings, "tia.inter") ? "enabled" : "disabled",
         settings_get_bool(settings, "tia.correct_aspect") ? "enabled" : "disabled");
   strlcat(text, part, size);
   strlcat(text, ", palette=", size);
   strlcat(text, settings_get(settings, "palette"), size);
}

/* ---------------------------------------------------------------------- */
/* The filter                                                             */
/* ---------------------------------------------------------------------- */

void tia_view_set_filter(display_t *display, enum ntsc_preset preset, bool say)
{
   char text[60];
   picture_t *picture = &display->view.picture;

   picture_enable_filter(picture, preset != NTSC_PRESET_OFF);
   if (preset != NTSC_PRESET_OFF)
      ntsc_filter_set_preset(&picture->ntsc, preset);
   settings_set_int(display->settings, "tv.filter", preset);

   if (!say)
      return;
   if (preset == NTSC_PRESET_OFF)
      strcpy(text, "TV filtering disabled");
   else
      sprintf(text, "TV filtering (%s mode)", ntsc_preset_name(preset));
   display_say(display, text);
}

void tia_view_change_filter(display_t *display, int direction)
{
   tia_view_set_filter(display, (enum ntsc_preset)wrap(
            settings_get_int(display->settings, "tv.filter") + direction, NTSC_NUM_PRESETS), true);
}

static const char *const filter_names[FILTER_NUM_ADJUSTABLES] = {
   "Custom sharpness", "Custom resolution", "Custom artifacts", "Custom fringing",
   "Custom bleeding"
};

static float *get_filter_value(ntsc_setup_t *setup, int which)
{
   switch (which)
   {
      case 0:
         return &setup->sharpness;
      case 1:
         return &setup->resolution;
      case 2:
         return &setup->artifacts;
      case 3:
         return &setup->fringing;
   }
   return &setup->bleed;
}

int filter_get_adjustable(const ntsc_setup_t *setup, int which)
{
   return to_percent(*get_filter_value((ntsc_setup_t*)setup, which));
}

void filter_set_adjustable(ntsc_setup_t *setup, int which, int percent)
{
   *get_filter_value(setup, which) = from_percent(percent);
}

static void show_percent(display_t *display, const char *what, int percent)
{
   char text[20];

   sprintf(text, "%d%%", percent);
   display_gauge(display, what, text, (float)percent, 0.0f, 100.0f);
}

void tia_view_select_filter_adjustable(display_t *display, int direction)
{
   tia_view_t *view = &display->view;
   const int which  = wrap(view->filter_adjustable + direction, FILTER_NUM_ADJUSTABLES);

   view->filter_adjustable = which;
   tia_view_set_filter(display, NTSC_PRESET_CUSTOM, true);
   show_percent(display, filter_names[which],
         filter_get_adjustable(&view->picture.ntsc.custom, which));
}

void tia_view_change_filter_adjustable(display_t *display, int which, int direction)
{
   int percent;
   tia_view_t *view    = &display->view;
   ntsc_setup_t *setup = &view->picture.ntsc.custom;

   if (which < 0)
      which = view->filter_adjustable;
   view->filter_adjustable = which;

   percent = filter_get_adjustable(setup, which) + direction;
   percent = CLAMP(percent, 0, 100);
   filter_set_adjustable(setup, which, percent);
   tia_view_set_filter(display, NTSC_PRESET_CUSTOM, true);
   tia_view_save_filter(display);
   show_percent(display, filter_names[which], percent);
}

void tia_view_save_filter(display_t *display)
{
   settings_t *settings      = display->settings;
   const ntsc_setup_t *setup = &display->view.picture.ntsc.custom;

   settings_set_double(settings, "tv.sharpness",  setup->sharpness);
   settings_set_double(settings, "tv.resolution", setup->resolution);
   settings_set_double(settings, "tv.artifacts",  setup->artifacts);
   settings_set_double(settings, "tv.fringing",   setup->fringing);
   settings_set_double(settings, "tv.bleed",      setup->bleed);
}

/* ---------------------------------------------------------------------- */
/* The palette                                                            */
/* ---------------------------------------------------------------------- */

#define get_timing(console) ((console)->machine->system.timing)

void tia_view_update_palette(display_t *display)
{
   uint32_t colors[256];
   palette_t *palette         = &display->view.palette;
   const char *name           = settings_get(display->settings, "palette");
   const display_host_t *host = &display->host;
   const console_t *console   = host->console(host->data);

   if (!console)
      return;
   /* Every ROM may have its own one. */
   if (!strcmp(name, palette_type_name(PALETTE_USER)))
      host->load_palette(host->data, palette);
   palette_get(palette, palette_type_from_name(palette, name), get_timing(console), colors);
   display_set_palette(display, colors);
}

void tia_view_change_palette(display_t *display, int direction)
{
   static const char *const messages[PALETTE_NUM_TYPES] = {
      "Standard Stella palette", "Z26 palette", "User-defined palette", "Custom palette"
   };
   const palette_t *palette = &display->view.palette;
   int type = palette_type_from_name(palette, settings_get(display->settings, "palette"));

   do
      type = wrap(type + direction, PALETTE_NUM_TYPES);
   while (type == PALETTE_USER && !palette->has_user && direction);

   display_say(display, messages[type]);
   settings_set(display->settings, "palette", palette_type_name((enum palette_type)type));
   tia_view_update_palette(display);
}

static float *get_palette_value(palette_t *palette, enum palette_adjustable which,
      enum console_timing timing)
{
   switch (which)
   {
      case PALETTE_PHASE_SHIFT:
         return timing == CONSOLE_PAL ? &palette->phase_pal : &palette->phase_ntsc;
      case PALETTE_HUE:
         return &palette->hue;
      case PALETTE_SATURATION:
         return &palette->saturation;
      case PALETTE_CONTRAST:
         return &palette->contrast;
      case PALETTE_BRIGHTNESS:
         return &palette->brightness;
      case PALETTE_GAMMA:
         return &palette->gamma;
      default:
         break;
   }
   return which >= PALETTE_RED_SHIFT ? &palette->shift[which - PALETTE_RED_SHIFT] :
      &palette->scale[which - PALETTE_RED_SCALE];
}

#define is_scale(which) ((which) >= PALETTE_RED_SCALE && (which) <= PALETTE_BLUE_SCALE)
#define is_shift(which) ((which) >= PALETTE_RED_SHIFT && (which) <= PALETTE_BLUE_SHIFT)

int palette_get_adjustable(const palette_t *palette, enum palette_adjustable which,
      enum console_timing timing)
{
   const float value = *get_palette_value((palette_t*)palette, which, timing);

   return which == PALETTE_PHASE_SHIFT || is_shift(which) ? (int)(10.0f * value) :
      is_scale(which) ? scale_to_percent(value) : to_percent(value);
}

void palette_set_adjustable(palette_t *palette, enum palette_adjustable which,
      enum console_timing timing, int value)
{
   *get_palette_value(palette, which, timing) =
      which == PALETTE_PHASE_SHIFT || is_shift(which) ? (float)value / 10.0f :
      is_scale(which) ? scale_from_percent(value) : from_percent(value);
}

static void show_palette_adjustable(display_t *display, enum console_timing timing)
{
   static const char *const names[PALETTE_NUM_ADJUSTABLES] = {
      "Palette phase shift", "Palette red scale", "Palette green scale", "Palette blue scale",
      "Palette red shift", "Palette green shift", "Palette blue shift", "Palette hue",
      "Palette saturation", "Palette contrast", "Palette brightness", "Palette gamma"
   };
   char text[40];
   const enum palette_adjustable which = display->view.palette_adjustable;
   const float value                   = *get_palette_value(&display->view.palette, which, timing);

   if (which == PALETTE_PHASE_SHIFT || is_shift(which))
   {
      const float normal = is_shift(which) ? 0.0f :
         timing == CONSOLE_NTSC ? PALETTE_NTSC_SHIFT : PALETTE_PAL_SHIFT;
      const float range  = is_shift(which) ? PALETTE_MAX_RGB_SHIFT : PALETTE_MAX_PHASE_SHIFT;

      sprintf(text, "%.1f%c", value, DEGREE);
      display_gauge(display, names[which], text, value, normal - range, normal + range);
   }
   else
      show_percent(display, names[which],
            palette_get_adjustable(&display->view.palette, which, timing));
}

void tia_view_select_palette_adjustable(display_t *display, int direction)
{
   tia_view_t *view         = &display->view;
   int which                = view->palette_adjustable;
   const console_t *console = display->host.console(display->host.data);
   const bool is_custom     = !strcmp(settings_get(display->settings, "palette"),
         palette_type_name(PALETTE_CUSTOM));

   if (!console)
      return;
   /* The others are for the custom palette only. */
   do
      which = wrap(which + direction, PALETTE_NUM_ADJUSTABLES);
   while (!is_custom && which < PALETTE_HUE && direction);
   if (!is_custom && which < PALETTE_HUE)
      which = PALETTE_HUE;

   view->palette_adjustable = (enum palette_adjustable)which;
   show_palette_adjustable(display, get_timing(console));
}

void tia_view_change_palette_adjustable(display_t *display, int which, int direction)
{
   float *value;
   enum console_timing timing;
   tia_view_t *view         = &display->view;
   const console_t *console = display->host.console(display->host.data);

   if (which >= 0)
      view->palette_adjustable = (enum palette_adjustable)which;
   which = view->palette_adjustable;
   if (!console)
      return;

   timing = get_timing(console);
   value  = get_palette_value(&view->palette, view->palette_adjustable, timing);
   if (which == PALETTE_PHASE_SHIFT)
   {
      const float normal = timing == CONSOLE_NTSC ? PALETTE_NTSC_SHIFT : PALETTE_PAL_SHIFT;

      /* SECAM doesn't have one. */
      if (timing == CONSOLE_SECAM)
         return;
      *value += direction * 0.3f;
      *value  = CLAMP(*value, normal - PALETTE_MAX_PHASE_SHIFT, normal + PALETTE_MAX_PHASE_SHIFT);
      settings_set(display->settings, "palette", palette_type_name(PALETTE_CUSTOM));
   }
   else if (is_shift(which))
   {
      *value += direction * 0.5f;
      *value  = CLAMP(*value, -PALETTE_MAX_RGB_SHIFT, PALETTE_MAX_RGB_SHIFT);
   }
   else
   {
      const int percent = palette_get_adjustable(&view->palette, view->palette_adjustable,
            timing) + direction;

      palette_set_adjustable(&view->palette, view->palette_adjustable, timing,
            CLAMP(percent, 0, 100));
   }

   show_palette_adjustable(display, timing);
   tia_view_update_palette(display);
   tia_view_save_palette(display);
}

void tia_view_save_palette(display_t *display)
{
   settings_t *settings     = display->settings;
   const palette_t *palette = &display->view.palette;

   settings_set_double(settings, "pal.phase_ntsc",  palette->phase_ntsc);
   settings_set_double(settings, "pal.phase_pal",   palette->phase_pal);
   settings_set_double(settings, "pal.red_scale",   palette->scale[0] - 1.0f);
   settings_set_double(settings, "pal.green_scale", palette->scale[1] - 1.0f);
   settings_set_double(settings, "pal.blue_scale",  palette->scale[2] - 1.0f);
   settings_set_double(settings, "pal.red_shift",   palette->shift[0]);
   settings_set_double(settings, "pal.green_shift", palette->shift[1]);
   settings_set_double(settings, "pal.blue_shift",  palette->shift[2]);

   settings_set_double(settings, "pal.hue",         palette->hue);
   settings_set_double(settings, "pal.saturation",  palette->saturation);
   settings_set_double(settings, "pal.contrast",    palette->contrast);
   settings_set_double(settings, "pal.brightness",  palette->brightness);
   settings_set_double(settings, "pal.gamma",       palette->gamma);
}
