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
  Checks the detection of bankswitch schemes and controllers, and the tables
  of their names.

  Build and run, from the top of the tree:

    cc -std=c89 -D_GNU_SOURCE -Isrc/emucore -Isrc/common \
       -Ilibretro-common/include test/libretro/rom_detect_test.c \
       src/emucore/rom_detect.c src/emucore/bankswitch.c \
       src/emucore/controller_type.c src/emucore/serializer.c \
       src/common/logger.c libretro-common/string/stdstring.c \
       libretro-common/compat/compat_strl.c \
       libretro-common/encodings/encoding_utf.c \
       -o rom_detect_test && ./rom_detect_test
*/
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "logger.h"
#include "rom_detect.h"

static int failures;

static void check(int ok, const char *what)
{
   printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
   if (!ok)
      failures++;
}

/* The scheme of an image of 'size' bytes, all different enough to say nothing,
   with 'code' at 'at' */
static enum bankswitch_type scheme(size_t size, size_t at, const char *code, size_t len)
{
   enum bankswitch_type type;
   uint8_t *image = (uint8_t*)malloc(size);
   size_t i;

   if (!image)
      exit(1);
   for (i = 0; i < size; i++)
      image[i] = (uint8_t)(0x40 | ((i ^ (i >> 7) ^ (i >> 11)) & 0x0f));
   memcpy(image + at, code, len);
   type = rom_detect_bankswitch(image, size);
   free(image);

   return type;
}

static enum controller_type controller(const char *code, size_t len,
                                       enum controller_jack port, bool quad_tari)
{
   uint8_t image[4096];

   memset(image, 0xea, sizeof(image));
   memcpy(image + 0x123, code, len);
   return rom_detect_controller(image, sizeof(image), CONTROLLER_UNKNOWN, port,
                                false, quad_tari);
}

int main(void)
{
   int i;
   int ok;
   const char *ext;
   size_t size;

   logger_set_parameters(LOGGER_INFO, false);

   for (i = 0, ok = 1; i < BS_NUM_SCHEMES; i++)
      ok &= bankswitch_from_name(bankswitch_list[i].name) == (enum bankswitch_type)i;
   check(ok, "every scheme is found by its name");
   check(bankswitch_from_name("dpc+") == BS_DPCP && bankswitch_from_name("nothing") == BS_AUTO,
         "in any case, and an unknown name is none");
   for (i = 0, ok = 1; i < CONTROLLER_LAST; i++)
      ok &= controller_type_from_prop(controller_list[i].prop_name) == (enum controller_type)i;
   check(ok, "every controller is found by its name");
   check(controller_type_from_prop("keypad") == CONTROLLER_KEYBOARD, "a keypad is a keyboard");

   ext = bankswitch_rom_extension("a.dir/game.v2.A26");
   check(ext && !strcmp(ext, "A26"), "the extension is what follows the last dot");
   check(!bankswitch_rom_extension("game") && !bankswitch_rom_extension("game.txt")
         && !bankswitch_rom_extension("game."), "other files are not ROMs");
   check(bankswitch_from_extension("game.f8s") == BS_F8SC
         && bankswitch_from_extension("game.bin") == BS_AUTO, "some extensions name a scheme");

   /* Reads outside of an image are for a sanitizer to find */
   for (size = 1, ok = 1; size < 12; size++)
      ok &= scheme(size, 0, "", 0) == BS_2K;
   check(ok, "images shorter than what is looked for");

   check(scheme(4096, 0, "", 0) == BS_4K && scheme(8192, 0, "", 0) == BS_F8
         && scheme(16384, 0, "", 0) == BS_F6 && scheme(32768, 0, "", 0) == BS_F4,
         "the size decides when nothing else does");
   check(scheme(8192, 0x700, "\x8d\xe0\x1f", 3) == BS_E0, "one access can be enough");
   check(scheme(8192, 0x700, "\xad\x00\x08", 3) == BS_F8
         && scheme(8192, 0x700, "\xad\x00\x08\x40\x40\xad\x00\x08", 8) == BS_0840,
         "or there have to be two");
   check(scheme(65536, 65536 - 8, "EFSC", 4) == BS_EFSC
         && scheme(131072, 131072 - 8, "DFDF", 4) == BS_DF
         && scheme(262144, 262144 - 8, "BFBF", 4) == BS_BF, "names in the last bytes");
   check(scheme(20000, 5000, "TJ3E", 4) == BS_3EP, "a scheme of any size");

   check(controller("", 0, CONTROLLER_JACK_LEFT, false) == CONTROLLER_JOYSTICK,
         "a joystick, when nothing is found");
   check(controller("\x24\x38\x30\x24\x39\x10\x24\x0c\x10", 9, CONTROLLER_JACK_LEFT, false)
         == CONTROLLER_KEYBOARD, "a keyboard");
   check(controller("QUADTARI", 8, CONTROLLER_JACK_RIGHT, false) == CONTROLLER_QUAD_TARI
         && controller("QUADTARI", 8, CONTROLLER_JACK_RIGHT, true) == CONTROLLER_PADDLES,
         "a QuadTari, but not behind a QuadTari");
   check(rom_detect_controller((const uint8_t*)"", 0, CONTROLLER_DRIVING,
                               CONTROLLER_JACK_LEFT, false, false) == CONTROLLER_DRIVING,
         "a known controller is kept");

   printf("%d failure(s)\n", failures);
   return failures != 0;
}
