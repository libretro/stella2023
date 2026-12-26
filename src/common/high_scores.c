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

/*
 The property, of which all are optional but for the addresses of the score:
   score_digits, score_trailing_zeroes
   score_bcd, score_inverted
   score_addresses            from high to low
   variations_count, variations_address
   variations_bcd, variations_zero_based
   special_label, special_address
   special_bcd, special_zero_based
   notes

 TODO:
 - variation bits (Centipede)
 - score swaps (Asteroids)
 - special: one optional and named value extra per game (round, level...)
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "json_text.h"
#include "machine.h"
#include "system.h"
#include "high_scores.h"

#define HEADER "06050000highscores"

#define MAX_TRAILING_ZEROES 3
#define DEFAULT_DIGITS      4

/* ---------------------------------------------------------------------- */
/* The property                                                           */
/* ---------------------------------------------------------------------- */

static void read_limited(const rjson_span_t *value, uint32_t *number, uint32_t max)
{
   int32_t n;

   if (json_get_int(value, &n))
      *number = (uint32_t)n < max ? (uint32_t)n : max;
}

static void read_address(const rjson_span_t *value, uint16_t *address)
{
   char text[16];
   size_t length;

   if (value->type == RJSON_STRING && value->length < sizeof(text)
         && json_get_string(value, text, &length))
   {
      text[length] = '\0';
      *address     = (uint16_t)strtoul(text, NULL, 16);
   }
}

/* To the memory at 'end', which has room for all of them */
static void read_text(const rjson_span_t *value, const char **text, char **end)
{
   size_t length;

   if (*end && value->type == RJSON_STRING && json_get_string(value, *end, &length))
   {
      *text          = *end;
      (*end)[length] = '\0';
      *end          += length + 1;
   }
}

bool high_score_props_read(high_score_props_t *props, const char *text)
{
   size_t length      = strlen(text);
   bool has_addresses = false;
   struct json_walk members;
   rjson_span_t root, key, value;
   char *end;

   memset(props, 0, sizeof(*props));
   props->num_variations   = 1;
   props->digits           = DEFAULT_DIGITS;
   props->is_bcd           = true;
   props->is_variation_bcd = true;
   props->is_special_bcd   = true;
   props->special          = "";
   props->notes            = "";

   if (!length || !json_read(text, length, &root) || root.type != RJSON_OBJECT)
      return false;
   /* A text is never longer than the JSON with its quotes. */
   end = props->memory = (char*)malloc(length);

   json_walk_start(&members, &root);
   while (json_walk_next(&members, &key, &value))
   {
      if (json_equal(&key, "variations_count"))
         read_limited(&value, &props->num_variations, HIGH_SCORE_MAX_VARIATIONS);
      else if (json_equal(&key, "variations_address"))
         read_address(&value, &props->variation_address);
      else if (json_equal(&key, "variations_bcd"))
         json_get_bool(&value, &props->is_variation_bcd);
      else if (json_equal(&key, "variations_zero_based"))
         json_get_bool(&value, &props->is_variation_zero_based);
      else if (json_equal(&key, "score_digits"))
         read_limited(&value, &props->digits, HIGH_SCORE_MAX_DIGITS);
      else if (json_equal(&key, "score_trailing_zeroes"))
         read_limited(&value, &props->trailing_zeroes, MAX_TRAILING_ZEROES);
      else if (json_equal(&key, "score_bcd"))
         json_get_bool(&value, &props->is_bcd);
      else if (json_equal(&key, "score_inverted"))
         json_get_bool(&value, &props->is_inverted);
      else if (json_equal(&key, "special_label"))
         read_text(&value, &props->special, &end);
      else if (json_equal(&key, "special_address"))
         read_address(&value, &props->special_address);
      else if (json_equal(&key, "special_bcd"))
         json_get_bool(&value, &props->is_special_bcd);
      else if (json_equal(&key, "special_zero_based"))
         json_get_bool(&value, &props->is_special_zero_based);
      else if (json_equal(&key, "notes"))
         read_text(&value, &props->notes, &end);
      else if (json_equal(&key, "score_addresses"))
      {
         struct json_walk addresses;
         rjson_span_t address;
         int i;

         has_addresses = true;
         json_walk_start(&addresses, &value);
         for (i = 0; i < HIGH_SCORE_MAX_ADDRESSES
               && json_walk_next(&addresses, NULL, &address); i++)
            read_address(&address, &props->addresses[i]);
      }
   }
   return has_addresses;
}

