/* Checks of src/emucore/serializer.c.
 *
 * Build and run, from the top directory:
 *   cc -std=c89 -Ilibretro-common/include -Isrc/emucore \
 *      -o serializer_test test/libretro/serializer_test.c src/emucore/serializer.c
 *   ./serializer_test
 */

#include <stdio.h>
#include <string.h>

#include "serializer.h"

#define TEST_FILE "serializer_test.tmp"

static int failures;

static void check(int ok, const char *what)
{
   printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
   if (!ok)
      failures++;
}

static void put_values(serializer_t *s)
{
   static const uint8_t bytes[3]   = { 1, 2, 3 };
   static const uint16_t shorts[2] = { 0x1234, 0xfedc };
   static const uint32_t ints[2]   = { 0x12345678UL, 0xfedcba98UL };

   serializer_put_string(s, "header", 6);
   serializer_put_byte(s, 0xa5);
   serializer_put_short(s, 0xbeef);
   serializer_put_int(s, 0xdeadbeefUL);
   serializer_put_long(s, ((uint64_t)0x01234567UL << 32) | 0x89abcdefUL);
   serializer_put_double(s, 0.5);
   serializer_put_bool(s, true);
   serializer_put_bool(s, false);
   serializer_put_byte_array(s, bytes, 3);
   serializer_put_short_array(s, shorts, 2);
   serializer_put_int_array(s, ints, 2);
}

static int get_values(serializer_t *s)
{
   char text[16];
   uint8_t bytes[3];
   uint16_t shorts[2];
   uint32_t ints[2];
   int ok;

   ok = serializer_get_string(s, text, sizeof(text)) == 6 && !strcmp(text, "header");
   ok = ok && serializer_peek_byte(s) == 0xa5;
   ok = ok && serializer_get_byte(s) == 0xa5;
   ok = ok && serializer_get_short(s) == 0xbeef;
   ok = ok && serializer_get_int(s) == 0xdeadbeefUL;
   ok = ok && serializer_get_long(s) == (((uint64_t)0x01234567UL << 32) | 0x89abcdefUL);
   ok = ok && serializer_get_double(s) == 0.5;
   ok = ok && serializer_get_bool(s) && !serializer_get_bool(s);
   serializer_get_byte_array(s, bytes, 3);
   serializer_get_short_array(s, shorts, 2);
   serializer_get_int_array(s, ints, 2);
   return ok && bytes[2] == 3 && shorts[1] == 0xfedc && ints[1] == 0xfedcba98UL
      && serializer_ok(s);
}

int main(void)
{
   static uint8_t big[5000];
   serializer_t s, t;
   uint8_t room[64];
   size_t size;
   char text[4];
   FILE *f;

   /* Memory of its own: reading and writing each have their place */
   serializer_init(&s);
   put_values(&s);
   size = serializer_size(&s);
   check(serializer_ok(&s) && size == 50, "values are written with their sizes");
   check(get_values(&s), "and read back without a rewind");
   check(serializer_get_byte(&s) == 0 && !serializer_ok(&s), "reading past the end fails with a zero");
   serializer_rewind(&s);
   check(serializer_ok(&s) && get_values(&s), "a rewind starts afresh");

   /* Lent memory */
   serializer_init_write(&t, NULL, 0);
   put_values(&t);
   check(serializer_ok(&t) && serializer_size(&t) == size, "writing to nothing counts the bytes");
   serializer_init_write(&t, room, size);
   put_values(&t);
   check(serializer_ok(&t) && !memcmp(room, serializer_data(&s), size), "lent memory gets the same bytes");
   serializer_init_write(&t, room, size - 1);
   put_values(&t);
   check(!serializer_ok(&t), "too little room fails");
   serializer_init_read(&t, room, size);
   check(get_values(&t), "lent memory is read");
   serializer_init_read(&t, room, size - 1);
   check(!get_values(&t), "an incomplete one fails");
   serializer_init_read(&t, room, size);
   check(serializer_get_string(&t, text, sizeof(text)) == 0 && !text[0] && !serializer_ok(&t),
         "a string that doesn't fit fails");
   memset(big, 0x3c, sizeof(big));
   serializer_put_byte_array(&s, big, sizeof(big));  /* from the start again */
   check(serializer_ok(&s) && serializer_size(&s) == sizeof(big)
         && !memcmp(big, serializer_data(&s), sizeof(big)), "the memory grows as needed");
   serializer_free(&s);
   check(!serializer_is_open(&s) && !serializer_ok(&s), "a freed one is closed");

   /* Files */
   remove(TEST_FILE);
   check(!serializer_open(&s, TEST_FILE, SERIALIZER_READ_ONLY) && !serializer_is_open(&s),
         "a missing file is not opened for reading");
   check(serializer_open(&s, TEST_FILE, SERIALIZER_READ_WRITE), "but is created for writing");
   put_values(&s);
   check(serializer_ok(&s) && serializer_size(&s) == size, "a file has the same size");
   serializer_rewind(&s);
   check(get_values(&s), "and is read back after a rewind");
   check(serializer_get_byte(&s) == 0 && !serializer_ok(&s), "its end fails as well");
   serializer_free(&s);

   check(serializer_open(&s, TEST_FILE, SERIALIZER_READ_WRITE) && get_values(&s),
         "opening it again keeps the contents");
   serializer_set_position(&s, 10);
   serializer_put_byte(&s, 0x5a);
   serializer_set_position(&s, 10);
   check(serializer_peek_byte(&s) == 0x5a && serializer_get_byte(&s) == 0x5a
         && serializer_get_short(&s) == 0xbeef, "a byte in the middle is replaced");
   serializer_free(&s);

   check(serializer_open(&s, TEST_FILE, SERIALIZER_READ_ONLY) && serializer_size(&s) == size,
         "it opens for reading");
   serializer_free(&s);
   check(serializer_open(&s, TEST_FILE, SERIALIZER_READ_WRITE_TRUNC) && serializer_size(&s) == 0,
         "and is emptied on request");
   serializer_free(&s);
   f = fopen(TEST_FILE, "rb");
   check(f && fgetc(f) == EOF, "the file on disk is empty then");
   if (f)
      fclose(f);
   remove(TEST_FILE);

   printf("%d failure(s)\n", failures);
   return failures ? 1 : 0;
}
