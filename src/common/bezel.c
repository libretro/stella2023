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
#include <string.h>

#include <compat/strl.h>

#include "display.h"
#include "file_lend.h"

#define MIN(a, b) ((a) < (b) ? (a) : (b))

static bool has_file(const char *directory, const char *name)
{
   struct file_lend file;
   char path[1024 + BEZEL_NAME_SIZE];

   strlcpy(path, directory, sizeof(path));
   strlcat(path, name, sizeof(path));
   strlcat(path, ".png", sizeof(path));
   if (!file_lend_open(&file, path))
      return false;
   file_lend_close(&file);
   return true;
}

bool bezel_find(const properties_t *properties, const char *directory, bool use_property,
      char name[BEZEL_NAME_SIZE])
{
   /* All combinations that "The Bezel Project" has, by "The Official No-Intro
      Convention"; (Unl) is unlicensed */
   static const char *const suffixes[] = {
      " (USA)", " (USA) (Proto)", " (USA) (Unl)", " (USA) (Hack)",
      " (Europe)", " (Germany)", " (France) (Unl)", " (Australia)"
   };
   size_t i;
   const char *cart   = properties_get(properties, PROP_CART_NAME);
   const size_t title = strcspn(cart, "(");

   if (use_property)
   {
      strlcpy(name, properties_get(properties, PROP_BEZEL_NAME), BEZEL_NAME_SIZE);
      if (name[0] && has_file(directory, name))
         return true;
   }

   /* The name is followed by a space if there is something in brackets. */
   if (title)
      for (i = 0; i < sizeof(suffixes) / sizeof(suffixes[0]); i++)
      {
         strlcpy(name, cart, MIN(cart[title] ? title : title + 1, BEZEL_NAME_SIZE));
         strlcat(name, suffixes[i], BEZEL_NAME_SIZE);
         if (has_file(directory, name))
            return true;
      }

   strcpy(name, "Atari-2600");
   if (has_file(directory, name))
      return true;
   strcpy(name, "default");
   return has_file(directory, name);
}

static void hide(bezel_t *bezel)
{
   memset(&bezel->window, 0, sizeof(bezel->window));
   bezel->window.w = 1;
   bezel->window.h = 1;
   bezel->width    = 1;
   bezel->height   = 1;
   bezel->is_shown = false;
}

void bezel_init(bezel_t *bezel)
{
   memset(bezel, 0, sizeof(*bezel));
   hide(bezel);
}

void bezel_free(bezel_t *bezel)
{
   if (bezel->has_surface)
      video_surface_free(&bezel->surface);
   bezel_init(bezel);
}

#ifdef IMAGE_SUPPORT
/* The pixels of the border from a side of the image on */
static int get_border(const bezel_t *bezel, int x, int y, int size, int step)
{
   int i;
   const surface_t *image = &bezel->surface.image;
   const uint32_t *pixel  = image->pixels + (size_t)y * image->width + x;

   for (i = 0; i < size; i++, pixel += step)
      if (video_alpha(*pixel) < 255)
         return i;
   return size - 1;
}

static int get_percent(const display_t *display, const char *key, int size)
{
   const int border = (int)(size * settings_get_int(display->settings, key) / 100.0 + 0.5);

   return MIN(size - 1, border);
}

/* False if there isn't any */
static bool find_window(display_t *display)
{
   int left, right, top, bottom;
   bezel_t *bezel = &display->bezel;
   const int w    = bezel->surface.src.w;
   const int h    = bezel->surface.src.h;

   if (settings_get_bool(display->settings, "bezel.win.auto"))
   {
      int y;
      const int pitch = bezel->surface.image.width;

      top    = get_border(bezel, w / 2, 0, h, pitch);
      bottom = h - 1 - get_border(bezel, w / 2, h - 1, h, -pitch);
      y      = (bottom + top) / 2;
      left   = get_border(bezel, 0, y, w, 1);
      right  = w - 1 - get_border(bezel, w - 1, y, w, -1);
   }
   else
   {
      left   = get_percent(display, "bezel.win.left", w);
      right  = w - 1 - get_percent(display, "bezel.win.right", w);
      top    = get_percent(display, "bezel.win.top", h);
      bottom = h - 1 - get_percent(display, "bezel.win.bottom", h);
   }
   if (left >= right || top >= bottom)
      return false;

   bezel->is_shown = true;
   bezel->width    = w;
   bezel->height   = h;
   bezel->window.x = left;
   bezel->window.y = top;
   bezel->window.w = right - left;
   bezel->window.h = bottom - top;
   return true;
}
#endif

bool bezel_load(display_t *display)
{
#ifdef IMAGE_SUPPORT
   char name[BEZEL_NAME_SIZE];
   char path[sizeof(display->bezel.path)];
   char text[BEZEL_NAME_SIZE + 60];
   bezel_t *bezel             = &display->bezel;
   const display_host_t *host = &display->host;
   const settings_t *settings = display->settings;
   const console_t *console   = host->console(host->data);

   hide(bezel);
   if (display->type != DISPLAY_EMULATOR || !console || !settings_get_bool(settings, "bezel.show") ||
         (!settings_get_bool(settings, "fullscreen") &&
          !settings_get_bool(settings, "bezel.windowed")))
      return false;

   strlcpy(path, host->bezel_directory(host->data), sizeof(path));
   if (!bezel_find(console->config.properties, path, true, name))
   {
      display_say(display, "No bezel image found");
      return false;
   }
   strlcat(path, name, sizeof(path));
   strlcat(path, ".png", sizeof(path));

   /* The same one is often needed again. */
   if (!bezel->has_surface || strcmp(path, bezel->path))
   {
      bezel_free(bezel);
      bezel->has_surface = video_surface_init(&bezel->surface, &display->video, 1, 1, VIDEO_SHARP);
      if (!bezel->has_surface || !host->load_image(host->data, path, &bezel->surface))
         bezel_free(bezel);
      else
         strcpy(bezel->path, path);
   }
   if (bezel->has_surface && find_window(display))
      return true;

   bezel_free(bezel);
   sprintf(text, "Invalid bezel image ('%s')!", name);
   display_say(display, text);
#else
   hide(&display->bezel);
#endif
   return false;
}

void bezel_place(display_t *display)
{
   bezel_t *bezel             = &display->bezel;
   const display_mode_t *mode = &display->mode;
   video_rect_t *dst          = &bezel->surface.dst;

   if (!bezel->has_surface)
      return;
   bezel->surface.is_hidden = !bezel->is_shown;
   if (!bezel->is_shown)
      return;

   dst->w = MIN(mode->width, (int)(mode->image.w * bezel_ratio_x(bezel) + 0.5));
   dst->h = MIN(mode->height, (int)(mode->image.h * bezel_ratio_y(bezel) + 0.5));
   dst->x = (mode->width - dst->w) / 2;
   dst->y = (mode->height - dst->h) / 2;
   bezel->surface.is_blended = true;
}