void high_score_props_free(high_score_props_t *props)
{
   free(props->memory);
   props->memory  = NULL;
   props->special = "";
   props->notes   = "";
}

static uint32_t num_addresses(const high_score_props_t *props)
{
   uint32_t count = high_score_num_addresses(props->digits, props->trailing_zeroes);

   return count < HIGH_SCORE_MAX_ADDRESSES ? count : HIGH_SCORE_MAX_ADDRESSES;
}

static void write_name(struct json_writer *out, const char *name)
{
   json_write_name(out, name, strlen(name));
}

static void write_text(struct json_writer *out, const char *text)
{
   json_write_string(out, text, strlen(text));
}

static void write_address(struct json_writer *out, uint16_t address)
{
   char text[8];

   sprintf(text, address < 0x100 ? "0x%02x" : "0x%04x", (unsigned)address);
   write_text(out, text);
}

static void write_int(struct json_writer *out, const char *name, int32_t value)
{
   write_name(out, name);
   json_write_int(out, value);
}

static void write_bool(struct json_writer *out, const char *name, bool value, bool default_value)
{
   if (value == default_value)
      return;
   write_name(out, name);
   json_write_bool(out, value);
}

/* The text, or NULL if anything went wrong */
static char *finish(struct json_writer *out, json_buffer_t *text)
{
   if (json_write_finish(out))
      return text->text;
   free(text->text);
   return NULL;
}

char *high_score_props_write(const high_score_props_t *props)
{
   uint32_t count = num_addresses(props);
   json_buffer_t text;
   struct json_writer out;
   uint32_t i;

   memset(&text, 0, sizeof(text));
   if (!json_write_start(&out, json_buffer_write, &text, 0))
      return NULL;

   /* The names are kept in alphabetical order. */
   json_write_open(&out, '{');
   if (*props->notes)
   {
      write_name(&out, "notes");
      write_text(&out, props->notes);
   }
   write_name(&out, "score_addresses");
   json_write_open(&out, '[');
   for (i = 0; i < count; i++)
      write_address(&out, props->addresses[i]);
   json_write_close(&out, ']');
   write_bool(&out, "score_bcd", props->is_bcd, true);
   if (props->digits != DEFAULT_DIGITS)
      write_int(&out, "score_digits", (int32_t)props->digits);
   write_bool(&out, "score_inverted", props->is_inverted, false);
   if (props->trailing_zeroes)
      write_int(&out, "score_trailing_zeroes", (int32_t)props->trailing_zeroes);
   if (*props->special)
   {
      write_name(&out, "special_address");
      write_address(&out, props->special_address);
   }
   write_bool(&out, "special_bcd", props->is_special_bcd, true);
   if (*props->special)
   {
      write_name(&out, "special_label");
      write_text(&out, props->special);
   }
   write_bool(&out, "special_zero_based", props->is_special_zero_based, false);
   if (props->num_variations != 1)
   {
      write_name(&out, "variations_address");
      write_address(&out, props->variation_address);
   }
   write_bool(&out, "variations_bcd", props->is_variation_bcd, true);
   write_int(&out, "variations_count", props->num_variations < HIGH_SCORE_MAX_VARIATIONS
         ? (int32_t)props->num_variations : HIGH_SCORE_MAX_VARIATIONS);
   write_bool(&out, "variations_zero_based", props->is_variation_zero_based, false);
   json_write_close(&out, '}');
   return finish(&out, &text);
}

