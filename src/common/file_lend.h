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

#ifndef FILE_LEND_H
#define FILE_LEND_H

#include <stddef.h>
#include <stdint.h>

#include <retro_common_api.h>
#include <streams/file_stream.h>
#include <streams/interface_stream.h>

RETRO_BEGIN_DECLS

/*
 * A whole file lent to a decoder: mapped where the platform can map it,
 * otherwise read once into memory. The bytes are read-only and stay
 * valid until file_lend_close().
 *
 * Paths are in the encoding the rest of Stella uses (the ANSI code page
 * on Windows), and are converted to the UTF-8 file_stream expects.
 */
struct file_lend
{
   const uint8_t *data;
   size_t         size;
   RFILE         *mapped;  /* owns 'data' when mapped */
   void          *owned;   /* owns 'data' when it had to be read */
};

/* Returns 1 on success. On failure 'file' is left empty, and closing it
 * is harmless. */
int file_lend_open(struct file_lend *file, const char *path);
/* The same for not more than 'limit' bytes, which are always read. */
int file_lend_open_part(struct file_lend *file, const char *path, size_t limit);
void file_lend_close(struct file_lend *file);

/* Create (or replace) a file for writing; NULL on failure. */
intfstream_t *file_create(const char *path);

RETRO_END_DECLS

#endif
