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
 * Atari TIA NTSC video filter
 * Based on nes_ntsc 0.2.2. http://www.slack.net/~ant
 *
 * Copyright (C) 2006-2009 Shay Green. This module is free software; you
 * can redistribute it and/or modify it under the terms of the GNU Lesser
 * General Public License as published by the Free Software Foundation; either
 * version 2.1 of the License, or (at your option) any later version. This
 * module is distributed in the hope that it will be useful, but WITHOUT ANY
 * WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS
 * FOR A PARTICULAR PURPOSE. See the GNU Lesser General Public License for more
 * details. You should have received a copy of the GNU Lesser General Public
 * License along with this module; if not, write to the Free Software Foundation,
 * Inc., 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA
 */

#include <math.h>
#include <string.h>

#ifdef HAVE_THREADS
#include <rthreads/rthreads.h>
#include <rthreads/tpool.h>
#endif

#include "ntsc_filter.h"
#include "phosphor.h"

#define PI                3.141592653589793238462643383279502884f

#define ALIGNMENTS        2
#define RESCALE_IN        8
#define RESCALE_OUT       7
#define KERNEL_HALF       16
#define KERNEL_SIZE       (KERNEL_HALF * 2 + 1)
#define RGB_KERNEL_SIZE   (NTSC_FILTER_ENTRY_SIZE / ALIGNMENTS)

#define RGB_BUILDER       ((1u << 21) | (1u << 11) | (1u << 1))
#define RGB_UNIT          256
#define RGB_BIAS          (RGB_UNIT * 2 * RGB_BUILDER)
#define RGB_OFFSET        (RGB_UNIT * 2 + 0.5f)
#define CLAMP_MASK        (RGB_BUILDER * 3 / 2)
#define CLAMP_ADD         (RGB_BUILDER * 0x101)

#define ARTIFACTS_MID     1.5f
#define ARTIFACTS_MAX     2.5f
#define FRINGING_MID      1.0f
#define FRINGING_MAX      2.0f
#define LUMA_CUTOFF       0.20f

#define pack_rgb(r, g, b) ((uint32_t)(r) << 21 | (uint32_t)(g) << 11 | (uint32_t)(b) << 1)

const ntsc_setup_t ntsc_setups[NTSC_NUM_PRESETS] = {
   { 0.0f, 0.0f,  0.0f,  0.0f,  0.0f },
   { 0.2f, 0.70f, -1.0f, -1.0f, -1.0f },   /* crisp image */
   { 0.0f, 0.45f, -1.0f, -1.0f, 0.0f },    /* color bleeding only */
   { 0.0f, 0.15f, 0.0f,  0.0f,  0.0f },    /* color bleeding + artifacts */
   { 0.2f, 0.1f,  0.5f,  0.5f,  0.5f },    /* badly adjusted TV */
   { 0.0f, 0.0f,  0.0f,  0.0f,  0.0f }
};

const char *ntsc_preset_name(enum ntsc_preset preset)
{
   static const char *const names[NTSC_NUM_PRESETS] = {
      "Disabled", "RGB", "S-VIDEO", "COMPOSITE", "BAD ADJUST", "CUSTOM"
   };
   return names[preset];
}

/* ---------------------------------------------------------------------- */
/* Kernels                                                                */
/* ---------------------------------------------------------------------- */

typedef struct shape
{
   float artifacts;
   float fringing;
   float kernel[RESCALE_OUT * KERNEL_SIZE * 2];
} shape_t;

static const float to_rgb[6] = {
   0.9563f, 0.6210f, -0.2721f, -0.6474f, -1.1070f, 1.7046f
};

