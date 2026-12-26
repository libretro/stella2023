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
  Checks drawing to surfaces, where text is split, and the resampler for the
  sound.

  Build and run, from the top of the tree:

    cc -std=c89 -D_GNU_SOURCE -Isrc/common -Ilibretro-common/include \
       test/libretro/surface_test.c src/common/surface.c \
       src/common/resampler.c src/common/audio_queue.c src/common/logger.c \
       libretro-common/queues/retro_spsc.c -lm -o surface_test \
       && ./surface_test
*/
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "resampler.h"
#include "surface.h"

#define W 24
#define H 10

static int failures;

static void check(bool ok, const char *what)
{
   if (ok)
      return;
   printf("FAILED: %s\n", what);
   failures++;
}

/* 'A' to 'C' are 3 pixels wide and 4 high, and filled; anything else is an 'A',
   but for spaces. */
static const uint16_t bits[] = {
   0xE000, 0xE000, 0xE000, 0xE000,
   0xE000, 0xE000, 0xE000, 0xE000,
   0xE000, 0xE000, 0xE000, 0xE000
};
static const uint8_t widths[]  = { 4, 4, 4 };
static const font_desc_t font = {
   "test", 4, 5, 3, 4, 0, 0, 4, 'A', 3, bits, NULL, widths, NULL, 'A', 12
};

static surface_t surface;

static int count_pixels(uint32_t value)
{
   int i;
   int count = 0;

   for (i = 0; i < W * H; i++)
      count += surface.pixels[i] == value;
   return count;
}

static void check_count(uint32_t value, int count, const char *what)
{
   check(count_pixels(value) == count, what);
   surface_clear(&surface, 0, 0, W, H);
}

static void check_shapes(void)
{
   int x, y;
   static const uint32_t bitmap[] = { 0x80000001, 0xffffffff };
   static const uint32_t line[]   = { 7, 7, 7, 7, 7 };

   surface_fill(&surface, -5, -5, 8, 7, 1);
   check_count(10, 6, "the upper left corner");
   surface_fill(&surface, W - 2, H - 1, 100, 100, 1);
   check_count(10, 2, "the lower right corner");
   surface_fill(&surface, W, 0, 5, 5, 1);
   surface_fill(&surface, 2, 2, 0, 5, 1);
   check_count(10, 0, "nothing at all");
   surface_draw_hline(&surface, -3, 2, 100, 1);
   check_count(10, W, "a line that is too long");
   surface_draw_vline(&surface, 2, -3, 100, 1);
   check_count(10, H, "in the other direction");
   surface_draw_frame(&surface, 1, 1, 5, 4, 1, false);
   check_count(10, 14, "a frame");
   surface_draw_frame(&surface, 0, 0, 5, 5, 1, true);
   check_count(10, 8, "a dashed frame");
   surface_draw_line(&surface, 1, 1, 8, 4, 1);
   check(surface.pixels[W + 1] == 10 && surface.pixels[4 * W + 8] == 10, "both ends");
   check_count(10, 8, "a pixel for each step");
   surface_draw_line(&surface, 3, 7, 3, 7, 1);
   check_count(10, 1, "a dot");
   surface_draw_bitmap(&surface, bitmap, -4, 0, 1, 32, 2);
   check_count(10, W, "the middle of a bitmap");
   surface_draw_pixels(&surface, line, W - 2, 0, 5);
   surface_draw_pixels(&surface, line, -3, 1, 5);
   surface_draw_pixels(&surface, line, 0, H, 5);
   check_count(7, 4, "pixels");

   /* Everything, everywhere; the sanitizer tells if it isn't clipped */
   for (y = -8; y < H + 8; y++)
      for (x = -40; x < W + 8; x++)
      {
         surface_draw_box(&surface, x, y, 9, 6, 1, 2);
         surface_draw_char(&surface, &font, 'B', x, y, 1, 2);
         surface_draw_bitmap(&surface, bitmap, x, y, 1, 32, 2);
         surface_draw_line(&surface, x, y, 5, 5, 1);
      }
   surface_clear(&surface, 0, 0, W, H);

   surface.is_changed = false;
   surface_draw_pixel(&surface, W, 0, 1);
   check(!surface.is_changed, "nothing has changed");
   surface_draw_pixel(&surface, 0, 0, 1);
   check(surface.is_changed, "but now");
   surface_clear(&surface, 0, 0, W, H);
}

static void check_split(const char *text, int width, size_t length, size_t next)
{
   size_t is_next;
   const size_t is = font_split_text(&font, text, strlen(text), width, &is_next);

   if (is != length || is_next != next)
      printf("\"%s\": %d, %d\n", text, (int)is, (int)is_next);
   check(is == length && is_next == next, "where a line ends");
}

