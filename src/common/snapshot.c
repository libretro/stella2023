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

#include "image_file.h"
#include "snapshot.h"
#include "version.h"

#define PATH_EXTRA 24         /* room for a number and the extension */

#if defined(__i386__) || defined(_M_IX86)
#define PROCESSOR "i386"
#elif defined(__x86_64__) || defined(_WIN64)
#define PROCESSOR "x86_64"
#elif defined(__powerpc__) || defined(__ppc__)
#define PROCESSOR "ppc"
#elif defined(__arm__) || defined(__thumb__)
#define PROCESSOR "arm32"
#elif defined(__aarch64__)
#define PROCESSOR "arm64"
#else
#define PROCESSOR "NOARCH"
#endif

void snapshots_init(snapshots_t *snapshots, display_t *display)
{
   memset(snapshots, 0, sizeof(*snapshots));
   snapshots->display = display;
}

void snapshots_free(snapshots_t *snapshots)
{
   free(snapshots->pixels);
   snapshots->pixels     = NULL;
   snapshots->num_pixels = 0;
}

void snapshots_stop(snapshots_t *snapshots)
{
   snapshots->interval = 0;
   snapshots->counter  = 0;
   snapshots_free(snapshots);
}

bool snapshots_is_due(snapshots_t *snapshots)
{
   return snapshots->interval && ++snapshots->counter % (unsigned)snapshots->interval == 0;
}

void snapshots_toggle(snapshots_t *snapshots, bool every_frame)
{
   display_t *display = snapshots->display;
   char text[64];

   if (snapshots->interval)
   {
      sprintf(text, "Disabling snapshots, generated %u files",
            snapshots->counter / (unsigned)snapshots->interval);
      snapshots_stop(snapshots);
   }
   else
   {
      int interval = 1;

      if (every_frame)
         strcpy(text, "Enabling snapshots every frame");
      else
      {
         const console_t *console = display->host.console(display->host.data);

         interval = settings_get_int(display->settings, "ssinterval");
         sprintf(text, "Enabling snapshots in %d second intervals", interval);
         interval *= console ? (int)console_frame_rate(console) : 0;
      }
      snapshots->interval = interval > 0 ? interval : 0;
      snapshots->counter  = 0;
   }
   display_say(display, text);
}

char *snapshot_new_path(const char *path)
{
   size_t length  = strlen(path);
   char *whole    = (char*)malloc(length + PATH_EXTRA);
   unsigned count = 0;

   if (!whole)
      return NULL;
   memcpy(whole, path, length);
   strcpy(whole + length, ".png");
   while (fs_system_can_access(whole, 0))
      sprintf(whole + length, "_%u.png", ++count);
   return whole;
}

/* The window, without the messages */
static const char *save_window(snapshots_t *snapshots, const char *path,
      const image_note_t *notes, size_t num_notes)
{
   display_t *display        = snapshots->display;
   const video_rect_t *image = &display->mode.image;
   const char *error;
   video_rect_t rect;
   size_t num_pixels;

   rect.x     = video_scale_x(&display->video, image->x);
   rect.y     = video_scale_y(&display->video, image->y);
   rect.w     = video_scale_x(&display->video, image->w);
   rect.h     = video_scale_y(&display->video, image->h);
   num_pixels = (size_t)rect.w * (size_t)rect.h;

   if (num_pixels > snapshots->num_pixels)
   {
      snapshots_free(snapshots);
      if (!(snapshots->pixels = (uint32_t*)malloc(num_pixels * sizeof(uint32_t))))
         return "Not enough memory for the snapshot";
      snapshots->num_pixels = num_pixels;
   }

   display_enable_messages(display, false);
   tia_view_render_snapshot(display);
   video_read_pixels(&display->video, snapshots->pixels, (size_t)rect.w * sizeof(uint32_t),
         &rect);
   error = image_save_png(path, snapshots->pixels, (size_t)rect.w, rect.w, rect.h, notes,
         num_notes);
   display_enable_messages(display, true);

   /* Only the next one of a series has a use for it. */
   if (!snapshots->interval)
      snapshots_free(snapshots);
   return error;
}

static const char *save_picture(display_t *display, const char *path, const image_note_t *notes,
      size_t num_notes)
{
   const char *error = "Not enough memory for the snapshot";
   surface_t surface;

   memset(&surface, 0, sizeof(surface));
   if (tia_view_copy(display, &surface))
      error = image_save_png(path, surface.pixels, (size_t)surface.width, surface.width,
            surface.height, notes, num_notes);
   surface_free(&surface);
   return error;
}

void snapshots_take(snapshots_t *snapshots, const char *directory, const fs_node_t *rom,
      uint32_t number)
{
   display_t *display         = snapshots->display;
   const settings_t *settings = display->settings;
   const console_t *console   = display->host.console(display->host.data);
   bool has_game_name         = !strcmp(settings_get(settings, "snapname"), "int");
   const char *error          = "Not enough memory for the snapshot";
   char *path                 = NULL;
   image_note_t notes[5];
   const char *game;
   char *file_name;
   char program[80];
   char effects[256];

   if (!console)
      return;

   game      = properties_get(console->config.properties, PROP_CART_NAME);
   file_name = fs_node_name_with(rom, "");
   if (file_name)
   {
      const char *name = has_game_name ? game : file_name;
      size_t length    = strlen(directory) + strlen(name);

      if ((path = (char*)malloc(length + PATH_EXTRA)))
      {
         strcpy(path, directory);
         strcat(path, name);
         if (number)
            sprintf(path + length, "_%08lx.png", (unsigned long)number);
         else if (settings_get_bool(settings, "sssingle"))
            strcpy(path + length, ".png");
         else
         {
            char *unused = snapshot_new_path(path);

            free(path);
            path = unused;
         }
      }
      free(file_name);
   }

   if (path)
   {
      sprintf(program, "Stella %s (Build %s) [%s]", STELLA_VERSION, STELLA_BUILD, PROCESSOR);
      tia_view_describe(display, effects, sizeof(effects));

      notes[0].key  = "Title";
      notes[0].text = "Snapshot";
      notes[1].key  = "Software";
      notes[1].text = program;
      notes[2].key  = "ROM Name";
      notes[2].text = has_game_name ? game : fs_node_name(rom);
      notes[3].key  = "ROM MD5";
      notes[3].text = properties_get(console->config.properties, PROP_CART_MD5);
      notes[4].key  = "TV Effects";
      notes[4].text = effects;

      error = settings_get_bool(settings, "ss1x") ? save_picture(display, path, notes, 5)
            : save_window(snapshots, path, notes, 5);
      free(path);
   }
   display_say(display, error ? error : "Snapshot saved");
}
