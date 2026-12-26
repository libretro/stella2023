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

#include <stdlib.h>
#include <string.h>

#include <formats/image.h>
#include <formats/rpng.h>
#include <retro_endianness.h>

#include "file_lend.h"
#include "image_text.h"
#include "image_file.h"

/* ---------------------------------------------------------------------- */
/* PNG                                                                    */
/* ---------------------------------------------------------------------- */

typedef struct png_title
{
   char *text;                /* NULL if nobody asks */
   size_t size;
   bool is_found;
} png_title_t;

static void copy_text(char *to, size_t size, const char *text, size_t length)
{
   if (length >= size)
      length = size - 1;
   memcpy(to, text, length);
   to[length] = '\0';
}

static void note_found(void *user, const char *key, const char *text, size_t length)
{
   png_title_t *title = (png_title_t*)user;

   if (title->is_found || !title->text)
      return;
   if (!strcmp(key, "Title"))
   {
      copy_text(title->text, title->size, text, length);
      title->is_found = true;
   }
   /* Snapshots of old versions have none. */
   else if (!strcmp(key, "Software") && length >= 6 && !memcmp(text, "Stella", 6))
      copy_text(title->text, title->size, "Snapshot", 8);
}

static bool make_room(video_surface_t *surface, unsigned width, unsigned height)
{
   return ((int)width <= surface->image.width && (int)height <= surface->image.height)
         || video_surface_resize(surface, (int)width, (int)height);
}

static void set_source(video_surface_t *surface, unsigned width, unsigned height)
{
   surface->src.x = 0;
   surface->src.y = 0;
   surface->src.w = (int)width;
   surface->src.h = (int)height;
}

static const char *load_png(rpng_t *png, const struct file_lend *file, video_surface_t *surface)
{
   struct rpng_info info;
   void *pixels    = NULL;
   unsigned width  = 0;
   unsigned height = 0;
   int result      = IMAGE_PROCESS_ERROR;

   memset(&info, 0, sizeof(info));
   /* The file is only read from. */
   if (!rpng_set_buf_ptr(png, (void*)file->data, file->size) || !rpng_start(png))
      return "Unknown format in PNG image";
   rpng_set_raw_colour(png, true);
   while (rpng_iterate_image(png));
   if (!rpng_is_valid(png) || !rpng_get_info(png, &info))
      return "Unknown format in PNG image";

   if (!make_room(surface, info.width, info.height))
      return "Not enough memory for the image";
   surface->image.is_changed = true;
   if (rpng_set_output(png, surface->image.pixels, (unsigned)surface->image.width))
      do
         result = rpng_process_image(png, &pixels, file->size, &width, &height, false);
      while (result == IMAGE_PROCESS_NEXT);
   if (result != IMAGE_PROCESS_END)
      return "Error decoding the PNG image";
   set_source(surface, info.width, info.height);
   return NULL;
}

/* ---------------------------------------------------------------------- */
/* JPEG                                                                   */
/* ---------------------------------------------------------------------- */

static bool jpeg_size(void *user, unsigned width, unsigned height)
{
   return make_room((video_surface_t*)user, width, height);
}

static uint8_t *jpeg_row(void *user, unsigned y)
{
   surface_t *image = &((video_surface_t*)user)->image;

   return (uint8_t*)(image->pixels + (size_t)y * (size_t)image->width);
}

static const char *load_jpeg(image_reader_t *reader, const struct file_lend *file,
      video_surface_t *surface)
{
   struct rjpeg_rows rows;
   unsigned width  = 0;
   unsigned height = 0;

   if (!reader->jpeg && !(reader->jpeg = rjpeg_alloc()))
      return "Not enough memory for the image";
   rows.size = jpeg_size;
   rows.row  = jpeg_row;
   rows.done = NULL;
   rows.user = surface;

   surface->image.is_changed = true;
   if (!rjpeg_decode_rows(reader->jpeg, file->data, file->size, false, &rows, &width, &height))
      return "Error decoding the JPG image";

#ifdef MSB_FIRST
   {
      unsigned x, y;

      /* The rows are BGRA bytes. */
      for (y = 0; y < height; y++)
      {
         uint32_t *row = (uint32_t*)jpeg_row(surface, y);

         for (x = 0; x < width; x++)
            row[x] = SWAP32(row[x]);
      }
   }
#endif
   set_source(surface, width, height);
   return NULL;
}

/* ---------------------------------------------------------------------- */

void image_reader_free(image_reader_t *reader)
{
   rjpeg_free(reader->jpeg);
   reader->jpeg = NULL;
}

const char *image_load(image_reader_t *reader, const char *path, video_surface_t *surface,
      char *title, size_t title_size)
{
   const char *extension = strrchr(path, '.');
   const char *error;
   struct file_lend file;

   if (!file_lend_open(&file, path))
      return "No image found";

   if (extension && !strcmp(extension, ".png"))
   {
      rpng_t *png = rpng_alloc();

      error = png ? load_png(png, &file, surface) : "Couldn't allocate memory for PNG image";
      rpng_free(png);
      if (!error && title)
      {
         png_title_t found;

         found.text     = title;
         found.size     = title_size;
         found.is_found = false;
         title[0]       = '\0';
         png_text_read(file.data, file.size, note_found, &found);
      }
   }
   else if (!(error = load_jpeg(reader, &file, surface)) && title)
   {
      size_t length    = 0;
      const char *text = jpeg_text_description(file.data, file.size, &length);

      copy_text(title, title_size, text ? text : "", text ? length : 0);
   }
   file_lend_close(&file);
   return error;
}

const char *image_save_png(const char *path, const uint32_t *pixels, size_t pitch, int width,
      int height, const image_note_t *notes, size_t num_notes)
{
   intfstream_t *out = file_create(path);
   bool is_done;
   size_t i;

   if (!out)
      return "ERROR: Couldn't create snapshot file";

   is_done = width > 0 && height > 0
         && rpng_save_image_stream_fmt((const uint8_t*)pixels, out, (unsigned)width,
               (unsigned)height, (int)(pitch * sizeof(*pixels)), RPNG_PIXFMT_XRGB8888, NULL);
   if (is_done && num_notes)
   {
      is_done = png_text_begin(out) != 0;
      for (i = 0; i < num_notes; i++)
         is_done = is_done
               && png_text_append(out, notes[i].key, notes[i].text, strlen(notes[i].text));
      is_done = is_done && png_text_end(out);
   }
   is_done = intfstream_close(out) == 0 && is_done;
   free(out);
   return is_done ? NULL : "ERROR: Couldn't write snapshot file";
}
