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

#include <string.h>

#include "serializer.h"

#define TRUE_PATTERN  0xfe
#define FALSE_PATTERN 0x01

void serializer_init_read(serializer_t *s, const uint8_t *data, size_t size)
{
   memset(s, 0, sizeof(*s));
   s->read_data = data;
   s->size      = size;
}

void serializer_init_write(serializer_t *s, uint8_t *data, size_t size)
{
   memset(s, 0, sizeof(*s));
   s->write_data = data;
   s->size       = size;
   s->counts     = !data;
}

bool serializer_ok(const serializer_t *s)
{
   return !s->failed;
}

size_t serializer_position(const serializer_t *s)
{
   return s->pos;
}

static void serializer_read(serializer_t *s, void *data, size_t size)
{
   if (s->read_data && size <= s->size - s->pos)
   {
      memcpy(data, s->read_data + s->pos, size);
      s->pos += size;
   }
   else
   {
      memset(data, 0, size);
      s->failed = true;
   }
}

static void serializer_write(serializer_t *s, const void *data, size_t size)
{
   if (s->write_data && size <= s->size - s->pos)
      memcpy(s->write_data + s->pos, data, size);
   else if (!s->counts)
   {
      s->failed = true;
      return;
   }
   s->pos += size;
}

uint8_t serializer_get_byte(serializer_t *s)
{
   uint8_t val;
   serializer_read(s, &val, 1);
   return val;
}

uint8_t serializer_peek_byte(serializer_t *s)
{
   if (s->pos < s->size && s->read_data)
      return s->read_data[s->pos];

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
