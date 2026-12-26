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

#include <math.h>
#include <string.h>

#include "palette.h"

#define PI          3.141592653589793238462643383279502884f
#define NUM_CHROMA  16
#define NUM_LUMA    8

#define CLAMP(value, min, max) \
   ((value) < (min) ? (min) : (value) > (max) ? (max) : (value))

/* NTSC and PAL, 8 shades of 16 colors each */
static const uint32_t standard[2][128] = {
   {
      0x000000, 0x4a4a4a, 0x6f6f6f, 0x8e8e8e, 0xaaaaaa, 0xc0c0c0, 0xd6d6d6, 0xececec,
      0x484800, 0x69690f, 0x86861d, 0xa2a22a, 0xbbbb35, 0xd2d240, 0xe8e84a, 0xfcfc54,
      0x7c2c00, 0x904811, 0xa26221, 0xb47a30, 0xc3903d, 0xd2a44a, 0xdfb755, 0xecc860,
      0x901c00, 0xa33915, 0xb55328, 0xc66c3a, 0xd5824a, 0xe39759, 0xf0aa67, 0xfcbc74,
      0x940000, 0xa71a1a, 0xb83232, 0xc84848, 0xd65c5c, 0xe46f6f, 0xf08080, 0xfc9090,
      0x840064, 0x97197a, 0xa8308f, 0xb846a2, 0xc659b3, 0xd46cc3, 0xe07cd2, 0xec8ce0,
      0x500084, 0x68199a, 0x7d30ad, 0x9246c0, 0xa459d0, 0xb56ce0, 0xc57cee, 0xd48cfc,
      0x140090, 0x331aa3, 0x4e32b5, 0x6848c6, 0x7f5cd5, 0x956fe3, 0xa980f0, 0xbc90fc,
      0x000094, 0x181aa7, 0x2d32b8, 0x4248c8, 0x545cd6, 0x656fe4, 0x7580f0, 0x8490fc,
      0x001c88, 0x183b9d, 0x2d57b0, 0x4272c2, 0x548ad2, 0x65a0e1, 0x75b5ef, 0x84c8fc,
      0x003064, 0x185080, 0x2d6d98, 0x4288b0, 0x54a0c5, 0x65b7d9, 0x75cceb, 0x84e0fc,
      0x004030, 0x18624e, 0x2d8169, 0x429e82, 0x54b899, 0x65d1ae, 0x75e7c2, 0x84fcd4,
      0x004400, 0x1a661a, 0x328432, 0x48a048, 0x5cba5c, 0x6fd26f, 0x80e880, 0x90fc90,
      0x143c00, 0x355f18, 0x527e2d, 0x6e9c42, 0x87b754, 0x9ed065, 0xb4e775, 0xc8fc84,
      0x303800, 0x505916, 0x6d762b, 0x88923e, 0xa0ab4f, 0xb7c25f, 0xccd86e, 0xe0ec7c,
      0x482c00, 0x694d14, 0x866a26, 0xa28638, 0xbb9f47, 0xd2b656, 0xe8cc63, 0xfce070
   },
   {
      0x0b0b0b, 0x333333, 0x595959, 0x7b7b7b, 0x8b8b8b, 0xaaaaaa, 0xc7c7c7, 0xe3e3e3,
      0x000000, 0x272727, 0x404040, 0x696969, 0x8b8b8b, 0xaaaaaa, 0xc7c7c7, 0xe3e3e3,
      0x3b2400, 0x664700, 0x8b7000, 0xac9200, 0xc5ae36, 0xdec85e, 0xf7e27f, 0xfff19e,
      0x004500, 0x006f00, 0x3b9200, 0x65b009, 0x85ca3d, 0xa3e364, 0xbffc84, 0xd5ffa5,
      0x590000, 0x802700, 0xa15700, 0xbc7937, 0xd6985f, 0xeeb381, 0xffce9e, 0xffdcbd,
      0x004900, 0x007200, 0x169216, 0x45af45, 0x6bc96b, 0x8be38b, 0xa9fba9, 0xc5ffc5,
      0x640012, 0x890821, 0xa73d4d, 0xc26472, 0xdc8491, 0xf4a3ae, 0xffbeca, 0xffdae0,
      0x003d29, 0x006a48, 0x048e63, 0x3caa84, 0x62c5a2, 0x83dfbe, 0xa1f8d9, 0xbeffe9,
      0x550046, 0x88006e, 0xa5318d, 0xc159aa, 0xda7cc5, 0xf39adf, 0xffb9f3, 0xffd4f6,
      0x003651, 0x005a7d, 0x117e9c, 0x429cb8, 0x68b7d2, 0x88d2eb, 0xa6ebff, 0xc3ffff,
      0x4c007c, 0x75009d, 0x932eb8, 0xaf57d2, 0xca7aeb, 0xe499ff, 0xecb7ff, 0xf3d4ff,
      0x002d83, 0x003ea4, 0x2d65bf, 0x5685da, 0x79a2f2, 0x99bfff, 0xb7dbff, 0xd3f5ff,
      0x220096, 0x5200b6, 0x7538cf, 0x945fe8, 0xb181ff, 0xc5a0ff, 0xd6bdff, 0xe8daff,
      0x00009a, 0x241db6, 0x504ad0, 0x746fe9, 0x928eff, 0xb1adff, 0xcecaff, 0xe9e5ff,
      0x0b0b0b, 0x333333, 0x595959, 0x7b7b7b, 0x999999, 0xb6b6b6, 0xcfcfcf, 0xe6e6e6,
      0x0b0b0b, 0x333333, 0x595959, 0x7b7b7b, 0x999999, 0xb6b6b6, 0xcfcfcf, 0xe6e6e6
   }
};