void high_score_props_md5(const high_score_props_t *props, char text[MD5_TEXT_SIZE])
{
   uint32_t count = num_addresses(props);
   char all[128];
   char *end = all;
   uint32_t i;

   /* This must never change, or all scores that were saved are invalid. So the
      addresses have a sign, and the special value is there twice. */
   end += sprintf(end, "%u%u%d%d", (unsigned)props->variation_address,
         (unsigned)props->num_variations, props->is_variation_bcd ? 1 : 0,
         props->is_variation_zero_based ? 1 : 0);
   for (i = 0; i < count; i++)
      end += sprintf(end, "%d", (int)(int16_t)props->addresses[i]);
   end += sprintf(end, "%u%u%d%d", (unsigned)props->digits, (unsigned)props->trailing_zeroes,
         props->is_bcd ? 1 : 0, props->is_inverted ? 1 : 0);
   for (i = 0; i < 2; i++)
      end += sprintf(end, "%u%d%d", (unsigned)props->special_address,
            props->is_special_bcd ? 1 : 0, props->is_special_zero_based ? 1 : 0);
   md5_text((const uint8_t*)all, (size_t)(end - all), text);
}

/* ---------------------------------------------------------------------- */
/* What the game has                                                      */
/* ---------------------------------------------------------------------- */

int high_score_peek(const console_t *console, uint16_t address)
{
   const cartridge_t *cart;
   const uint8_t *ram = NULL;
   size_t size        = 0;

   if (!console)
      return HIGH_SCORE_NO_VALUE;
   cart = console->config.cart;
   if (address >= 0x100 && cart->ops->ram)
      ram = cart->ops->ram(cart, &size);
   if (ram && size)
      return address < size ? ram[address] : 0;
   return system_peek(&console->machine->system, address, SYSTEM_ACCESS_NONE);
}

static int from_bcd(int value)
{
   if ((value & 0xf0) >= 0xa0 || (value & 0x0f) >= 0x0a)
      return HIGH_SCORE_NO_VALUE;
   return ((value & 0xf0) >> 4) * 10 + (value & 0x0f);
}

int32_t high_score_now(const console_t *console, const high_score_props_t *props)
{
   uint32_t count = num_addresses(props);
   uint32_t total = 0;
   uint32_t i;

   if (!console)
      return HIGH_SCORE_NO_VALUE;
   for (i = 0; i < count; i++)
   {
      int part = high_score_peek(console, props->addresses[i]);

      if (props->is_bcd && (part = from_bcd(part)) == HIGH_SCORE_NO_VALUE)
         return HIGH_SCORE_NO_VALUE;
      total = total * (props->is_bcd ? 100 : 256) + (uint32_t)part;
   }
   for (i = 0; i < props->trailing_zeroes; i++)
      total *= 10;
   return (int32_t)total;
}

int high_score_convert(int value, unsigned max, bool is_bcd, bool is_zero_based)
{
   unsigned bits = 0;

   if (is_zero_based && max)
      max--;

   /* Other bits may have another meaning. */
   if (is_bcd)
   {
      /* 4 for each digit, but fewer for the first one if that is small: 10 to the
         power of bits / 4 has to reach it. */
      double wanted = (double)max * max * max * max;
      double reach  = 1;

      for (; reach < wanted; reach *= 10)
         bits++;
   }
   else
      while (bits < 16 && (1U << bits) < max)
         bits++;
   if (bits < 16)
      value %= 1 << bits;

   if (is_bcd && (value = from_bcd(value)) == HIGH_SCORE_NO_VALUE)
      return 0;
   return value + (is_zero_based ? 1 : 0);
}

int high_score_variation(const console_t *console, const high_score_props_t *props)
{
   if (!props->variation_address)
      return props->num_variations == 1 ? 1 : HIGH_SCORE_NO_VALUE;
   if (!console)
      return 1;
   return high_score_convert(high_score_peek(console, props->variation_address),
         props->num_variations, props->is_variation_bcd, props->is_variation_zero_based);
}