static void make_luma_kernel(float *kernel, const ntsc_setup_t *setup)
{
   int i;
   /* sinc with rolloff (dsf) */
   const float rolloff = 1 + setup->sharpness * 0.032f;
   const float maxh    = 32;
   const float pow_a_n = powf(rolloff, maxh);
   float sum           = 0;
   /* quadratic mapping to reduce negative (blurring) range */
   float to_angle      = setup->resolution + 1;

   to_angle = PI / maxh * LUMA_CUTOFF * (to_angle * to_angle + 1.0f);

   kernel[KERNEL_HALF] = maxh;   /* default center value */
   for (i = 0; i < KERNEL_SIZE; i++)
   {
      const int x       = i - KERNEL_HALF;
      const float angle = x * to_angle;

      /* instability occurs at center point with rolloff very close to 1.0 */
      if (x || pow_a_n > 1.056f || pow_a_n < 0.981f)
      {
         const float rolloff_cos_a = rolloff * cosf(angle);
         const float num           = 1 - rolloff_cos_a -
               pow_a_n * cosf(maxh * angle) +
               pow_a_n * rolloff * cosf((maxh - 1) * angle);
         const float den           = 1 - rolloff_cos_a - rolloff_cos_a + rolloff * rolloff;
         const float dsf           = num / den;

         kernel[i] = dsf - 0.5f;
      }
   }

   /* apply blackman window and find sum */
   for (i = 0; i < KERNEL_SIZE; i++)
   {
      const float x        = PI * 2 / (KERNEL_HALF * 2) * i;
      const float blackman = 0.42f - 0.5f * cosf(x) + 0.08f * cosf(x * 2);

      sum += (kernel[i] *= blackman);
   }

   /* normalize kernel */
   sum = 1.0f / sum;
   for (i = 0; i < KERNEL_SIZE; i++)
      kernel[i] *= sum;
}

static void make_chroma_kernel(float *kernel, const ntsc_setup_t *setup)
{
   int i, x;
   const float cutoff_factor = -0.03125f;
   float cutoff              = setup->bleed;

   if (cutoff < 0)
   {
      /* keep extreme value accessible only near upper end of scale (1.0) */
      cutoff *= cutoff;
      cutoff *= cutoff;
      cutoff *= cutoff;
      cutoff *= -30.0f / 0.65f;
   }
   cutoff = cutoff_factor - 0.65f * cutoff_factor * cutoff;

   for (i = -KERNEL_HALF; i <= KERNEL_HALF; i++)
      kernel[KERNEL_HALF + i] = expf(i * i * cutoff);

   /* normalize even and odd phases separately */
   for (i = 0; i < 2; i++)
   {
      float sum = 0;

      for (x = i; x < KERNEL_SIZE; x += 2)
         sum += kernel[x];
      sum = 1.0f / sum;
      for (x = i; x < KERNEL_SIZE; x += 2)
         kernel[x] *= sum;
   }
}

static void make_shape(shape_t *shape, const ntsc_setup_t *setup)
{
   float kernels[KERNEL_SIZE * 2];
   float weight = 1.0f;
   float *out   = shape->kernel;
   int n, i;

   shape->artifacts = setup->artifacts;
   if (shape->artifacts > 0)
      shape->artifacts *= ARTIFACTS_MAX - ARTIFACTS_MID;
   shape->artifacts = shape->artifacts * ARTIFACTS_MID + ARTIFACTS_MID;

   shape->fringing = setup->fringing;
   if (shape->fringing > 0)
      shape->fringing *= FRINGING_MAX - FRINGING_MID;
   shape->fringing = shape->fringing * FRINGING_MID + FRINGING_MID;

   make_chroma_kernel(kernels, setup);
   make_luma_kernel(kernels + KERNEL_SIZE, setup);

   /* generate linear rescale kernels */
   for (n = 0; n < RESCALE_OUT; n++)
   {
      float remain = 0;

      weight -= 1.0f / RESCALE_IN;
      for (i = 0; i < KERNEL_SIZE * 2; i++)
      {
         const float cur = kernels[i];
         const float m   = cur * weight;

         *out++ = m + remain;
         remain = cur - m;
      }
   }
}

