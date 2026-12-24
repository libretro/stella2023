/* Test for the C units in src/common that read and write files:
 * json_text (settings), image_text (texts in images) and file_lend.
 *
 * Run from this directory; the sources are the same on every system:
 *
 *   L=../../libretro-common; S=../../src/common
 *   cc -DIMAGE_SUPPORT -DHAVE_THREADS -I$L/include -I$S -o text_test \
 *      text_test.c $S/json_text.c $S/image_text.c $S/file_lend.c \
 *      $(sed -n 's/^.libretro-common\/\(.*\)\.o.*$/\1.c/p' \
 *        $L/module.mk $L/formats/module.mk | sed "s#^#$L/#") -lm -lpthread
 *   ./text_test
 *
 * On Windows (MSYS2), leave out -lpthread. Add -DHAVE_MMAP anywhere else to
 * test mapped files.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <formats/image.h>
#include <formats/rpng.h>

#include "file_lend.h"
#include "json_text.h"
#include "image_text.h"

#define TEST_FILE "text_test.tmp"

static int failures;

static void check(int ok, const char *what)
{
   printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
   if (!ok)
      failures++;
}

/* ---- JSON ---- */

struct text
{
   char data[1024];
   size_t len;
};

static int text_add(const void *buf, int len, void *user)
{
   struct text *t = (struct text*)user;
   if (t->len + (size_t)len >= sizeof(t->data))
      return 0;
   memcpy(t->data + t->len, buf, (size_t)len);
   t->len         += (size_t)len;
   t->data[t->len] = '\0';
   return len;
}

/* Reads 'in' and writes it again, which has to give 'out' */
static int json_copy(const char *in, int indent, const char *out)
{
   struct text t;
   struct json_writer w;
   rjson_span_t value;

   t.len = 0;
   if (!json_read(in, strlen(in), &value) || !json_write_start(&w, text_add, &t, indent))
      return 0;
   json_write_value(&w, &value);
   return json_write_finish(&w) && !strcmp(t.data, out);
}

static int json_valid(const char *in)
{
   rjson_span_t value;
   return json_read(in, strlen(in), &value);
}

static int json_number(const char *in, int32_t want)
{
   rjson_span_t value;
   int32_t n = 0;
   return json_read(in, strlen(in), &value) && json_get_int(&value, &n) && n == want;
}

static void test_json(void)
{
   static const char doc[] =
      " { \"a\" : 1, \"list\":[ [ ], {}, \"x,]\\\"\", null ], \"a\":2, \"\\u0062\":true } ";
   char out[64];
   size_t len = 0;
   int count  = 0;
   int32_t n  = 0;
   bool flag  = false;
   struct json_walk walk;
   rjson_span_t root, name, value;

   check(json_copy("{\"a\":[],\"b\":{},\"c\":[1,{\"d\":\"e\"}]}", 2,
         "{\n  \"a\": [],\n  \"b\": {},\n  \"c\": [\n    1,\n    {\n      \"d\": \"e\"\n    }\n  ]\n}"),
         "indented output");
   check(json_copy(" [ 1 , { \"d\" : \"\\n\" } , false ] ", 0, "[1,{\"d\":\"\\n\"},false]"),
         "compact output");
   check(!json_valid("") && !json_valid("[1,]") && !json_valid("{\"a\":1") && !json_valid("[1] x")
         && !json_valid("12:4,0|13:5,64|"), "anything else is refused");
   check(json_number("-2147483648", -2147483647 - 1) && json_number("6.0", 6)
         && json_number("1e3", 1000) && !json_number("99999999999", 0)
         && !json_number("\"1\"", 1), "numbers");

   check(json_read(doc, sizeof(doc) - 1, &root), "document accepted");
   check(json_find(&root, "a", &value) && json_get_int(&value, &n) && n == 2,
         "the last of two members counts");
   check(json_find(&root, "b", &value) && json_get_bool(&value, &flag) && flag,
         "an escaped name is found");
   check(!json_find(&root, "li", &value) && !json_find(&root, "list2", &value),
         "only whole names match");
   check(json_find(&root, "list", &value) && value.type == RJSON_ARRAY, "array found");
   json_walk_start(&walk, &value);
   while (json_walk_next(&walk, &name, &value))
      if (++count == 3)
         check(json_get_string(&value, out, &len) && len == 4 && !strcmp(out, "x,]\""),
               "string with delimiters in it");
   check(count == 4, "every entry is visited once");

   check(json_read("[\"a\xe9\"]", 6, &root), "a name that isn't UTF-8 is accepted");
   json_walk_start(&walk, &root);
   check(json_walk_next(&walk, NULL, &value) && json_get_string(&value, out, &len)
         && len == 2 && !memcmp(out, "a\xe9", 2), "and comes back unchanged");
}

/* ---- PNG and files ---- */

struct texts
{
   char data[512];
};

static void text_found(void *user, const char *key, const char *text, size_t len)
{
   struct texts *t = (struct texts*)user;
   size_t used     = strlen(t->data);
   if (used + strlen(key) + len + 3 < sizeof(t->data))
   {
      strcat(t->data, key);
      strcat(t->data, "=");
      strncat(t->data, text, len);
      strcat(t->data, ";");
   }
}