int high_score_special(const console_t *console, const high_score_props_t *props)
{
   int value;

   if (!console || !props->special_address)
      return HIGH_SCORE_NO_VALUE;
   value = high_score_peek(console, props->special_address);
   if (props->is_special_bcd)
      value = from_bcd(value);
   return value + (props->is_special_zero_based ? 1 : 0);
}

void high_score_format(const high_score_props_t *props, int32_t score, int width,
      char text[HIGH_SCORE_TEXT_SIZE])
{
   int digits = (int)props->digits;

   text[0] = '\0';
   if (score <= 0)
      return;
   if (props->is_bcd)
      sprintf(text, "%*ld", width > digits ? width : digits, (long)score);
   else
      sprintf(text, "%*s%0*lx", width > digits ? width - digits : 0, "", digits,
            (unsigned long)score);
}

/* ---------------------------------------------------------------------- */
/* The scores                                                             */
/* ---------------------------------------------------------------------- */

/* So that nobody can cheat too easily */
static bool checksum(const high_scores_t *scores, const char *md5, int variation,
      const char *props_md5, char text[MD5_TEXT_SIZE])
{
   char *all = (char*)malloc(sizeof(HEADER) + strlen(md5) + MD5_TEXT_SIZE + 16
         + HIGH_SCORE_RANKS * (sizeof(high_score_t) + 32));
   char *end = all;
   int i;

   if (!all)
      return false;
   end += sprintf(end, "%s%s%s%d", HEADER, md5, props_md5, variation);
   for (i = 0; i < HIGH_SCORE_RANKS && scores->ranks[i].score; i++)
   {
      const high_score_t *rank = &scores->ranks[i];

      end += sprintf(end, "%ld%ld%s%s", (long)rank->score, (long)rank->special, rank->name,
            rank->date);
   }
   md5_text((const uint8_t*)all, (size_t)(end - all), text);
   free(all);
   return true;
}

/* The member may be missing, but not be anything else, or too long. */
static bool get_text(const rjson_span_t *object, const char *name, char *text, size_t size)
{
   rjson_span_t value;
   size_t length;

   if (!json_find(object, name, &value))
      return true;
   if (value.type != RJSON_STRING || value.length >= size
         || !json_get_string(&value, text, &length))
      return false;
   text[length] = '\0';
   return true;
}

static bool get_int(const rjson_span_t *object, const char *name, int32_t *number)
{
   rjson_span_t value;

   return !json_find(object, name, &value) || json_get_int(&value, number);
}

static bool has_text(const rjson_span_t *object, const char *name, const char *text)
{
   rjson_span_t value;

   return json_find(object, name, &value) && json_equal(&value, text);
}

static bool read_scores(high_scores_t *scores, const rjson_span_t *data, int variation)
{
   int32_t of_variation = 0;
   struct json_walk ranks;
   rjson_span_t value;
   int i;

   if (!get_int(data, "variation", &of_variation) || of_variation != variation
         || !json_find(data, "scores", &value))
      return false;
   json_walk_start(&ranks, &value);
   for (i = 0; i < HIGH_SCORE_RANKS && json_walk_next(&ranks, NULL, &value); i++)
   {
      high_score_t *rank = &scores->ranks[i];

      if (!get_int(&value, "score", &rank->score) || !get_int(&value, "special", &rank->special)
            || !get_text(&value, "name", rank->name, sizeof(rank->name))
            || !get_text(&value, "date", rank->date, sizeof(rank->date)))
         return false;
   }
   return true;
}

