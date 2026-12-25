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
  Checks the PlusROM unit by itself: finding host and path in an image, the
  four hotspots, and states.

  Build and run, from the top of the tree:

    cc -std=c89 -DHTTP_LIB_SUPPORT -D_GNU_SOURCE -Isrc/emucore -Isrc/common \
       -Ilibretro-common/include test/libretro/plus_rom_test.c \
       src/emucore/plus_rom.c src/emucore/serializer.c \
       libretro-common/net/net_http.c libretro-common/net/net_compat.c \
       libretro-common/net/net_socket.c libretro-common/encodings/encoding_base64.c \
       libretro-common/encodings/encoding_utf.c libretro-common/compat/compat_strl.c \
       libretro-common/string/stdstring.c libretro-common/rthreads/rthreads.c \
       libretro-common/features/features_cpu.c libretro-common/time/rtime.c \
       -lpthread -o plus_rom_test && ./plus_rom_test

  On Windows add -lws2_32. With an argument, a request is also sent to an
  HTTP server on port 80 of this machine, which has to answer a POST to
  /api with the three bytes 02 1A 2B:

    ./plus_rom_test request
*/
#include <stdio.h>
#include <string.h>

#include <retro_timers.h>

#include "plus_rom.h"

#define IMAGE_SIZE 4096

static int failures;
static bool locked;
static const char *device_id = "0123456789ABCDEF0123456789ABCDEF";
static int messages;
static int errors;
static char last_message[128];

static void check(int ok, const char *what)
{
   printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
   if (!ok)
      failures++;
}

static bool hotspots_locked(void *data)
{
   (void)data;
   return locked;
}

static void identity(void *data, char *id, char *nick, size_t size)
{
   (void)data;
   (void)size;
   strcpy(id, device_id);
   strcpy(nick, "t");
}

static void message(void *data, const char *text)
{
   (void)data;
   messages++;
   strncpy(last_message, text, sizeof(last_message) - 1);
}

static void error(void *data, const char *text)
{
   (void)data;
   (void)text;
   errors++;
}

/* A 4K image whose NMI vector points at 'path', 0, 'host', 0 */
static void build_image(uint8_t *image, const char *path, const char *host,
                        int with_signature)
{
   const size_t at = 0x800;
   size_t i        = at;

   memset(image, 0xea, IMAGE_SIZE);
   memcpy(image + i, path, strlen(path) + 1);
   i += strlen(path) + 1;
   memcpy(image + i, host, strlen(host) + 1);

   image[IMAGE_SIZE - 6] = at & 0xff;
   image[IMAGE_SIZE - 5] = (at >> 8) + 16;

   if (with_signature)
   {
      image[0x10] = 0x8d;  /* STA $1FF1 */
      image[0x11] = 0xf1;
      image[0x12] = 0x1f;
   }
}

static bool accepts(plus_rom_t *plus, const char *path, const char *host,
                    int with_signature)
{
   static uint8_t image[IMAGE_SIZE];

   build_image(image, path, host, with_signature);
   return plus_rom_initialize(plus, image, IMAGE_SIZE);
}