static void test_png(void)
{
   uint32_t pixels[6 * 4];
   struct texts found;
   struct file_lend file;
   intfstream_t *out;
   uint8_t *copy;
   size_t i;
   int ok;

   for (i = 0; i < sizeof(pixels) / sizeof(pixels[0]); i++)
      pixels[i] = (uint32_t)i * 0x070b0d;

   out = file_create(TEST_FILE);
   check(out != NULL, "file created");
   if (!out)
      return;
   /* The last two columns aren't part of the image */
   ok = rpng_save_image_stream_fmt((const uint8_t*)pixels, out, 4, 4,
         6 * sizeof(uint32_t), RPNG_PIXFMT_XRGB8888, NULL);
   ok = ok && png_text_begin(out)
      && png_text_append(out, "Title", "Snapshot", 8)
      && png_text_append(out, "Empty", "", 0)
      && !png_text_append(out, "", "x", 1)
      && png_text_end(out);
   ok = intfstream_close(out) == 0 && ok;
   free(out);
   check(ok, "image with texts written");

   found.data[0] = '\0';
   check(file_lend_open(&file, TEST_FILE) && file.size > 100, "file lent");
   png_text_read(file.data, file.size, text_found, &found);
   check(!strcmp(found.data, "Title=Snapshot;Empty=;"), "texts read back");
   check(!memcmp(file.data + file.size - 8, "IEND", 4), "the image still ends properly");

   {
      rpng_t *png = rpng_alloc();
      uint32_t image[5 * 4];
      void *data  = NULL;
      unsigned w = 0, h = 0;
      int res = IMAGE_PROCESS_ERROR;
      memset(image, 0, sizeof(image));
      rpng_set_buf_ptr(png, (void*)file.data, file.size);
      rpng_start(png);
      while (rpng_iterate_image(png));
      if (rpng_set_output(png, image, 5))
         do
            res = rpng_process_image(png, &data, file.size, &w, &h, false);
         while (res == IMAGE_PROCESS_NEXT);
      rpng_free(png);
      ok = res == IMAGE_PROCESS_END && w == 4 && h == 4;
      for (i = 0; i < 4 * 4; i++)
         if (image[i / 4 * 5 + i % 4] != (pixels[i / 4 * 6 + i % 4] | 0xff000000u))
            ok = 0;
      for (i = 0; i < 4; i++)
         if (image[i * 5 + 4])
            ok = 0;
      check(ok, "decoded into rows of another length");
   }

   /* Every shorter file, in a block of just that size */
   for (i = 0; i < file.size; i++)
   {
      copy = (uint8_t*)malloc(i ? i : 1);
      memcpy(copy, file.data, i);
      png_text_read(copy, i, text_found, &found);
      free(copy);
   }
   file_lend_close(&file);
   check(!file.data && !file.size, "file returned");

   out = file_create(TEST_FILE);
   intfstream_close(out);
   free(out);
   ok = file_lend_open(&file, TEST_FILE);
   check(ok && !file.size, "empty file lent");
   file_lend_close(&file);
   remove(TEST_FILE);
   check(!file_lend_open(&file, TEST_FILE), "missing file refused");
   file_lend_close(&file);
}

static void test_jpeg(void)
{
   /* Little-endian: a maker first, then the description, after another APP */
   static const uint8_t intel[] = {
      0xff, 0xd8, 0xff, 0xe0, 0, 4, 1, 2, 0xff, 0xe1, 0, 57,
      'E', 'x', 'i', 'f', 0, 0, 'I', 'I', 42, 0, 8, 0, 0, 0, 2, 0,
      0x0f, 0x01, 2, 0, 2, 0, 0, 0, 'M', 0, 0, 0,
      0x0e, 0x01, 2, 0, 11, 0, 0, 0, 38, 0, 0, 0, 0, 0, 0, 0,
      'A', ' ', 'l', 'a', 'b', 'e', 'l', ' ', ' ', 0, 'x', 0xff, 0xd9 };
   /* Big-endian, and short enough to be in the entry itself */
   static const uint8_t motorola[] = {
      0xff, 0xd8, 0xff, 0xe1, 0, 34,
      'E', 'x', 'i', 'f', 0, 0, 'M', 'M', 0, 42, 0, 0, 0, 8, 0, 1,
      0x01, 0x0e, 0, 2, 0, 0, 0, 3, 'A', 'b', 0, 0, 0, 0, 0, 0,
      0xff, 0xd9 };
   size_t len = 0;
   size_t i;
   int found  = 0;
   const char *text = jpeg_text_description(intel, sizeof(intel), &len);

   check(text && len == 7 && !memcmp(text, "A label", 7), "image description");
   text = jpeg_text_description(motorola, sizeof(motorola), &len);
   check(text && len == 2 && !memcmp(text, "Ab", 2), "short image description");

   for (i = 0; i < sizeof(intel) - 2; i++)
   {
      uint8_t *copy = (uint8_t*)malloc(i ? i : 1);
      memcpy(copy, intel, i);
      if (jpeg_text_description(copy, i, &len))
         found++;
      free(copy);
   }
   check(!found, "incomplete descriptions are left out");
}

int main(void)
{
   test_json();
   test_jpeg();
   test_png();
   printf("%d failure(s)\n", failures);
   return failures != 0;
}