/* Where the kernels of a pixel begin, for each alignment */
#define PHASE(scaled) (((scaled) + RESCALE_OUT * 10) % RESCALE_OUT)
#define PIXEL_OFFSET(ntsc, scaled) \
   (KERNEL_SIZE / 2 + ((ntsc) - (scaled) / RESCALE_OUT * RESCALE_IN) + \
    (PHASE(scaled) != 0) + (RESCALE_OUT - PHASE(scaled)) % RESCALE_OUT + \
    KERNEL_SIZE * 2 * PHASE(scaled))

/* All alignments of a pixel. It is encoded into two composite signals (to allow
   control over artifacting), convolved with kernels which filter the components,
   sharpen and rescale horizontally, and then decoded and packed. Based on an
   algorithm by NewRisingSun. */
static void make_kernel(const shape_t *shape, float y, float i, float q, uint32_t *out)
{
   static const int offsets[ALIGNMENTS] = { PIXEL_OFFSET(-4, -9), PIXEL_OFFSET(0, -5) };
   int alignment, n;

   y -= RGB_OFFSET;
   for (alignment = 0; alignment < ALIGNMENTS; alignment++)
   {
      const float yy  = y * shape->fringing;
      const float ic0 = i + yy;
      const float qc1 = q + yy;
      const float ic2 = i - yy;
      const float qc3 = q - yy;

      const float ii  = i * shape->artifacts;
      const float yc0 = y + ii;
      const float yc2 = y - ii;

      const float qq  = q * shape->artifacts;
      const float yc1 = y + qq;
      const float yc3 = y - qq;

      const float *k  = &shape->kernel[offsets[alignment]];

      for (n = 0; n < RGB_KERNEL_SIZE; n++)
      {
         int r, g, b;
         const float fi = k[0] * ic0 + k[2] * ic2;
         const float fq = k[1] * qc1 + k[3] * qc3;
         const float fy = k[KERNEL_SIZE + 0] * yc0 + k[KERNEL_SIZE + 1] * yc1 +
                          k[KERNEL_SIZE + 2] * yc2 + k[KERNEL_SIZE + 3] * yc3 + RGB_OFFSET;

         if (k < &shape->kernel[KERNEL_SIZE * 2 * (RESCALE_OUT - 1)])
            k += KERNEL_SIZE * 2 - 1;
         else
            k -= KERNEL_SIZE * 2 * (RESCALE_OUT - 1) + 2;

         r = (int)(fy + to_rgb[0] * fi + to_rgb[1] * fq);
         g = (int)(fy + to_rgb[2] * fi + to_rgb[3] * fq);
         b = (int)(fy + to_rgb[4] * fi + to_rgb[5] * fq);
         *out++ = pack_rgb(r, g, b) - RGB_BIAS;
      }
   }
}

static void make_kernels(ntsc_filter_t *filter)
{
   unsigned entry, c;
   shape_t shape;

   if (filter->preset == NTSC_PRESET_OFF)
      return;

   make_shape(&shape, filter->preset == NTSC_PRESET_CUSTOM ? &filter->custom :
         &ntsc_setups[filter->preset]);

   for (entry = 0; entry < NTSC_FILTER_COLORS; entry++)
   {
      int ir, ig, ib;
      uint32_t rgb;
      uint32_t *kernel     = filter->kernels[entry];
      const uint32_t color = filter->palette[entry];
      const float r        = ((color >> 16) & 0xff) / 255.0f * RGB_UNIT + RGB_OFFSET;
      const float g        = ((color >> 8) & 0xff) / 255.0f * RGB_UNIT + RGB_OFFSET;
      const float b        = (color & 0xff) / 255.0f * RGB_UNIT + RGB_OFFSET;
      const float y        = r * 0.299f + g * 0.587f + b * 0.114f;
      const float i        = r * 0.595716f - g * 0.274453f - b * 0.321263f;
      const float q        = r * 0.211456f - g * 0.522591f + b * 0.311135f;

      ir  = (int)(y + to_rgb[0] * i + to_rgb[1] * q);
      ig  = (int)(y + to_rgb[2] * i + to_rgb[3] * q);
      ib  = (int)(y + to_rgb[4] * i + to_rgb[5] * q);
      rgb = pack_rgb(ir, ig, ib);

      make_kernel(&shape, y, i, q, kernel);

      /* What a row of this color lacks */
      for (c = 0; c < RGB_KERNEL_SIZE / 2; c++)
         kernel[c + 3 + 14] += rgb -
            kernel[c] - kernel[(c + 10) % 14 + 14] -
            kernel[c + 7] - kernel[c + 3 + 14];
   }
}

