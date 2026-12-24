/*==========================================================================
 *
 *   SSSS    tt          lll  lll
 *  SS  SS   tt           ll   ll
 *  SS     tttttt  eeee   ll   ll   aaaa
 *   SSSS    tt   ee  ee  ll   ll      aa
 *      SS   tt   eeeeee  ll   ll   aaaaa  --  "An Atari 2600 VCS Emulator"
 *  SS  SS   tt   ee      ll   ll  aa  aa
 *   SSSS     ttt  eeeee llll llll  aaaaa
 *
 * Copyright (c) 1995-2024 by Bradford W. Mott, Stephen Anthony
 * and the Stella Team
 *
 * See the file "License.txt" for information on usage and redistribution of
 * this file, and for a DISCLAIMER OF ALL WARRANTIES.
 *==========================================================================*/

#ifndef PNG_TEXT_H
#define PNG_TEXT_H

#include <stddef.h>
#include <stdint.h>

#include <retro_common_api.h>
#include <streams/interface_stream.h>

RETRO_BEGIN_DECLS

/*
 * The text chunks (tEXt, zTXt and iTXt) of a PNG held in memory.
 * rpng decodes and encodes the image; these handle the texts around it.
 */

/* One text. 'key' is terminated and points into the file; 'text' is not
 * terminated, and points into the file or, for a compressed one, into
 * memory valid until the call returns. */
typedef void (*png_text_cb)(void *user, const char *key,
      const char *text, size_t text_len);

void png_text_read(const uint8_t *data, size_t size,
      png_text_cb found, void *user);

/* Append to a complete PNG that was just written to 'stream'. Any number
 * of png_text_append() calls go between one png_text_begin() and one
 * png_text_end(). They return 1 on success. */
int png_text_begin(intfstream_t *stream);
int png_text_append(intfstream_t *stream, const char *key,
      const char *text, size_t text_len);
int png_text_end(intfstream_t *stream);

RETRO_END_DECLS

#endif