static const uint32_t z26[2][128] = {
   {
      0x000000, 0x505050, 0x646464, 0x787878, 0x8c8c8c, 0xa0a0a0, 0xb4b4b4, 0xc8c8c8,
      0x445400, 0x586800, 0x6c7c00, 0x809000, 0x94a414, 0xa8b828, 0xbccc3c, 0xd0e050,
      0x673900, 0x7b4d00, 0x8f6100, 0xa37513, 0xb78927, 0xcb9d3b, 0xdfb14f, 0xf3c563,
      0x7b2504, 0x8f3918, 0xa34d2c, 0xb76140, 0xcb7554, 0xdf8968, 0xf39d7c, 0xffb190,
      0x7d122c, 0x912640, 0xa53a54, 0xb94e68, 0xcd627c, 0xe17690, 0xf58aa4, 0xff9eb8,
      0x730871, 0x871c85, 0x9b3099, 0xaf44ad, 0xc358c1, 0xd76cd5, 0xeb80e9, 0xff94fd,
      0x5d0b92, 0x711fa6, 0x8533ba, 0x9947ce, 0xad5be2, 0xc16ff6, 0xd583ff, 0xe997ff,
      0x401599, 0x5429ad, 0x683dc1, 0x7c51d5, 0x9065e9, 0xa479fd, 0xb88dff, 0xcca1ff,
      0x252593, 0x3939a7, 0x4d4dbb, 0x6161cf, 0x7575e3, 0x8989f7, 0x9d9dff, 0xb1b1ff,
      0x0f3480, 0x234894, 0x375ca8, 0x4b70bc, 0x5f84d0, 0x7398e4, 0x87acf8, 0x9bc0ff,
      0x04425a, 0x18566e, 0x2c6a82, 0x407e96, 0x5492aa, 0x68a6be, 0x7cbad2, 0x90cee6,
      0x044f30, 0x186344, 0x2c7758, 0x408b6c, 0x549f80, 0x68b394, 0x7cc7a8, 0x90dbbc,
      0x0f550a, 0x23691e, 0x377d32, 0x4b9146, 0x5fa55a, 0x73b96e, 0x87cd82, 0x9be196,
      0x1f5100, 0x336505, 0x477919, 0x5b8d2d, 0x6fa141, 0x83b555, 0x97c969, 0xabdd7d,
      0x344600, 0x485a00, 0x5c6e14, 0x708228, 0x84963c, 0x98aa50, 0xacbe64, 0xc0d278,
      0x463e00, 0x5a5205, 0x6e6619, 0x827a2d, 0x968e41, 0xaaa255, 0xbeb669, 0xd2ca7d
   },
   {
      0x000000, 0x4c4c4c, 0x606060, 0x747474, 0x888888, 0x9c9c9c, 0xb0b0b0, 0xc4c4c4,
      0x000000, 0x4c4c4c, 0x606060, 0x747474, 0x888888, 0x9c9c9c, 0xb0b0b0, 0xc4c4c4,
      0x533a00, 0x674e00, 0x7b6203, 0x8f7617, 0xa38a2b, 0xb79e3f, 0xcbb253, 0xdfc667,
      0x1b5800, 0x2f6c00, 0x438001, 0x579415, 0x6ba829, 0x7fbc3d, 0x93d051, 0xa7e465,
      0x6a2900, 0x7e3d12, 0x925126, 0xa6653a, 0xba794e, 0xce8d62, 0xe2a176, 0xf6b58a,
      0x075b00, 0x1b6f11, 0x2f8325, 0x439739, 0x57ab4d, 0x6bbf61, 0x7fd375, 0x93e789,
      0x741b2f, 0x882f43, 0x9c4357, 0xb0576b, 0xc46b7f, 0xd87f93, 0xec93a7, 0xffa7bb,
      0x00572e, 0x106b42, 0x247f56, 0x38936a, 0x4ca77e, 0x60bb92, 0x74cfa6, 0x88e3ba,
      0x6d165f, 0x812a73, 0x953e87, 0xa9529b, 0xbd66af, 0xd17ac3, 0xe58ed7, 0xf9a2eb,
      0x014c5e, 0x156072, 0x297486, 0x3d889a, 0x519cae, 0x65b0c2, 0x79c4d6, 0x8dd8ea,
      0x5f1588, 0x73299c, 0x873db0, 0x9b51c4, 0xaf65d8, 0xc379ec, 0xd78dff, 0xeba1ff,
      0x123b87, 0x264f9b, 0x3a63af, 0x4e77c3, 0x628bd7, 0x769feb, 0x8ab3ff, 0x9ec7ff,
      0x451e9d, 0x5932b1, 0x6d46c5, 0x815ad9, 0x956eed, 0xa982ff, 0xbd96ff, 0xd1aaff,
      0x2a2b9e, 0x3e3fb2, 0x5253c6, 0x6667da, 0x7a7bee, 0x8e8fff, 0xa2a3ff, 0xb6b7ff,
      0x000000, 0x4c4c4c, 0x606060, 0x747474, 0x888888, 0x9c9c9c, 0xb0b0b0, 0xc4c4c4,
      0x000000, 0x4c4c4c, 0x606060, 0x747474, 0x888888, 0x9c9c9c, 0xb0b0b0, 0xc4c4c4
   }
};