/* ---------------------------------------------------------------------- */
/* Settings                                                               */
/* ---------------------------------------------------------------------- */

void ntsc_filter_init(ntsc_filter_t *filter)
{
   memset(filter, 0, sizeof(*filter));
   filter->custom  = ntsc_setups[NTSC_PRESET_COMPOSITE];
   filter->threads = 1;
}

void ntsc_filter_free(ntsc_filter_t *filter)
{
   ntsc_filter_enable_threads(filter, false);
}

void ntsc_filter_set_preset(ntsc_filter_t *filter, enum ntsc_preset preset)
{
   filter->preset = preset;
   make_kernels(filter);
}

void ntsc_filter_set_palette(ntsc_filter_t *filter, const uint32_t *palette)
{
   memcpy(filter->palette, palette, sizeof(filter->palette));
   make_kernels(filter);
}

static float load_value(const settings_t *settings, const char *key)
{
   const float value = (float)settings_get_double(settings, key);

   return value < -1.0f ? -1.0f : value > 1.0f ? 1.0f : value;
}

void ntsc_filter_load_custom(ntsc_filter_t *filter, const settings_t *settings)
{
   filter->custom.sharpness  = load_value(settings, "tv.sharpness");
   filter->custom.resolution = load_value(settings, "tv.resolution");
   filter->custom.artifacts  = load_value(settings, "tv.artifacts");
   filter->custom.fringing   = load_value(settings, "tv.fringing");
   filter->custom.bleed      = load_value(settings, "tv.bleed");
}

/* ---------------------------------------------------------------------- */
/* Pictures                                                               */
/* ---------------------------------------------------------------------- */

/* The next pixel, and what is left of the last one, take turns */
#define COLOR_IN(index, color) \
   left##index = kernel##index; \
   kernel##index = kernels[color]

#define RGB_OUT(index, out) \
   raw   = kernel0[index] + kernel1[((index) + 10) % 7 + 14] + \
           left0[((index) + 7) % 14] + left1[((index) + 3) % 7 + 14 + 7]; \
   sub   = raw >> 9 & CLAMP_MASK; \
   clamp = CLAMP_ADD - sub; \
   raw  |= clamp; \
   clamp -= sub; \
   raw  &= clamp; \
   out   = (raw >> 5 & 0x00ff0000) | (raw >> 3 & 0x0000ff00) | (raw >> 1 & 0x000000ff)

/* All pixels are written once, and never read: 'out' may be slow to read from */
static void filter_row(const uint32_t (*kernels)[NTSC_FILTER_ENTRY_SIZE],
      const uint8_t *in, uint32_t width, uint32_t *out)
{
   uint32_t raw, sub, clamp, n;
   const uint32_t *kernel0 = kernels[0];
   const uint32_t *kernel1 = kernels[in[0]];
   const uint32_t *left0;
   const uint32_t *left1   = kernel0;

   /* shift right by 2 pixel */
   out[0] = out[1] = 0;
   out   += 2;
   in++;

   for (n = (width - 1) / 2; n; n--)
   {
      /* order of input and output pixels must not be altered */
      COLOR_IN(0, in[0]);
      RGB_OUT(0, out[0]);
      RGB_OUT(1, out[1]);
      RGB_OUT(2, out[2]);
      RGB_OUT(3, out[3]);

      COLOR_IN(1, in[1]);
      RGB_OUT(4, out[4]);
      RGB_OUT(5, out[5]);
      RGB_OUT(6, out[6]);

      in  += 2;
      out += 7;
   }

   /* finish final pixels */
   COLOR_IN(0, in[0]);
   RGB_OUT(0, out[0]);
   RGB_OUT(1, out[1]);
   RGB_OUT(2, out[2]);
   RGB_OUT(3, out[3]);

   COLOR_IN(1, 0);
   RGB_OUT(4, out[4]);
   RGB_OUT(5, out[5]);
   RGB_OUT(6, out[6]);
   out += 7;

   COLOR_IN(0, 0);
   RGB_OUT(0, out[0]);
   RGB_OUT(1, out[1]);
   RGB_OUT(2, out[2]);
   RGB_OUT(3, out[3]);

   COLOR_IN(1, 0);
   RGB_OUT(4, out[4]);
   out[5] = 0;
}

