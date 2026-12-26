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

#include <stdlib.h>
#include <string.h>

#include <encodings/utf.h>

#include "file_lend.h"

#if defined(_WIN32)
#define FILE_PATH_STACK 1024

/* Points at 'path' converted, in 'buf' or in memory to be freed. */
static char *file_path_utf8(const char *path, char *buf)
{
   return local_to_utf8_string_buf_or_alloc(path, buf, FILE_PATH_STACK);
}
#endif

int file_lend_open(struct file_lend *file, const char *path)
{
   void *data   = NULL;
   int64_t size = 0;
   int ok;
#if defined(_WIN32)
   char buf[FILE_PATH_STACK];
   char *utf8;
#endif

   memset(file, 0, sizeof(*file));
#if defined(_WIN32)
   if (!(utf8 = file_path_utf8(path, buf)))
      return 0;
   path = utf8;
#endif

   ok = filestream_read_file_or_map(path, &data, &size,
         RETRO_VFS_FILE_ACCESS_HINT_FREQUENT_ACCESS, &file->mapped) != 0;

#if defined(_WIN32)
   if (utf8 != buf)
      free(utf8);
#endif
   if (!ok)
   {
      file->mapped = NULL;
      return 0;
   }

   file->data = (const uint8_t*)data;
   file->size = (size_t)size;
   if (!file->mapped)
      file->owned = data;
   return 1;
}

int file_lend_open_part(struct file_lend *file, const char *path, size_t limit)
{
   RFILE *stream;
   int64_t size;
#if defined(_WIN32)
   char buf[FILE_PATH_STACK];
   char *utf8 = file_path_utf8(path, buf);
   if (!utf8)
      path = "";
   else
      path = utf8;
#endif

   memset(file, 0, sizeof(*file));
   stream = filestream_open(path, RETRO_VFS_FILE_ACCESS_READ, RETRO_VFS_FILE_ACCESS_HINT_NONE);
#if defined(_WIN32)
   if (utf8 != buf)
      free(utf8);
#endif
   if (!stream)
      return 0;

   if ((size = filestream_get_size(stream)) >= 0)
   {
      if ((uint64_t)size < limit)
         limit = (size_t)size;
      if ((file->owned = malloc(limit ? limit : 1)))
      {
         if (filestream_read(stream, file->owned, (int64_t)limit) == (int64_t)limit)
         {
            file->data = (const uint8_t*)file->owned;
            file->size = limit;
         }
         else
         {
            free(file->owned);
            file->owned = NULL;
         }
      }
   }
   filestream_close(stream);
   return file->owned != NULL;
}

void file_lend_close(struct file_lend *file)
{
   if (file->mapped)
      filestream_close(file->mapped);
   free(file->owned);
   memset(file, 0, sizeof(*file));
}

intfstream_t *file_create(const char *path)
{
   intfstream_t *stream;
#if defined(_WIN32)
   char buf[FILE_PATH_STACK];
   char *utf8 = file_path_utf8(path, buf);
   if (!utf8)
      return NULL;
   path = utf8;
#endif

   stream = intfstream_open_file(path, RETRO_VFS_FILE_ACCESS_WRITE,
         RETRO_VFS_FILE_ACCESS_HINT_NONE);

#if defined(_WIN32)
   if (utf8 != buf)
      free(utf8);
#endif
   return stream;
}