enum high_scores_status high_scores_load(high_scores_t *scores, const store_t *store,
      const char *md5, int variation, const high_score_props_t *props)
{
   enum high_scores_status status = HIGH_SCORES_INVALID;
   char *text = store ? store->load_scores(store->data, md5, variation) : NULL;
   rjson_span_t root, data;

   memset(scores, 0, sizeof(*scores));
   if (!text)
      return HIGH_SCORES_OK;

   /* The version is first, as nothing else may be as expected with another one. */
   if (json_read(text, strlen(text), &root))
   {
      if (!has_text(&root, "version", HEADER))
         status = HIGH_SCORES_INCOMPATIBLE;
      else if (json_find(&root, "data", &data) && read_scores(scores, &data, variation)
            && has_text(&root, "md5", md5))
      {
         char props_md5[MD5_TEXT_SIZE];
         char sum[MD5_TEXT_SIZE];

         high_score_props_md5(props, props_md5);
         if (has_text(&root, "propcheck", props_md5)
               && checksum(scores, md5, variation, props_md5, sum)
               && has_text(&root, "checksum", sum))
            status = HIGH_SCORES_OK;
      }
   }
   free(text);
   if (status != HIGH_SCORES_OK)
      memset(scores, 0, sizeof(*scores));
   return status;
}

static void write_member(struct json_writer *out, const char *name, const char *text)
{
   write_name(out, name);
   write_text(out, text);
}

void high_scores_save(const high_scores_t *scores, const store_t *store, const char *md5,
      int variation, const high_score_props_t *props)
{
   char props_md5[MD5_TEXT_SIZE];
   char sum[MD5_TEXT_SIZE];
   struct json_writer out;
   json_buffer_t buffer;
   char *text;
   int i;

   memset(&buffer, 0, sizeof(buffer));
   high_score_props_md5(props, props_md5);
   if (!store || !checksum(scores, md5, variation, props_md5, sum)
         || !json_write_start(&out, json_buffer_write, &buffer, 2))
      return;

   /* The names are kept in alphabetical order. */
   json_write_open(&out, '{');
   write_member(&out, "checksum", sum);
   write_name(&out, "data");
   json_write_open(&out, '{');
   write_name(&out, "scores");
   json_write_open(&out, '[');
   for (i = 0; i < HIGH_SCORE_RANKS && scores->ranks[i].score; i++)
   {
      const high_score_t *rank = &scores->ranks[i];

      json_write_open(&out, '{');
      write_member(&out, "date", rank->date);
      write_member(&out, "name", rank->name);
      write_int(&out, "score", rank->score);
      write_int(&out, "special", rank->special);
      json_write_close(&out, '}');
   }
   json_write_close(&out, ']');
   write_int(&out, "variation", variation);
   json_write_close(&out, '}');
   write_member(&out, "md5", md5);
   write_member(&out, "propcheck", props_md5);
   write_member(&out, "version", HEADER);
   json_write_close(&out, '}');

   if ((text = finish(&out, &buffer)))
      store->save_scores(store->data, md5, variation, text);
   free(text);
}

void high_scores_insert(high_scores_t *scores, int rank)
{
   memmove(&scores->ranks[rank + 1], &scores->ranks[rank],
         (size_t)(HIGH_SCORE_RANKS - 1 - rank) * sizeof(high_score_t));
   memset(&scores->ranks[rank], 0, sizeof(high_score_t));
}

void high_scores_remove(high_scores_t *scores, int rank)
{
   memmove(&scores->ranks[rank], &scores->ranks[rank + 1],
         (size_t)(HIGH_SCORE_RANKS - 1 - rank) * sizeof(high_score_t));
   memset(&scores->ranks[HIGH_SCORE_RANKS - 1], 0, sizeof(high_score_t));
}

int high_scores_find_rank(const high_scores_t *scores, int32_t score, int32_t special,
      bool is_inverted)
{
   int i;

   for (i = 0; i < HIGH_SCORE_RANKS; i++)
   {
      const high_score_t *rank = &scores->ranks[i];

      if (!rank->score || (is_inverted ? score < rank->score : score > rank->score)
            || (score == rank->score && special > rank->special))
         return i;
   }
   return -1;
}
