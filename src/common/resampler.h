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

#ifndef RESAMPLER_H
#define RESAMPLER_H

#include <stdint.h>

#include <boolean.h>
#include <retro_common_api.h>

#include "audio_queue.h"

RETRO_BEGIN_DECLS

#define RESAMPLER_MAX_TAPS 6

/* The last samples of one side. Each is there twice, so that all of them
   follow each other from any position on. */
typedef struct resampler_history
{
   float samples[2 * RESAMPLER_MAX_TAPS];
   float last_in;             /* of the high-pass filter */
   float last_out;
} resampler_history_t;

/**
  Takes the sound of the emulation out of its queue and makes that of the device
  from it, which is always stereo.
*/
typedef struct resampler
{
   audio_queue_t *queue;      /* lent */
   unsigned prebuffer;
   unsigned rate_from;
   unsigned rate_to;

   float *kernels;            /* 'taps' values for each */
   unsigned taps;             /* 0 for the nearest sample */
   unsigned num_kernels;
   unsigned kernel;
   float high_pass;
   resampler_history_t history[2];
   unsigned position;         /* the oldest sample in both of them */

   int16_t *fragment;         /* lent by the queue */
   unsigned index;            /* the next sample in it */
   unsigned time;             /* since that one, in units of 1 / both rates */
   bool is_waiting;           /* for 'prebuffer' fragments */
   unsigned underruns;
} resampler_t;

/* 'taps' are those of a Lanczos filter (4 or 6), or 0 to use none at all. False
   if there is no memory. */
bool resampler_init(resampler_t *resampler, audio_queue_t *queue, unsigned prebuffer,
      unsigned rate_from, unsigned rate_to, unsigned taps);
void resampler_free(resampler_t *resampler);
/* A frame is one sample for each side. */
void resampler_run(resampler_t *resampler, float *out, unsigned frames, float volume);

RETRO_END_DECLS

#endif /* RESAMPLER_H */
