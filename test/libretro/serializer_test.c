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
   serializer_t s;
   uint8_t memory[64];
   uint8_t room[64];
   size_t size;
   char text[4];

   serializer_init_write(&s, memory, sizeof(memory));
   put_values(&s);
   size = serializer_position(&s);
   check(serializer_ok(&s) && size == 50, "values are written with their sizes");
   serializer_init_read(&s, memory, size);
   check(get_values(&s) && serializer_position(&s) == size, "and read back");
   check(serializer_get_byte(&s) == 0 && !serializer_ok(&s), "reading past the end fails with a zero");
   check(serializer_peek_byte(&s) == 0, "and so does a look at what is next");

   serializer_init_write(&s, NULL, 0);
   put_values(&s);
   check(serializer_ok(&s) && serializer_position(&s) == size, "writing to nothing counts the bytes");
   memset(room, 0x3c, sizeof(room));
   serializer_init_write(&s, room, size);
   put_values(&s);
   check(serializer_ok(&s) && !memcmp(room, memory, size), "exactly enough room is enough");
   check(room[size] == 0x3c, "nothing is written behind it");
   memset(room, 0x3c, sizeof(room));
   serializer_init_write(&s, room, size - 1);
   put_values(&s);
   check(!serializer_ok(&s) && room[size - 1] == 0x3c, "too little room fails");

   serializer_init_read(&s, memory, size - 1);
   check(!get_values(&s), "an incomplete stream fails");
   serializer_init_read(&s, memory, size);
   check(serializer_get_string(&s, text, sizeof(text)) == 0 && !text[0] && !serializer_ok(&s),
         "a string that doesn't fit fails");
   serializer_get_byte(&s);
   check(!serializer_ok(&s), "what failed stays that way");
   serializer_put_byte(&s, 1);
   check(!serializer_ok(&s) && memory[0] == 6, "what is read isn't written to");

   printf("%d failure(s)\n", failures);
   return failures ? 1 : 0;
}
