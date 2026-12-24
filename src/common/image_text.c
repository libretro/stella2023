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

#ifdef IMAGE_SUPPORT

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <encodings/crc32.h>
#include <encodings/deflate.h>

#include "image_text.h"

#define PNG_TAG(a, b, c, d) \
   (((uint32_t)(a) << 24) | ((uint32_t)(b) << 16) | ((uint32_t)(c) << 8) | (uint32_t)(d))

/* Length, type and CRC around a chunk's data */
#define PNG_CHUNK_EXTRA  12
#define PNG_KEY_MAX      79
/* No text worth showing is longer; a tiny chunk can inflate to gigabytes */
#define PNG_TEXT_MAX     (8 * 1024 * 1024)

static const uint8_t png_iend[PNG_CHUNK_EXTRA] =
   { 0, 0, 0, 0, 'I', 'E', 'N', 'D', 0xae, 0x42, 0x60, 0x82 };

static uint32_t png_get32(const uint8_t *p)
{
   return PNG_TAG(p[0], p[1], p[2], p[3]);
}

static void png_put32(uint8_t *p, uint32_t v)
{
   p[0] = (uint8_t)(v >> 24);
   p[1] = (uint8_t)(v >> 16);
   p[2] = (uint8_t)(v >> 8);
   p[3] = (uint8_t)v;
}

static void png_text_inflate(const char *key, const uint8_t *in, size_t in_len,
      png_text_cb found, void *user)
{
   void *inf    = rinflate_new(15);
   uint8_t *out = NULL;
   size_t cap   = in_len < 1024 ? 4096 : in_len * 4;
   size_t len   = 0;

   if (!inf)
      return;
   rinflate_set_in(inf, in, in_len);
   for (;;)
   {
      size_t rd     = 0;
      size_t wr     = 0;
      int res;
      uint8_t *more;

      if (cap > PNG_TEXT_MAX)
         cap = PNG_TEXT_MAX;
      if (!(more = (uint8_t*)realloc(out, cap)))
         break;
      out = more;
      rinflate_set_out(inf, out + len, cap - len);
      res  = rinflate_process(inf, &rd, &wr);
      len += wr;
      if (res == RDEFLATE_PROCESS_END)
      {
         found(user, key, (const char*)out, len);
         break;
      }
      /* An error, input that ran out, or a text over the limit */
      if (res != RDEFLATE_PROCESS_NEXT || len < cap || cap == PNG_TEXT_MAX)
         break;
      cap *= 2;
   }
   free(out);
   rinflate_free(inf);
}

void png_text_read(const uint8_t *data, size_t size,
      png_text_cb found, void *user)
{
   size_t pos = 8; /* past the signature */

   while (size >= PNG_CHUNK_EXTRA && pos <= size - PNG_CHUNK_EXTRA)
   {
      const uint8_t *body = data + pos + 8;
      uint32_t len        = png_get32(data + pos);
      uint32_t type       = png_get32(data + pos + 4);
      const uint8_t *text;
      const uint8_t *end;

      if (len > size - pos - PNG_CHUNK_EXTRA || type == PNG_TAG('I','E','N','D'))
         return;
      pos += (size_t)len + PNG_CHUNK_EXTRA;

      if (     type != PNG_TAG('t','E','X','t')
            && type != PNG_TAG('z','T','X','t')
            && type != PNG_TAG('i','T','X','t'))
         continue;
      end = body + len;
      if (encoding_crc32(0, body - 4, (size_t)len + 4) != png_get32(end))
         continue;
      /* The keyword and its terminator */
      if (!(text = (const uint8_t*)memchr(body, 0, len)) || text == body)
         continue;
      text++;

      if (type == PNG_TAG('t','E','X','t'))
         found(user, (const char*)body, (const char*)text, (size_t)(end - text));
      else if (type == PNG_TAG('z','T','X','t'))
      {
         /* Compression method 0 is the only one there is */
         if (end - text > 1 && !*text)
            png_text_inflate((const char*)body, text + 1,
                  (size_t)(end - text - 1), found, user);
      }
      else
      {
         int compressed;
         if (end - text < 2)
            continue;
         if ((compressed = text[0]) && text[1])
            continue;
         text += 2;
         /* Language tag, then the translated keyword */
         if (!(text = (const uint8_t*)memchr(text, 0, (size_t)(end - text))))
            continue;
         text++;
         if (!(text = (const uint8_t*)memchr(text, 0, (size_t)(end - text))))
            continue;
         text++;
         if (compressed)
            png_text_inflate((const char*)body, text, (size_t)(end - text),
                  found, user);
         else
            found(user, (const char*)body, (const char*)text,
                  (size_t)(end - text));
      }
   }
}