int main(int argc, char **argv)
{
   static uint8_t state[2048];
   static uint8_t image[IMAGE_SIZE];
   plus_rom_host_t host;
   plus_rom_t plus;
   plus_rom_t other;
   serializer_t s;
   uint8_t value = 0;

   (void)argv;
   host.data            = NULL;
   host.hotspots_locked = hotspots_locked;
   host.identity        = identity;
   host.message         = message;
   host.error           = error;
   plus_rom_init(&plus, &host);
   plus_rom_init(&other, &host);

   check(!plus_rom_is_valid(&plus), "nothing is a PlusROM before an image is seen");

   check(accepts(&plus, "api", "localhost", 1), "path and host at the NMI vector are found");
   check(!strcmp(plus.host, "localhost") && !strcmp(plus.path, "api"),
         "and kept as they are");
   check(accepts(&plus, "a/b.php", "high-score.example.org", 1),
         "dots, slashes and inner hyphens are fine");
   check(!accepts(&plus, "api", "localhost", 0), "no PlusROM without the send instruction");
   check(!accepts(&plus, "api", "-localhost", 1), "a label can't start with a hyphen");
   check(!accepts(&plus, "api", "localhost-", 1), "or end with one");
   check(!accepts(&plus, "api", "local..host", 1), "labels can't be empty");
   check(!accepts(&plus, "api", "local host", 1), "a host has no spaces");
   check(!accepts(&plus, "api", "", 1), "or nothing at all");
   check(!accepts(&plus, "a pi", "localhost", 1), "a path has no spaces either");

   memset(image, 0xea, sizeof(image));
   image[IMAGE_SIZE - 5] = 0;
   check(!plus_rom_initialize(&plus, image, IMAGE_SIZE), "an NMI vector below the ROM is none");
   image[IMAGE_SIZE - 5] = 0xff;
   check(!plus_rom_initialize(&plus, image, IMAGE_SIZE), "nor is one beyond the image");
   build_image(image, "api", "localhost", 1);
   memset(image + 0x800, 'a', IMAGE_SIZE - 0x800 - 6);
   check(!plus_rom_initialize(&plus, image, IMAGE_SIZE), "a path that never ends is rejected");
   check(!plus_rom_initialize(&plus, image, 4), "and so is an image too short to hold a vector");

   /* The transmit buffer */
   device_id = "";
   check(accepts(&plus, "api", "localhost", 1), "a PlusROM again");
   check(plus_rom_poke_hotspot(&plus, 0x1ff0, 'A') && plus_rom_poke_hotspot(&plus, 0x1ff0, 'B')
         && plus.tx_pos == 2 && plus.tx_buffer[0] == 'A' && plus.tx_buffer[1] == 'B',
         "writes to $1FF0 are collected");
   check(!plus_rom_poke_hotspot(&plus, 0x1000, 1) && plus.tx_pos == 2,
         "other addresses are not hotspots");
   check(!plus_rom_peek_hotspot(&plus, 0x1ff0, &value) && plus.tx_pos == 3
         && plus.tx_buffer[2] == 0xf0, "a read of $1FF0 puts its address in the buffer");
   check(plus_rom_peek_hotspot(&plus, 0x1ff3, &value) && value == 0,
         "nothing has been received");
   check(plus_rom_peek_hotspot(&plus, 0x1ff2, &value) && plus.rx_read_pos == 0,
         "and reading nothing doesn't move the read position");

   locked = true;
   check(!plus_rom_poke_hotspot(&plus, 0x1ff0, 'C') && plus.tx_pos == 3
         && !plus_rom_peek_hotspot(&plus, 0x1ff3, &value),
         "locked hotspots do nothing");
   locked = false;

   check(plus_rom_poke_hotspot(&plus, 0x1ff1, 'D') && plus.tx_pos == 4
         && plus.pending_count == 0 && errors == 0,
         "without a device id nothing is sent, and nothing is dropped");

   /* States */
   plus.rx_buffer[0] = 7;
   plus.rx_write_pos = 1;
   serializer_init_write(&s, state, sizeof(state));
   check(plus_rom_save(&plus, &s) && serializer_size(&s) == 2 * 256 + 3 * 4,
         "a state is the two buffers and their three positions");
   serializer_init_read(&s, state, sizeof(state));
   check(plus_rom_load(&other, &s) && other.tx_pos == 4 && other.rx_write_pos == 1
         && !memcmp(other.tx_buffer, plus.tx_buffer, 256)
         && !memcmp(other.rx_buffer, plus.rx_buffer, 256), "and comes back as it was");
   check(plus_rom_peek_hotspot(&other, 0x1ff3, &value) && value == 1
         && plus_rom_peek_hotspot(&other, 0x1ff2, &value) && value == 7
         && plus_rom_peek_hotspot(&other, 0x1ff3, &value) && value == 0,
         "received bytes are read once");

   plus_rom_reset(&plus);
   check(plus.tx_pos == 0 && plus.rx_read_pos == 0 && plus.rx_write_pos == 0,
         "a reset empties the buffers");

   if (argc > 1)
   {
      int i;
      int waits = 0;

      device_id = "0123456789ABCDEF0123456789ABCDEF";
      messages  = 0;

      /* More than can be on their way at once: the rest is refused */
      for (i = 0; i < PLUS_ROM_MAX_CONCURRENT_REQUESTS + 2; i++)
         plus_rom_poke_hotspot(&plus, 0x1ff1, 'B');
      check(plus.pending_count >= 1 && plus.tx_pos == 0, "requests are on their way");

      value = 0;
      while (plus.pending_count && waits++ < 5000)
      {
         retro_sleep(1);
         plus_rom_peek_hotspot(&plus, 0x1ff3, &value);
      }
      check(plus.pending_count == 0 && messages >= 1, "all of them come to an end");
      check(value >= 2 && value % 2 == 0 && !strcmp(last_message, "PlusROM data received successfully"),
            "each answer adds its two bytes");
      check(plus_rom_peek_hotspot(&plus, 0x1ff2, &value) && value == 0x1a
            && plus_rom_peek_hotspot(&plus, 0x1ff2, &value) && value == 0x2b,
            "which are the ones the server sent");

      /* A request that is still out when the PlusROM goes away */
      plus_rom_poke_hotspot(&plus, 0x1ff1, 'B');
   }

   plus_rom_free(&plus);
   plus_rom_free(&other);

   /* What is still out finishes on its own */
   if (argc > 1)
      retro_sleep(300);

   printf("%d failure(s)\n", failures);
   return failures != 0;
}
