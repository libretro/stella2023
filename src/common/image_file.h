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

#ifndef IMAGE_FILE_H
#define IMAGE_FILE_H

#include <stddef.h>
#include <stdint.h>

#include <formats/rjpeg.h>
#include <retro_common_api.h>

#include "surface.h"
#include "video_sdl.h"

RETRO_BEGIN_DECLS

/**
  Images in PNG and JPEG files. They are decoded right into the pixels of a
  surface, and encoded from where they are.

  All of these return NULL, or what went wrong.
*/

typedef struct image_reader
{
   rjpeg_t *jpeg;             /* keeps its memory for the next image */
} image_reader_t;

/* All zero is one that wasn't used yet. */
void image_reader_free(image_reader_t *reader);

/* A PNG by its extension, and a JPEG otherwise. The surface gets larger if it has
   to, and its 'src' is the image. 'title' gets what the file says about it, or is
   empty; it is as it was if there is an error, and may be NULL. */
const char *image_load(image_reader_t *reader, const char *path, video_surface_t *surface,
      char *title, size_t title_size);

typedef struct image_note
{
   const char *key;
   const char *text;
} image_note_t;

/* 'pitch' is in pixels, which are 0xAARRGGBB. */
const char *image_save_png(const char *path, const uint32_t *pixels, size_t pitch, int width,
      int height, const image_note_t *notes, size_t num_notes);

RETRO_END_DECLS

#endif /* IMAGE_FILE_H */
