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

#include <string/rstrtod.h>

#include "json_text.h"

static int json_is_space(char c)
{
   return c == ' ' || c == '\t' || c == '\n' || c == '\r';
}

int json_read(const char *text, size_t len, rjson_span_t *value)
{
   size_t used;

   if (!len)
      return 0;
   if (!rjson_read_span(text, len, value, NULL, NULL))
   {
      /* It may only be a file name that isn't UTF-8 */
      return rjson_parse_quick(text, len, NULL,
               RJSON_OPTION_IGNORE_INVALID_ENCODING,
               NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL)
         && rjson_read_span_validated(text, len, value, NULL, NULL);
   }
   for (used = (size_t)(value->data - text) + value->length; used < len; used++)
      if (!json_is_space(text[used]))
         return 0;
   return 1;
}

void json_walk_start(struct json_walk *walk, const rjson_span_t *value)
{
   walk->named = value->type == RJSON_OBJECT;
   walk->pos   = value->data;
   walk->end   = value->data;
   if (value->type == RJSON_OBJECT || value->type == RJSON_ARRAY)
   {
      walk->pos++;
      walk->end += value->length - 1;
   }
}

int json_walk_next(struct json_walk *walk, rjson_span_t *name, rjson_span_t *value)
{
   rjson_span_t skipped;

   /* The text was accepted before, so it's only separators in between */
   while (walk->pos < walk->end && (json_is_space(*walk->pos) || *walk->pos == ','))
      walk->pos++;
   if (walk->pos >= walk->end)
      return 0;

   if (walk->named)
   {
      if (!name)
         name = &skipped;
      if (!rjson_read_span_validated(walk->pos, (size_t)(walk->end - walk->pos),
            name, NULL, NULL))
         return 0;
      walk->pos = name->data + name->length;
      while (walk->pos < walk->end && (json_is_space(*walk->pos) || *walk->pos == ':'))
         walk->pos++;
   }
   if (!rjson_read_span_validated(walk->pos, (size_t)(walk->end - walk->pos),
         value, NULL, NULL))
      return 0;
   walk->pos = value->data + value->length;
   return 1;
}

int json_equal(const rjson_span_t *value, const char *text)
{
   size_t len;

   if (value->type != RJSON_STRING)
      return 0;
   len = value->length - 2;
   if (!strncmp(value->data + 1, text, len) && !text[len])
      return 1;
   /* Escapes are rare, and only have to be looked at when there are any */
   return memchr(value->data, '\\', value->length) != NULL
      && rjson_string_equal(value->data, value->length, text);
}

int json_find(const rjson_span_t *object, const char *name, rjson_span_t *value)
{
   struct json_walk walk;
   rjson_span_t key;
   rjson_span_t member;
   int found = 0;

   if (object->type != RJSON_OBJECT)
      return 0;
   json_walk_start(&walk, object);
   while (json_walk_next(&walk, &key, &member))
   {
      if (json_equal(&key, name))
      {
         /* The last one counts, if there are more */
         *value = member;
         found  = 1;
      }
   }
   return found;
}

int json_get_int(const rjson_span_t *value, int32_t *number)
{
   const char *p   = value->data;
   const char *end = p + value->length;
   int negative    = 0;
   int64_t n       = 0;

   if (value->type != RJSON_NUMBER)
      return 0;
   if (p < end && *p == '-')
   {
      negative = 1;
      p++;
   }
   for (; p < end && *p >= '0' && *p <= '9'; p++)
   {
      n = n * 10 + (*p - '0');
      if (n > (int64_t)0xffffffff)
         return 0;
   }
   if (p < end)
   {
      /* A fraction or an exponent */
      size_t used;
      double d = rstrtod_len(value->data, value->length, &used);
      if (!(d > -2147483649.0 && d < 4294967296.0))
         return 0;
      *number = (int32_t)(uint32_t)(int64_t)d;
      return 1;
   }
   *number = (int32_t)(uint32_t)(negative ? -n : n);
   return 1;
}

int json_get_bool(const rjson_span_t *value, bool *flag)
{
   if (value->type != RJSON_TRUE && value->type != RJSON_FALSE)
      return 0;
   *flag = value->type == RJSON_TRUE;
   return 1;
}

int json_get_string(const rjson_span_t *value, char *out, size_t *len)
{
   rjson_t *json;
   int ok = 0;

   if (value->type != RJSON_STRING)
      return 0;
   if (rjson_decode_string(value->data, value->length, out, value->length, len))
      return 1;

   /* Not UTF-8; see json_read() */
   if (!(json = rjson_open_buffer(value->data, value->length)))
      return 0;
   rjson_set_options(json, RJSON_OPTION_IGNORE_INVALID_ENCODING);
   if (rjson_next(json) == RJSON_STRING)
   {
      const char *text = rjson_get_string(json, len);
      if (*len < value->length)
      {
         memcpy(out, text, *len);
         out[*len] = '\0';
         ok        = 1;
      }
   }
   rjson_free(json);
   return ok;
}

