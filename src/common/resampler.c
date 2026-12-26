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
#include <stdlib.h>
#include <string.h>

#include "resampler.h"

#define PI              3.141592653589793238462643383279502884
#define HIGH_PASS_HZ    10.0f
/* The filter can overshoot */
#define HEADROOM        0.75f

/* With double precision, because of the values around zero */
static float sinc(float x)
{
   return x == 0.0f ? 1.0f : (float)(sin(PI * (double)x) / PI / (double)x);
}

/* The time between two samples of the source repeats itself after so many of the
   output, and there is a kernel for each of these. */
static bool make_kernels(resampler_t *resampler)
{
   unsigned i, j;
   unsigned time     = 0;
   unsigned a        = resampler->rate_from;
   unsigned b        = resampler->rate_to;
   const float width = (float)(resampler->taps / 2);

   while (b)
   {
      const unsigned rest = a % b;

      a = b;
      b = rest;
   }
   resampler->num_kernels = resampler->rate_to / a;
   resampler->kernels     = (float*)malloc((size_t)resampler->num_kernels * resampler->taps *
         sizeof(float));
   if (!resampler->kernels)
      return false;

   for (i = 0; i < resampler->num_kernels; i++)
   {
      const float center = (float)time / (float)resampler->rate_to;
      float *kernel      = resampler->kernels + (size_t)i * resampler->taps;

      for (j = 0; j < resampler->taps; j++)
      {
         const float x = center - (float)j + width - 1.0f;

         kernel[j] = sinc(x) * sinc(x / width) * HEADROOM;
      }
      time = (time + resampler->rate_from) % resampler->rate_to;
   }
   return true;
}

bool resampler_init(resampler_t *resampler, audio_queue_t *queue, unsigned prebuffer,
      unsigned rate_from, unsigned rate_to, unsigned taps)
{
   memset(resampler, 0, sizeof(*resampler));
   resampler->queue      = queue;
   resampler->prebuffer  = prebuffer;
   resampler->rate_from  = rate_from;
   resampler->rate_to    = rate_to;
   resampler->taps       = taps;
   resampler->high_pass  = 1.0f / (1.0f + 2.0f * (float)PI * HIGH_PASS_HZ / (float)rate_from);
   resampler->is_waiting = true;
   return !taps || make_kernels(resampler);
}

void resampler_free(resampler_t *resampler)
{
   free(resampler->kernels);
   resampler->kernels = NULL;
}

/* After an underrun, wait until there is enough again. */
static bool next_fragment(resampler_t *resampler)
{
   int16_t *next = NULL;

   if (!resampler->is_waiting || audio_queue_size(resampler->queue) >= resampler->prebuffer)
      next = audio_queue_dequeue(resampler->queue, resampler->fragment);

   resampler->is_waiting = !next;
   if (next)
      resampler->fragment = next;
   return next != NULL;
}

/* Without a new fragment, the old one is played again. */
static void advance(resampler_t *resampler, unsigned count)
{
   const unsigned size = resampler->queue->fragment_size;

   resampler->index += count;
   if (resampler->index >= size)
   {
      resampler->index %= size;
      if (!next_fragment(resampler))
         resampler->underruns++;
   }
}

static void push(resampler_t *resampler, resampler_history_t *history, int16_t sample)
{
   const float in  = (float)sample / 32767.0f;
   const float out = resampler->high_pass * (history->last_out + in - history->last_in);

   history->last_in  = in;
   history->last_out = out;
   history->samples[resampler->position]                   = out;
   history->samples[resampler->position + resampler->taps] = out;
}

static float filter(const resampler_t *resampler, const resampler_history_t *history,
      const float *kernel)
{
   unsigned i;
   float sum            = 0.0f;
   const unsigned taps  = resampler->taps;
   const float *samples = history->samples + resampler->position;

   for (i = 0; i < taps; i++)
      sum += kernel[i] * samples[i];
   return sum;
}

static void run_filter(resampler_t *resampler, float *out, unsigned frames, float volume)
{
   const bool is_stereo = resampler->queue->is_stereo;

   for (; frames; frames--, out += 2)
   {
      const float *kernel = resampler->kernels + (size_t)resampler->kernel * resampler->taps;

      if (++resampler->kernel == resampler->num_kernels)
         resampler->kernel = 0;

      out[0] = filter(resampler, &resampler->history[0], kernel) * volume;
      out[1] = is_stereo ? filter(resampler, &resampler->history[1], kernel) * volume : out[0];

      for (resampler->time += resampler->rate_from; resampler->time >= resampler->rate_to;
            resampler->time -= resampler->rate_to)
      {
         if (is_stereo)
         {
            const int16_t *samples = resampler->fragment + 2 * (size_t)resampler->index;

            push(resampler, &resampler->history[0], samples[0]);
            push(resampler, &resampler->history[1], samples[1]);
         }
         else
            push(resampler, &resampler->history[0], resampler->fragment[resampler->index]);
         if (++resampler->position == resampler->taps)
            resampler->position = 0;
         advance(resampler, 1);
      }
   }
}

static void run_nearest(resampler_t *resampler, float *out, unsigned frames, float volume)
{
   const bool is_stereo = resampler->queue->is_stereo;

   for (; frames; frames--, out += 2)
   {
      const int16_t *samples = resampler->fragment +
         ((size_t)resampler->index << (is_stereo ? 1 : 0));

      out[0] = (float)samples[0] / 32767.0f * volume;
      out[1] = is_stereo ? (float)samples[1] / 32767.0f * volume : out[0];

      resampler->time += resampler->rate_from;
      if (resampler->time >= resampler->rate_to)
      {
         const unsigned count = resampler->time / resampler->rate_to;

         resampler->time %= resampler->rate_to;
         advance(resampler, count);
      }
   }
}

void resampler_run(resampler_t *resampler, float *out, unsigned frames, float volume)
{
   if (resampler->is_waiting && next_fragment(resampler))
      resampler->index = 0;

   if (!resampler->fragment)
      memset(out, 0, (size_t)frames * 2 * sizeof(*out));
   else if (resampler->taps)
      run_filter(resampler, out, frames, volume);
   else
      run_nearest(resampler, out, frames, volume);
}