static void check_text(void)
{
   text_style_t style;

   check(font_text_width(&font, "AB D", 4) == 14, "the width, of others as well");

   check_split("ABC", 12, 3, 3);
   check_split("ABC ABC", 18, 3, 4);
   check_split("ABC-ABC", 18, 3, 3);
   check_split("ABCABC", 16, 4, 4);
   check_split("A\nB", 100, 1, 2);
   check_split("\n\nB", 100, 0, 1);
   check_split("ABC", 1, 1, 1);
   check_split("", 1, 0, 0);

   memset(&style, 0, sizeof(style));
   style.color      = 1;
   style.link_color = 2;
   style.link_start = TEXT_NO_LINK;
   check(surface_draw_text(&surface, &font, "ABC", 3, 1, 0, 20, &style) == 13, "where it ends");
   check_count(10, 36, "three of them");
   surface_draw_text(&surface, &font, "ABCABC", 6, 0, 0, 12, &style);
   check_count(10, 36, "as many as there is room for");
   style.has_ellipsis = true;
   surface_draw_text(&surface, &font, "ABCABC", 6, 0, 0, 13, &style);
   check_count(10, 36, "the last one is the ellipsis");
   style.align = TEXT_RIGHT;
   surface_draw_text(&surface, &font, "A", 1, 0, 0, W, &style);
   check(surface.pixels[W - 4] == 10 && !surface.pixels[W - 5], "to the right");
   surface_clear(&surface, 0, 0, W, H);

   /* A link that goes on in the next line */
   style.align       = TEXT_LEFT;
   style.link_start  = 2;
   style.link_length = 3;
   check(surface_draw_lines(&surface, &font, "ABC ABC", 7, 0, 0, 12, 10, &style) == 2, "two lines");
   check(count_pixels(10) == 48 && count_pixels(20) == 24, "the link is on both lines");
   surface_clear(&surface, 0, 0, W, H);
   style.link_start  = 0;
   style.link_length = 1;
   surface_draw_lines(&surface, &font, "ABC ABC", 7, 0, 0, 12, 10, &style);
   check_count(20, 12, "it isn't there again");
}

static void check_resampler(unsigned taps, bool is_stereo)
{
   int i, j;
   float out[2 * 256];
   resampler_t resampler;
   float loudest        = 0.0f;
   audio_queue_t *queue = audio_queue_new(128, 8, is_stereo);
   int16_t *fragment    = audio_queue_enqueue(queue, NULL);

   check(resampler_init(&resampler, queue, 2, 31440, 48000, taps), "there is memory");
   for (i = 0; i < 6; i++)
   {
      if (i == 1)
      {
         resampler_run(&resampler, out, 256, 1.0f);
         check(!out[0] && !out[511] && !resampler.underruns, "silence until there is enough");
      }
      /* 1 kHz on the left side, and nothing on the right one */
      for (j = 0; j < 128; j++)
      {
         const int16_t sample = (int16_t)(16383 * sin((i * 128 + j) * 6.283185307 * 1000 / 31440));

         if (is_stereo)
         {
            fragment[2 * j]     = sample;
            fragment[2 * j + 1] = 0;
         }
         else
            fragment[j] = sample;
      }
      fragment = audio_queue_enqueue(queue, fragment);
   }

   resampler_run(&resampler, out, 256, 1.0f);
   resampler_run(&resampler, out, 256, 0.5f);
   for (i = 0; i < 256; i++)
   {
      loudest = out[2 * i] > loudest ? out[2 * i] : loudest;
      if (is_stereo ? out[2 * i + 1] != 0.0f : out[2 * i + 1] != out[2 * i])
         break;
   }
   check(i == 256, "the other side");
   check(taps ? loudest > 0.17f && loudest < 0.2f : loudest > 0.24f && loudest < 0.26f,
         "as loud as it should be");
   check(!resampler.underruns, "no underruns");
   for (i = 0; i < 4; i++)
      resampler_run(&resampler, out, 256, 0.5f);
   check(resampler.underruns > 0, "now there are some");

   resampler_free(&resampler);
   audio_queue_free(queue);
}

int main(void)
{
   static const uint32_t palette[] = { 0, 10, 20 };

   surface_set_palette(palette);
   check(surface_init(&surface, W, H), "there is a surface");
   check_shapes();
   check_text();
   surface_free(&surface);

   check_resampler(0, false);
   check_resampler(4, false);
   check_resampler(6, true);

   printf("%d failures\n", failures);
   return failures != 0;
}