/* The 8 colors of SECAM, for the first two palettes */
static const uint32_t secam[2][8] = {
   { 0x000000, 0x2121ff, 0xf03c79, 0xff50ff, 0x7fff00, 0x7fffff, 0xffff3f, 0xffffff },
   { 0x000000, 0x2121ff, 0xf03c79, 0xff3cff, 0x7fff00, 0x7fffff, 0xffff3f, 0xffffff }
};

/* ---------------------------------------------------------------------- */
/* The custom palette                                                     */
/* ---------------------------------------------------------------------- */

typedef struct vector
{
   float x;
   float y;
} vector_t;

/* The part that a component of the signal has in red, green or blue */
static vector_t make_axis(const palette_t *palette, int rgb, float x, float y)
{
   vector_t axis;
   const float angle = palette->shift[rgb] * PI / 180;

   axis.x = (x * cosf(angle) - y * sinf(angle)) * palette->scale[rgb];
   axis.y = (x * sinf(angle) + y * cosf(angle)) * palette->scale[rgb];
   return axis;
}

/* YIQ is YUV shifted by 33 degrees */
static void make_ntsc_chroma(const palette_t *palette, vector_t *chroma, float saturation)
{
   int i;
   const float offset = 33 * PI / 180;
   const float shift  = palette->phase_ntsc * PI / 180;

   /* color 0 is grayscale */
   for (i = 1; i < NUM_CHROMA; i++)
   {
      chroma[i].x = saturation * sinf(offset + shift * (i - 1));
      chroma[i].y = saturation * cosf(offset + shift * (i - 1) - PI);
   }
}