int png_text_begin(intfstream_t *stream)
{
   /* Text may follow the image data, so it takes the place of IEND, which
    * png_text_end() then writes again. */
   int64_t end = intfstream_tell(stream);
   return end >= PNG_CHUNK_EXTRA
      && intfstream_seek(stream, end - PNG_CHUNK_EXTRA, SEEK_SET) >= 0;
}

int png_text_append(intfstream_t *stream, const char *key,
      const char *text, size_t text_len)
{
   uint8_t head[8 + PNG_KEY_MAX + 1];
   uint8_t tail[4];
   uint32_t crc;
   size_t key_len = strlen(key);
   size_t head_len;

   if (!key_len || key_len > PNG_KEY_MAX || text_len > 0x7fffffff - PNG_KEY_MAX - 1)
      return 0;
   png_put32(head, (uint32_t)(key_len + 1 + text_len));
   memcpy(head + 4, "tEXt", 4);
   memcpy(head + 8, key, key_len + 1);
   head_len = 8 + key_len + 1;
   crc      = encoding_crc32(0, head + 4, head_len - 4);
   crc      = encoding_crc32(crc, (const uint8_t*)text, text_len);
   png_put32(tail, crc);

   return intfstream_write(stream, head, head_len) == (int64_t)head_len
      && (!text_len || intfstream_write(stream, text, text_len) == (int64_t)text_len)
      && intfstream_write(stream, tail, sizeof(tail)) == (int64_t)sizeof(tail);
}

int png_text_end(intfstream_t *stream)
{
   return intfstream_write(stream, png_iend, sizeof(png_iend))
      == (int64_t)sizeof(png_iend);
}

/* TIFF values, little-endian or not */
static uint32_t tiff_get(const uint8_t *p, unsigned bytes, int little)
{
   uint32_t v = 0;
   unsigned i;
   for (i = 0; i < bytes; i++)
      v = (v << 8) | p[little ? bytes - 1 - i : i];
   return v;
}

#define TIFF_ENTRY_SIZE   12
#define TIFF_ASCII        2
#define TIFF_DESCRIPTION  0x010e

static const char *tiff_description(const uint8_t *tiff, size_t size, size_t *text_len)
{
   size_t pos;
   uint32_t count;
   int little;

   if (size < 8)
      return NULL;
   little = tiff[0] == 'I';
   if (tiff[0] != tiff[1] || (!little && tiff[0] != 'M') || tiff_get(tiff + 2, 2, little) != 42)
      return NULL;
   pos = tiff_get(tiff + 4, 4, little);
   if (pos > size - 2)
      return NULL;

   count = tiff_get(tiff + pos, 2, little);
   for (pos += 2; count && size - pos >= TIFF_ENTRY_SIZE; count--, pos += TIFF_ENTRY_SIZE)
   {
      const uint8_t *entry = tiff + pos;
      const char *text;
      const char *nul;
      size_t len;
      size_t offset;

      if (     tiff_get(entry, 2, little) != TIFF_DESCRIPTION
            || tiff_get(entry + 2, 2, little) != TIFF_ASCII)
         continue;
      /* Up to four bytes are in the entry itself */
      len    = tiff_get(entry + 4, 4, little);
      offset = len > 4 ? tiff_get(entry + 8, 4, little) : pos + 8;
      if (offset > size || len > size - offset)
         return NULL;
      text = (const char*)tiff + offset;
      if ((nul = (const char*)memchr(text, 0, len)))
         len = (size_t)(nul - text);
      while (len && text[len - 1] == ' ')
         len--;
      *text_len = len;
      return len ? text : NULL;
   }
   return NULL;
}

const char *jpeg_text_description(const uint8_t *data, size_t size, size_t *text_len)
{
   size_t pos = 2;

   if (size < 4 || data[0] != 0xff || data[1] != 0xd8)
      return NULL;
   while (size - pos >= 4 && data[pos] == 0xff)
   {
      unsigned marker = data[pos + 1];
      size_t len;

      if (marker == 0xff) /* padding */
      {
         pos++;
         continue;
      }
      /* The image starts, or it ends */
      if (marker == 0xda || marker == 0xd9)
         break;
      len = ((size_t)data[pos + 2] << 8) | data[pos + 3];
      if (len < 2 || len > size - pos - 2)
         break;
      if (marker == 0xe1 && len >= 8 && !memcmp(data + pos + 4, "Exif\0", 6))
         return tiff_description(data + pos + 10, len - 8, text_len);
      pos += 2 + len;
   }
   return NULL;
}

#endif
