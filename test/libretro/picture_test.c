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
  Checks how the colors of the TIA become pixels: palettes, the afterglow and
  the NTSC filter.

  Build and run, from the top of the tree:

    cc -std=c89 -D_GNU_SOURCE -Isrc/emucore -Isrc/emucore/tia \
       -Isrc/common -Isrc/common/tv_filters -Ilibretro-common/include \
       test/libretro/picture_test.c \
       src/common/picture.c src/common/palette.c src/common/phosphor.c \
       src/common/tv_filters/ntsc_filter.c \
       src/emucore/settings.c \
       libretro-common/string/stdstring.c libretro-common/string/rstrtod.c \
       libretro-common/compat/compat_strl.c \
       libretro-common/encodings/encoding_utf.c -lm -o picture_test \
       && ./picture_test
*/
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "logger.h"
#include "palette.h"
#include "phosphor.h"
#include "picture.h"

#define WIDTH  160
#define HEIGHT 20
#define PITCH  (PICTURE_MAX_WIDTH + 3)

static int failures;
static settings_t settings;
static uint8_t in[WIDTH * HEIGHT];
static uint32_t out[PITCH * HEIGHT];

/* What the core would write into the log */
void logger_log(const char *message, enum logger_level level) { (void)message; (void)level; }

static void check(bool ok, const char *what)
{
   if (ok)
      return;
   printf("FAILED: %s\n", what);
   failures++;
}

/* All of its colors are about this bright */
static bool is_near(uint32_t color, int light)
{
   return abs((int)(color & 0xff) - light) <= 2 && abs((int)((color >> 8) & 0xff) - light) <= 2
      && abs((int)(color >> 16) - light) <= 2;
}

static void test_palettes(void)
{
   int i;
   bool is_grey = true;
   uint32_t colors[256];
   uint8_t file[PALETTE_FILE_SIZE];
   palette_t palette;

   palette_init(&palette, &settings);
   palette.gamma = 0.2666f;            /* leaves them as they are */
   palette_get(&palette, PALETTE_STANDARD, CONSOLE_NTSC, colors);
   check(colors[0] == 0x000000 && is_near(colors[0x0e], 0xec), "black and white");
   for (i = 1; i < 256; i += 2)
      if ((colors[i] & 0xff) != ((colors[i] >> 8) & 0xff) ||
            (colors[i] & 0xff) != (colors[i] >> 16))
         is_grey = false;
   check(is_grey, "the odd ones are grey");

   palette_get(&palette, PALETTE_STANDARD, CONSOLE_SECAM, colors);
   check(colors[2] == colors[0x12] && colors[2] == colors[0xf2], "8 colors of SECAM");

   check(palette_type_from_name(&palette, "z26") == PALETTE_Z26, "by its name");
   check(palette_type_from_name(&palette, "user") == PALETTE_STANDARD, "no user palette yet");
   check(!palette_load_user(&palette, file, PALETTE_FILE_SIZE - 1), "too short");
   for (i = 0; i < PALETTE_FILE_SIZE; i++)
      file[i] = (uint8_t)(i / 3);
   check(palette_load_user(&palette, file, PALETTE_FILE_SIZE), "a user palette");
   check(palette_type_from_name(&palette, "user") == PALETTE_USER, "which is there now");
   palette_get(&palette, PALETTE_USER, CONSOLE_NTSC, colors);
   check(is_near(colors[2 * 100], 100), "for NTSC");
   palette_get(&palette, PALETTE_USER, CONSOLE_PAL, colors);
   check(is_near(colors[2 * 100], 228), "for PAL");
   palette_get(&palette, PALETTE_USER, CONSOLE_SECAM, colors);
   check(is_near(colors[2 * 7], 7) && colors[2 * 15] == colors[2 * 7], "and SECAM");

   palette.saturation = -1.0f;
   palette_get(&palette, PALETTE_CUSTOM, CONSOLE_PAL, colors);
   check(is_near(colors[0x48], (int)(colors[0x48] & 0xff)), "without any color");
}

static void test_glow(void)
{
   int percent, i;
   bool ok = true;

   /* All that a frame can leave, exactly */
   for (percent = 0; percent <= 100; percent++)
      for (i = 0; i < 256; i++)
      {
         uint32_t row      = 0;
         uint32_t previous = (uint32_t)i * 0x010101;
         uint32_t pixel;

         phosphor_blend_row(phosphor_glow(percent), &row, &previous, &pixel, 1);
         if (pixel != (uint32_t)(i * percent / 100) * 0x010101 || previous != pixel)
            ok = false;
      }
   check(ok, "what is left of each brightness");
}

static bool is_all(uint32_t color, uint32_t width)
{
   uint32_t x, y;

   for (y = 0; y < HEIGHT; y++)
      for (x = 0; x < PITCH; x++)
         if (out[y * PITCH + x] != (x < width ? color : 0x12345678))
            return false;
   return true;
}

static void render(picture_t *picture, uint8_t color)
{
   int i;

   for (i = 0; i < PITCH * HEIGHT; i++)
      out[i] = 0x12345678;
   memset(in, color, sizeof(in));
   picture_render(picture, in, WIDTH, HEIGHT, out, PITCH);
}

static void test_pictures(void)
{
   int i;
   uint32_t colors[256];
   static picture_t picture;

   for (i = 0; i < 256; i++)
      colors[i] = (uint32_t)i * 0x010101;

   picture_init(&picture);
   picture_set_palette(&picture, colors, NULL);
   render(&picture, 200);
   check(is_all(0xc8c8c8, WIDTH), "a plain picture");

   check(picture_enable_phosphor(&picture, true, 50), "with phosphor");
   check(!picture_enable_phosphor(&picture, true, 50), "which it already has");
   render(&picture, 200);
   render(&picture, 0);
   check(is_all(0x646464, WIDTH), "one frame later");
   render(&picture, 80);
   check(is_all(0x505050, WIDTH), "something brighter");
   render(&picture, 0);
   check(is_all(0x282828, WIDTH), "and that glows as well");
   picture_enable_phosphor(&picture, true, 0);
   render(&picture, 0);
   check(is_all(0, WIDTH), "nothing is left");

   /* One color stays that color, but for the edges */
   picture_enable_phosphor(&picture, false, -1);
   picture_enable_filter(&picture, true);
   for (i = NTSC_PRESET_RGB; i < NTSC_NUM_PRESETS; i++)
   {
      ntsc_filter_set_preset(&picture.ntsc, (enum ntsc_preset)i);
      render(&picture, 128);
      check(abs((int)(out[200] & 0xff) - 128) <= 1 && out[200] == out[PITCH * 5 + 340],
            "a filtered color");
      check(out[PICTURE_MAX_WIDTH - 1] == 0 && out[PICTURE_MAX_WIDTH] == 0x12345678,
            "all of the row, and no more");
   }
   picture_enable_phosphor(&picture, true, 50);
   render(&picture, 128);
   render(&picture, 0);
   check(abs((int)(out[200] & 0xff) - 64) <= 1, "the filter with phosphor");

   /* For the next game; a leak checker sees what is left of this one */
   picture_free(&picture);
   picture_init(&picture);
   picture_enable_phosphor(&picture, true, 50);
   check(picture.previous != NULL, "an afterglow for each game");
   picture_free(&picture);
   check(!picture.previous, "and nothing after it");
}

int main(void)
{
   settings_init(&settings);
   test_palettes();
   test_glow();
   test_pictures();
   settings_free(&settings);
   printf("%d failures\n", failures);
   return failures != 0;
}
