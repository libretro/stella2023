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

#ifndef JSON_TEXT_H
#define JSON_TEXT_H

#include <stddef.h>
#include <stdint.h>
#include <boolean.h>

#include <retro_common_api.h>
#include <formats/rjson.h>

RETRO_BEGIN_DECLS

/*
 * JSON read where it lies, and written as it is produced, on top of rjson.
 *
 * Nothing builds a tree: a value is a span (rjson_span_t) of the text it was
 * found in, which has to stay in place for as long as the value is used.
 */

/* Checks a whole document, and gives its outermost value. Returns 0 when it
 * isn't valid JSON. Bytes that aren't UTF-8 are let through in strings, since
 * file names may contain them. */
int json_read(const char *text, size_t len, rjson_span_t *value);

/* Visits what is directly inside an array or object, in order. Any other
 * value is empty. */
struct json_walk
{
   const char *pos;
   const char *end;
   int named;
};

void json_walk_start(struct json_walk *walk, const rjson_span_t *value);
/* Returns 0 at the end. 'name' is only set inside an object, and may be NULL. */
int json_walk_next(struct json_walk *walk, rjson_span_t *name, rjson_span_t *value);

/* Whether a string value, such as a name, is the given text. */
int json_equal(const rjson_span_t *value, const char *text);

/* Gives the member of an object with that name, or returns 0. */
int json_find(const rjson_span_t *object, const char *name, rjson_span_t *value);

/* Returns 0 when the value isn't a number. */
int json_get_int(const rjson_span_t *value, int32_t *number);
/* Returns 0 when the value isn't true or false. */
int json_get_bool(const rjson_span_t *value, bool *flag);
/* Decodes a string to 'out', which needs room for value->length bytes, and
 * terminates it. Returns 0 when the value isn't a string. */
int json_get_string(const rjson_span_t *value, char *out, size_t *len);

/*
 * The writer indents by 'indent' spaces per level, or writes everything on
 * one line when that is 0. Commas and line breaks are added as needed.
 */
struct json_writer
{
   rjsonwriter_t *out;
   int indent;
   int depth;
   int empty;     /* nothing was written yet at this level */
   int named;     /* a name was written, and its value is next */
};

/* The text that a writer makes, for json_write_start() with json_buffer_write()
 * and this as 'user'. Starts out zeroed; 'text' is terminated, and has to be
 * freed. */
typedef struct json_buffer
{
   char *text;
   size_t length;
   size_t capacity;
} json_buffer_t;

int json_buffer_write(const void *buf, int len, void *user);

/* Returns 0 when out of memory. */
int json_write_start(struct json_writer *w, rjsonwriter_io_t io, void *user, int indent);
/* Returns 0 when anything went wrong since the start. */
int json_write_finish(struct json_writer *w);

void json_write_open(struct json_writer *w, char bracket);
void json_write_close(struct json_writer *w, char bracket);
void json_write_name(struct json_writer *w, const char *name, size_t len);
void json_write_string(struct json_writer *w, const char *text, size_t len);
void json_write_int(struct json_writer *w, int32_t number);
void json_write_bool(struct json_writer *w, int flag);
void json_write_null(struct json_writer *w);
/* Writes a value that was read, in this writer's layout. */
void json_write_value(struct json_writer *w, const rjson_span_t *value);

RETRO_END_DECLS

#endif