static void make_pal_chroma(const palette_t *palette, vector_t *chroma, float saturation)
{
   int i;
   const float offset      = PI;
   const float shift       = palette->phase_pal * PI / 180;
   const float fixed_shift = 22.5f * PI / 180;

   /* colors 0, 1, 14 and 15 are grayscale */
   for (i = 2; i < NUM_CHROMA - 2; i++)
   {
      const int index = NUM_CHROMA - 1 - i;

      chroma[index].x = saturation * sinf(offset - fixed_shift * i);
      if ((index & 1) == 0)
         chroma[index].y = saturation * sinf(offset - shift * (i - 3.5f) / 2.0f);
      else
         chroma[index].y = saturation * -sinf(offset - shift * i / 2.0f);
   }
}

static void make_custom(const palette_t *palette, bool is_pal, uint32_t *colors)
{
   int i, luma, c;
   vector_t chroma[NUM_CHROMA];
   vector_t axis[3];
   const float saturation = 0.25f;
   const float exponent   = is_pal ? 1.2f : 0.9f;

   memset(chroma, 0, sizeof(chroma));
   if (is_pal)
   {
      make_pal_chroma(palette, chroma, saturation);
      axis[0] = make_axis(palette, 0,  0.000f,  1.403f);
      axis[1] = make_axis(palette, 1, -0.344f, -0.714f);
      axis[2] = make_axis(palette, 2,  0.714f,  0.000f);
   }
   else
   {
      make_ntsc_chroma(palette, chroma, saturation);
      axis[0] = make_axis(palette, 0,  0.956f,  0.621f);
      axis[1] = make_axis(palette, 1, -0.272f, -0.647f);
      axis[2] = make_axis(palette, 2, -1.106f,  1.703f);
   }

   for (i = 0; i < NUM_CHROMA; i++)
      for (luma = 0; luma < NUM_LUMA; luma++)
      {
         uint32_t color = 0;
         const float y  = 0.05f + luma / 8.24f;   /* 0.05..~0.90 */

         for (c = 0; c < 3; c++)
         {
            float value = y + (chroma[i].x * axis[c].x + chroma[i].y * axis[c].y);

            if (value < 0)
               value = 0;
            value = powf(value, exponent) * 255.0f;
            color = (color << 8) | (uint32_t)(int)CLAMP(value, 0.0f, 255.0f);
         }
         colors[i * NUM_LUMA + luma] = color;
      }
}

/* ---------------------------------------------------------------------- */

static float load_value(const settings_t *settings, const char *key, float min, float max)
{
   const float value = (float)settings_get_double(settings, key);

   return CLAMP(value, min, max);
}

void palette_init(palette_t *palette, const settings_t *settings)
{
   int i;
   static const char *const scales[3] = { "pal.red_scale", "pal.green_scale", "pal.blue_scale" };
   static const char *const shifts[3] = { "pal.red_shift", "pal.green_shift", "pal.blue_shift" };

   memset(palette, 0, sizeof(*palette));
   palette->phase_ntsc = load_value(settings, "pal.phase_ntsc",
         PALETTE_NTSC_SHIFT - PALETTE_MAX_PHASE_SHIFT, PALETTE_NTSC_SHIFT + PALETTE_MAX_PHASE_SHIFT);
   palette->phase_pal  = load_value(settings, "pal.phase_pal",
         PALETTE_PAL_SHIFT - PALETTE_MAX_PHASE_SHIFT, PALETTE_PAL_SHIFT + PALETTE_MAX_PHASE_SHIFT);
   for (i = 0; i < 3; i++)
   {
      palette->scale[i] = load_value(settings, scales[i], -1.0f, 1.0f) + 1.0f;
      palette->shift[i] = load_value(settings, shifts[i],
            -PALETTE_MAX_RGB_SHIFT, PALETTE_MAX_RGB_SHIFT);
   }
   palette->hue        = load_value(settings, "pal.hue", -1.0f, 1.0f);
   palette->saturation = load_value(settings, "pal.saturation", -1.0f, 1.0f);
   palette->contrast   = load_value(settings, "pal.contrast", -1.0f, 1.0f);
   palette->brightness = load_value(settings, "pal.brightness", -1.0f, 1.0f);
   palette->gamma      = load_value(settings, "pal.gamma", -1.0f, 1.0f);
}