/* Leaves room for the terminator */
int json_buffer_write(const void *buf, int len, void *user)
{
   json_buffer_t *buffer = (json_buffer_t*)user;

   if (buffer->length + len >= buffer->capacity)
   {
      const size_t capacity = (buffer->length + len) * 2 + 256;
      char *text            = (char*)realloc(buffer->text, capacity);

      if (!text)
         return 0;
      buffer->text     = text;
      buffer->capacity = capacity;
   }
   memcpy(buffer->text + buffer->length, buf, len);
   buffer->length              += len;
   buffer->text[buffer->length] = '\0';
   return len;
}

int json_write_start(struct json_writer *w, rjsonwriter_io_t io, void *user, int indent)
{
   w->out    = rjsonwriter_open_user(io, user);
   w->indent = indent;
   w->depth  = 0;
   w->empty  = 1;
   w->named  = 0;
   return w->out != NULL;
}

int json_write_finish(struct json_writer *w)
{
   int ok = w->out && rjsonwriter_free(w->out);
   w->out = NULL;
   return ok;
}

static void json_write_break(struct json_writer *w)
{
   if (w->indent)
   {
      rjsonwriter_raw(w->out, "\n", 1);
      rjsonwriter_add_spaces(w->out, w->depth * w->indent);
   }
}

/* What goes before a value, or before the name it has */
static void json_write_next(struct json_writer *w)
{
   if (w->named)
      w->named = 0;
   else if (w->depth)
   {
      if (!w->empty)
         rjsonwriter_raw(w->out, ",", 1);
      json_write_break(w);
   }
   w->empty = 0;
}

void json_write_open(struct json_writer *w, char bracket)
{
   json_write_next(w);
   rjsonwriter_raw(w->out, &bracket, 1);
   w->depth++;
   w->empty = 1;
}

void json_write_close(struct json_writer *w, char bracket)
{
   w->depth--;
   if (!w->empty)
      json_write_break(w);
   rjsonwriter_raw(w->out, &bracket, 1);
   w->empty = 0;
}

void json_write_name(struct json_writer *w, const char *name, size_t len)
{
   json_write_next(w);
   rjsonwriter_add_string_len(w->out, name, (int)len);
   if (w->indent)
      rjsonwriter_raw(w->out, ": ", 2);
   else
      rjsonwriter_raw(w->out, ":", 1);
   w->named = 1;
}

void json_write_string(struct json_writer *w, const char *text, size_t len)
{
   json_write_next(w);
   rjsonwriter_add_string_len(w->out, text, (int)len);
}

static void json_write_plain(struct json_writer *w, const char *text, size_t len)
{
   json_write_next(w);
   rjsonwriter_raw(w->out, text, (int)len);
}

void json_write_int(struct json_writer *w, int32_t number)
{
   char buf[12];
   char *end  = buf + sizeof(buf);
   char *p    = end;
   uint32_t n = number < 0 ? 0 - (uint32_t)number : (uint32_t)number;

   do
   {
      *--p = (char)('0' + n % 10);
      n   /= 10;
   } while (n);
   if (number < 0)
      *--p = '-';
   json_write_plain(w, p, (size_t)(end - p));
}

void json_write_bool(struct json_writer *w, int flag)
{
   if (flag)
      json_write_plain(w, "true", 4);
   else
      json_write_plain(w, "false", 5);
}

void json_write_null(struct json_writer *w)
{
   json_write_plain(w, "null", 4);
}

void json_write_value(struct json_writer *w, const rjson_span_t *value)
{
   struct json_walk walk;
   rjson_span_t name;
   rjson_span_t child;
   int object = value->type == RJSON_OBJECT;

   if (!object && value->type != RJSON_ARRAY)
   {
      json_write_plain(w, value->data, value->length);
      return;
   }

   /* No deeper than the nesting rjson accepts */
   json_write_open(w, object ? '{' : '[');
   json_walk_start(&walk, value);
   while (json_walk_next(&walk, &name, &child))
   {
      if (object)
      {
         json_write_plain(w, name.data, name.length);
         rjsonwriter_raw(w->out, ": ", w->indent ? 2 : 1);
         w->named = 1;
      }
      json_write_value(w, &child);
   }
   json_write_close(w, object ? '}' : ']');
}
