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

#include "serializer.h"

enum
{
   KIND_CLOSED = 0,  /* nothing to read from or write to */
   KIND_FILE,
   KIND_OWNED,       /* memory of our own */
   KIND_LENT         /* memory of the caller, or none at all to only count */
};

enum
{
   OP_NONE = 0,
   OP_READ,
   OP_WRITE
};

#define TRUE_PATTERN  0xfe
#define FALSE_PATTERN 0x01
#define MIN_CAPACITY  2048

void serializer_init(serializer_t *s)
{
   memset(s, 0, sizeof(*s));
   s->kind = KIND_OWNED;
}

void serializer_init_read(serializer_t *s, const uint8_t *data, size_t size)
{
   memset(s, 0, sizeof(*s));
   s->read_data = data;
   s->size      = size;
   s->kind      = KIND_LENT;
}

void serializer_init_write(serializer_t *s, uint8_t *data, size_t size)
{
   memset(s, 0, sizeof(*s));
   s->read_data  = data;
   s->write_data = data;
   s->capacity   = size;
   s->kind       = KIND_LENT;
}

bool serializer_open(serializer_t *s, const char *path, enum serializer_mode mode)
{
   memset(s, 0, sizeof(*s));

   switch (mode)
   {
      case SERIALIZER_READ_ONLY:
         s->file = fopen(path, "rb");
         break;
      case SERIALIZER_READ_WRITE:
         /* What is there already has to stay */
         if (!(s->file = fopen(path, "r+b")))
            s->file = fopen(path, "w+b");
         break;
      case SERIALIZER_READ_WRITE_TRUNC:
         s->file = fopen(path, "w+b");
         break;
   }

   if (!s->file)
   {
      s->failed = true;
      return false;
   }
   s->kind = KIND_FILE;
   return true;
}

void serializer_free(serializer_t *s)
{
   if (s->file)
      fclose(s->file);
   free(s->buffer);
   memset(s, 0, sizeof(*s));
   s->failed = true;
}

bool serializer_is_open(const serializer_t *s)
{
   return s->kind != KIND_CLOSED;
}

bool serializer_ok(const serializer_t *s)
{
   return !s->failed;
}

void serializer_set_position(serializer_t *s, size_t pos)
{
   if (s->kind == KIND_CLOSED)
      return;

   s->failed = false;
   if (s->kind == KIND_FILE)
   {
      clearerr(s->file);
      if (fseek(s->file, (long)pos, SEEK_SET))
         s->failed = true;
      s->last_op = OP_NONE;
   }
   else
      s->read_pos = s->write_pos = pos < s->size ? pos : s->size;
}

void serializer_rewind(serializer_t *s)
{
   serializer_set_position(s, 0);
}

size_t serializer_size(serializer_t *s)
{
   long pos, end;

   if (s->kind != KIND_FILE)
      return s->size;

   pos = ftell(s->file);
   fseek(s->file, 0, SEEK_END);
   end = ftell(s->file);
   fseek(s->file, pos, SEEK_SET);
   s->last_op = OP_NONE;

   return end > 0 ? (size_t)end : 0;
}

const uint8_t *serializer_data(const serializer_t *s)
{
   return s->read_data;
}

static void serializer_read(serializer_t *s, void *data, size_t size)
{
   if (s->kind == KIND_FILE)
   {
      if (s->last_op == OP_WRITE)
         fseek(s->file, 0, SEEK_CUR);
      s->last_op = OP_READ;
      if (fread(data, 1, size, s->file) == size)
         return;
   }
   else if (size <= s->size - s->read_pos && (s->read_data || !size))
   {
      if (size)
         memcpy(data, s->read_data + s->read_pos, size);
      s->read_pos += size;
      return;
   }

   memset(data, 0, size);
   s->failed = true;
}

uint8_t *serializer_reserve(serializer_t *s, size_t size)
{
   uint8_t *data;

   if (size > s->capacity - s->write_pos)
   {
      size_t capacity = s->capacity + s->capacity / 2;

      if (s->kind != KIND_OWNED)
      {
         s->failed = true;
         return NULL;
      }

      /* Grow by half, to not have to do it for every value */
      if (capacity < s->write_pos + size)
         capacity = s->write_pos + size;
      if (capacity < MIN_CAPACITY)
         capacity = MIN_CAPACITY;
      if (!(data = (uint8_t*)realloc(s->buffer, capacity)))
      {
         s->failed = true;
         return NULL;
      }
      s->buffer   = s->write_data = data;
      s->read_data = data;
      s->capacity  = capacity;
   }

   data          = s->write_data + s->write_pos;
   s->write_pos += size;
   if (s->size < s->write_pos)
      s->size = s->write_pos;
   return data;
}