bool palette_load_user(palette_t *palette, const uint8_t *data, size_t size)
{
   int i;

   if (size != PALETTE_FILE_SIZE)
      return false;

   for (i = 0; i < 128 + 128 + 8; i++, data += 3)
      palette->user[i / 128][i % 128] =
         ((uint32_t)data[0] << 16) | ((uint32_t)data[1] << 8) | data[2];
   for (i = 8; i < 128; i++)
      palette->user[2][i] = palette->user[2][i % 8];

   palette->has_user = true;
   return true;
}

static const char *const names[PALETTE_NUM_TYPES] = { "standard", "z26", "user", "custom" };

enum palette_type palette_type_from_name(const palette_t *palette, const char *name)
{
   int i;

   for (i = 0; i < PALETTE_NUM_TYPES; i++)
      if (!strcmp(name, names[i]) && (i != PALETTE_USER || palette->has_user))
         return (enum palette_type)i;
   return PALETTE_STANDARD;
}

const char *palette_type_name(enum palette_type type)
{
   return names[type];
}

void palette_get(const palette_t *palette, enum palette_type type,
      enum console_timing timing, uint32_t colors[256])
{
   int i;
   float adjust[256];
   uint32_t custom[128];
   const uint32_t *from;
   uint32_t mask           = 127;
   const bool is_pal       = timing == CONSOLE_PAL;
   const float brightness  = palette->brightness * (0.5f * 256) + 0.5f;
   const float contrast    = palette->contrast * (0.5f * 256) + 256;
   const float saturation  = palette->saturation + 1;
   /* match common PC's 2.2 gamma to TV's 2.65 gamma */
   const float gamma       = 1.1333f - palette->gamma * 0.5f;
   const float unit        = 1.0f / 255;
   /* Adapted from http://beesbuzz.biz/code/16-hsv-color-transforms
      (C) J. Fluffy Shagam
      License: CC BY-SA 4.0 */
   const float su          = saturation * cosf(-palette->hue * PI);
   const float sw          = saturation * sinf(-palette->hue * PI);

   if (type == PALETTE_USER)
      from = palette->user[timing == CONSOLE_SECAM ? 2 : is_pal];
   else if (timing == CONSOLE_SECAM)
   {
      from = secam[type == PALETTE_Z26];
      mask = 7;
   }
   else if (type == PALETTE_CUSTOM)
   {
      make_custom(palette, is_pal, custom);
      from = custom;
   }
   else
      from = type == PALETTE_Z26 ? z26[is_pal] : standard[is_pal];

   for (i = 0; i < 256; i++)
      adjust[i] = powf(i * unit, gamma) * contrast + brightness;

   for (i = 0; i < 128; i++)
   {
      uint32_t grey;
      const uint32_t pixel = from[i & mask];
      int r                = (int)((pixel >> 16) & 0xff);
      int g                = (int)((pixel >> 8) & 0xff);
      int b                = (int)(pixel & 0xff);

      /* adjust hue (different for NTSC and PAL?) and saturation */
      const float red      = (.299f + .701f * su + .168f * sw) * r
                           + (.587f - .587f * su + .330f * sw) * g
                           + (.114f - .114f * su - .497f * sw) * b;
      const float green    = (.299f - .299f * su - .328f * sw) * r
                           + (.587f + .413f * su + .035f * sw) * g
                           + (.114f - .114f * su + .292f * sw) * b;
      const float blue     = (.299f - .300f * su + 1.25f * sw) * r
                           + (.587f - .588f * su - 1.05f * sw) * g
                           + (.114f + .886f * su - .203f * sw) * b;

      /* and contrast, brightness, gamma */
      r = (int)adjust[(int)CLAMP(red, 0.0f, 255.0f)];
      g = (int)adjust[(int)CLAMP(green, 0.0f, 255.0f)];
      b = (int)adjust[(int)CLAMP(blue, 0.0f, 255.0f)];
      r = CLAMP(r, 0, 255);
      g = CLAMP(g, 0, 255);
      b = CLAMP(b, 0, 255);

      /* The grey ones are for the color loss of PAL, and for the frame that is
         shown in the debugger */
      grey              = (uint8_t)((r * .2989f) + (g * .5870f) + (b * .1140f));
      colors[i * 2]     = ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
      colors[i * 2 + 1] = (grey << 16) | (grey << 8) | grey;
   }
}
