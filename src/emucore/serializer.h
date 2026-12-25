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
#include <stdio.h>
#include <stdint.h>

#include <boolean.h>
#include <retro_common_api.h>

RETRO_BEGIN_DECLS

/**
  A stream of binary data for (de)serializing objects, in a file or in memory.

  Bytes are written as they are, shorts as 2 bytes, integers as 4 bytes, long
  integers and doubles as 8 bytes, all in the byte order of the host. Strings
  are their length as an integer and then their characters, booleans are one
  byte with a special pattern.

  Nothing here reports an error by itself: a failed read answers zeros, and
  'serializer_ok' tells whether everything so far has worked.
*/
typedef struct serializer
{
   FILE *file;                /* the file, if this is one                    */
   uint8_t *buffer;           /* memory of our own, which grows as needed    */
   const uint8_t *read_data;  /* the memory, for reading                     */
   uint8_t *write_data;       /* the same for writing, if allowed            */
   size_t capacity;           /* what fits in there                          */
   size_t size;               /* what was written, or can be read            */
   size_t write_pos;
   size_t read_pos;
   uint8_t kind;
   uint8_t last_op;           /* a file needs a seek between read and write  */
   bool failed;
} serializer_t;

enum serializer_mode
{
   SERIALIZER_READ_ONLY = 0,
   SERIALIZER_READ_WRITE,       /* created if missing, contents are kept */
   SERIALIZER_READ_WRITE_TRUNC
};

/* Memory of its own, which grows as it is written to. */
void serializer_init(serializer_t *s);

/* Memory lent by the caller, which has to stay valid while this is used.
 * Going beyond 'size' fails. Writing to NULL only counts the bytes. */
void serializer_init_read(serializer_t *s, const uint8_t *data, size_t size);
void serializer_init_write(serializer_t *s, uint8_t *data, size_t size);

/* A file. A read-only one has to exist. Answers whether it is open; if not,
 * the serializer is closed and everything done with it fails. */
bool serializer_open(serializer_t *s, const char *path, enum serializer_mode mode);

/* Closes the file or gives back the memory. The serializer is closed then,
 * and may be initialized again. Safe on a zeroed serializer. */
void serializer_free(serializer_t *s);

/* Whether it can be read from or written to at all. */
bool serializer_is_open(const serializer_t *s);

/* Whether every read and write so far was complete. */
bool serializer_ok(const serializer_t *s);

/* Go to another place in the stream. What failed before is forgotten. */
void serializer_set_position(serializer_t *s, size_t pos);
void serializer_rewind(serializer_t *s);

/* The current total size of the stream. */
size_t serializer_size(serializer_t *s);

/* The bytes of a stream in memory, 'serializer_size' of them, valid until the
 * next write. NULL for a file. */
const uint8_t *serializer_data(const serializer_t *s);

/* Appends 'size' bytes to a stream in memory and answers where they are, to
 * be filled in before the next write. NULL if that fails. */
uint8_t *serializer_reserve(serializer_t *s, size_t size);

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