static void serializer_write(serializer_t *s, const void *data, size_t size)
{
   if (s->kind == KIND_FILE)
   {
      if (s->last_op == OP_READ)
         fseek(s->file, 0, SEEK_CUR);
      s->last_op = OP_WRITE;
      if (fwrite(data, 1, size, s->file) != size)
         s->failed = true;
   }
   else if (s->kind == KIND_LENT && !s->read_data)
   {
      /* Only counting */
      s->write_pos += size;
      if (s->size < s->write_pos)
         s->size = s->write_pos;
   }
   else if (size)
   {
      uint8_t *dest = serializer_reserve(s, size);
      if (dest)
         memcpy(dest, data, size);
   }
}

uint8_t serializer_get_byte(serializer_t *s)
{
   uint8_t val;
   serializer_read(s, &val, 1);
   return val;
}

uint8_t serializer_peek_byte(serializer_t *s)
{
   if (s->kind == KIND_FILE)
   {
      int c;

      if (s->last_op == OP_WRITE)
         fseek(s->file, 0, SEEK_CUR);
      s->last_op = OP_READ;
      if ((c = getc(s->file)) == EOF)
      {
         s->failed = true;
         return 0;
      }
      ungetc(c, s->file);
      return (uint8_t)c;
   }

   if (s->read_pos < s->size && s->read_data)
      return s->read_data[s->read_pos];

   s->failed = true;
   return 0;
}

uint16_t serializer_get_short(serializer_t *s)
{
   uint16_t val;
   serializer_read(s, &val, sizeof(val));
   return val;
}

uint32_t serializer_get_int(serializer_t *s)
{
   uint32_t val;
   serializer_read(s, &val, sizeof(val));
   return val;
}

uint64_t serializer_get_long(serializer_t *s)
{
   uint64_t val;
   serializer_read(s, &val, sizeof(val));
   return val;
}

double serializer_get_double(serializer_t *s)
{
   double val;
   serializer_read(s, &val, sizeof(val));
   return val;
}

bool serializer_get_bool(serializer_t *s)
{
   return serializer_get_byte(s) == TRUE_PATTERN;
}

void serializer_get_byte_array(serializer_t *s, uint8_t *array, size_t count)
{
   serializer_read(s, array, count);
}

void serializer_get_short_array(serializer_t *s, uint16_t *array, size_t count)
{
   serializer_read(s, array, count * sizeof(array[0]));
}

void serializer_get_int_array(serializer_t *s, uint32_t *array, size_t count)
{
   serializer_read(s, array, count * sizeof(array[0]));
}

size_t serializer_get_string(serializer_t *s, char *str, size_t size)
{
   size_t len = serializer_get_int(s);

   if (!size)
   {
      s->failed = true;
      return 0;
   }
   if (len > size - 1)
   {
      len       = size - 1;
      s->failed = true;
   }

   serializer_read(s, str, len);
   if (s->failed)
      len = 0;
   str[len] = '\0';
   return len;
}

void serializer_put_byte(serializer_t *s, uint8_t value)
{
   serializer_write(s, &value, 1);
}

void serializer_put_short(serializer_t *s, uint16_t value)
{
   serializer_write(s, &value, sizeof(value));
}

void serializer_put_int(serializer_t *s, uint32_t value)
{
   serializer_write(s, &value, sizeof(value));
}

void serializer_put_long(serializer_t *s, uint64_t value)
{
   serializer_write(s, &value, sizeof(value));
}

void serializer_put_double(serializer_t *s, double value)
{
   serializer_write(s, &value, sizeof(value));
}

void serializer_put_bool(serializer_t *s, bool value)
{
   serializer_put_byte(s, value ? TRUE_PATTERN : FALSE_PATTERN);
}

void serializer_put_byte_array(serializer_t *s, const uint8_t *array, size_t count)
{
   serializer_write(s, array, count);
}

void serializer_put_short_array(serializer_t *s, const uint16_t *array, size_t count)
{
   serializer_write(s, array, count * sizeof(array[0]));
}

void serializer_put_int_array(serializer_t *s, const uint32_t *array, size_t count)
{
   serializer_write(s, array, count * sizeof(array[0]));
}

void serializer_put_string(serializer_t *s, const char *str, size_t len)
{
   serializer_put_int(s, (uint32_t)len);
   serializer_write(s, str, len);
}
