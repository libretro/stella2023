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

#ifndef SERIALIZER_H
#define SERIALIZER_H

#include <stddef.h>
#include <stdint.h>

#include <boolean.h>
#include <retro_common_api.h>

RETRO_BEGIN_DECLS

/**
  A stream of binary data for (de)serializing objects, in memory that the
  caller lends.

  Bytes are written as they are, shorts as 2 bytes, integers as 4 bytes, long
  integers and doubles as 8 bytes, all in the byte order of the host. Strings
  are their length as an integer and then their characters, booleans are one
  byte with a special pattern.

  Nothing here reports an error by itself: a failed read answers zeros, and
  'serializer_ok' tells whether everything so far has worked.
*/
typedef struct serializer
{
   const uint8_t *read_data;  /* only one of them is set */
   uint8_t *write_data;
   size_t size;
   size_t pos;
   bool counts;               /* nothing is written, only the bytes count */
   bool failed;
} serializer_t;

/* The memory has to stay valid while this is used. Going beyond 'size' fails.
 * Writing to NULL only counts the bytes. */
void serializer_init_read(serializer_t *s, const uint8_t *data, size_t size);
void serializer_init_write(serializer_t *s, uint8_t *data, size_t size);

/* Whether every read and write so far was complete. */
bool serializer_ok(const serializer_t *s);

/* How many bytes were read or written. */
size_t serializer_position(const serializer_t *s);

uint8_t  serializer_get_byte(serializer_t *s);
uint8_t  serializer_peek_byte(serializer_t *s);  /* the next 'get_byte' */
uint16_t serializer_get_short(serializer_t *s);
uint32_t serializer_get_int(serializer_t *s);
uint64_t serializer_get_long(serializer_t *s);
double   serializer_get_double(serializer_t *s);
bool     serializer_get_bool(serializer_t *s);
void     serializer_get_byte_array(serializer_t *s, uint8_t *array, size_t count);
void     serializer_get_short_array(serializer_t *s, uint16_t *array, size_t count);
void     serializer_get_int_array(serializer_t *s, uint32_t *array, size_t count);

/* Reads a string into 'str', which is always terminated, and answers its
 * length. One that doesn't fit in 'size' is cut off there and fails. */
size_t   serializer_get_string(serializer_t *s, char *str, size_t size);

void serializer_put_byte(serializer_t *s, uint8_t value);
void serializer_put_short(serializer_t *s, uint16_t value);
void serializer_put_int(serializer_t *s, uint32_t value);
void serializer_put_long(serializer_t *s, uint64_t value);
void serializer_put_double(serializer_t *s, double value);
void serializer_put_bool(serializer_t *s, bool value);
void serializer_put_byte_array(serializer_t *s, const uint8_t *array, size_t count);
void serializer_put_short_array(serializer_t *s, const uint16_t *array, size_t count);
void serializer_put_int_array(serializer_t *s, const uint32_t *array, size_t count);
void serializer_put_string(serializer_t *s, const char *str, size_t len);

RETRO_END_DECLS

#endif