static void render_slice(void *data)
{
   uint32_t y;
   const ntsc_slice_t *slice = (const ntsc_slice_t*)data;
   const uint32_t first      = slice->height * slice->index / slice->filter->threads;
   const uint32_t end        = slice->height * (slice->index + 1) / slice->filter->threads;
   const uint32_t out_width  = NTSC_FILTER_WIDTH(slice->width);
   const uint8_t *in         = slice->in + (size_t)slice->width * first;
   uint32_t *out             = slice->out + (size_t)slice->pitch * first;
   const uint32_t (*kernels)[NTSC_FILTER_ENTRY_SIZE] =
         (const uint32_t (*)[NTSC_FILTER_ENTRY_SIZE])slice->filter->kernels;

   if (!slice->previous)
   {
      for (y = first; y < end; y++, in += slice->width, out += slice->pitch)
         filter_row(kernels, in, slice->width, out);
   }
   else
   {
      uint32_t row[NTSC_FILTER_WIDTH(160)];
      uint32_t *previous = slice->previous + (size_t)out_width * first;

      for (y = first; y < end; y++, in += slice->width, out += slice->pitch,
            previous += out_width)
      {
         filter_row(kernels, in, slice->width, row);
         phosphor_blend_row(slice->glow, row, previous, out, out_width);
      }
   }
}

void ntsc_filter_enable_threads(ntsc_filter_t *filter, bool enable)
{
#ifdef HAVE_THREADS
   unsigned fast = 1;
   unsigned slow = 0;

   if (filter->pool)
      tpool_destroy(filter->pool);
   filter->pool    = NULL;
   filter->threads = 1;

   /* Leave a core to the emulation */
   if (enable && sthread_get_core_topology(&fast, &slow) && fast + slow > 2)
   {
      const uint32_t threads = fast + slow - 1 < NTSC_FILTER_THREADS ?
         fast + slow - 1 : NTSC_FILTER_THREADS;

      if ((filter->pool = tpool_create(threads - 1)))
         filter->threads = threads;
   }
#else
   (void)enable;
   filter->threads = 1;
#endif
}

void ntsc_filter_render(ntsc_filter_t *filter, const uint8_t *in, uint32_t width,
      uint32_t height, uint32_t *out, uint32_t pitch, uint32_t *previous,
      uint16_t glow)
{
   uint32_t i;

   for (i = 0; i < filter->threads; i++)
   {
      ntsc_slice_t *slice = &filter->slices[i];

      slice->filter   = filter;
      slice->in       = in;
      slice->out      = out;
      slice->previous = previous;
      slice->width    = width;
      slice->height   = height;
      slice->pitch    = pitch;
      slice->index    = i;
      slice->glow     = glow;
   }

#ifdef HAVE_THREADS
   /* A slice that cannot be posted is rendered right here */
   for (i = 1; i < filter->threads; i++)
      if (!tpool_add_work(filter->pool, render_slice, &filter->slices[i]))
         render_slice(&filter->slices[i]);
#endif

   /* Keep the calling thread busy too */
   render_slice(&filter->slices[0]);

#ifdef HAVE_THREADS
   if (filter->pool)
      tpool_wait(filter->pool);
#endif
}
