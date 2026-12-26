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

#include "emulation_timing.h"

/* None of these is negative */
#define round_to_int(x)       ((uint32_t)floor((x) + 0.5))
#define divide_round_up(n, d) ((uint32_t)(((n) + (d) - 1) / (d)))

void emulation_timing_init(emulation_timing_t *timing)
{
   memset(timing, 0, sizeof(*timing));
   timing->speed           = 1.0;
   timing->playback_rate   = 44100;
   timing->playback_period = 512;
   timing->extra_fragments = 1;
   timing->headroom        = 2;
   timing->console         = CONSOLE_NTSC;
   emulation_timing_update(timing);
}

void emulation_timing_update(emulation_timing_t *timing)
{
   uint32_t needed;
   const double lines = timing->console == CONSOLE_NTSC ? 262 * 60 : 312 * 50;

   timing->lines_per_frame   = timing->is_50hz ? 312 : 262;
   timing->audio_sample_rate = round_to_int(timing->speed * lines * 76) / 38;
   timing->cycles_per_second = timing->audio_sample_rate * 38;
   timing->cycles_per_frame  = 76 * timing->lines_per_frame;

   timing->max_cycles_per_timeslice = round_to_int(timing->speed * timing->cycles_per_frame * 2);
   timing->min_cycles_per_timeslice = round_to_int(timing->speed * timing->cycles_per_frame / 2);

   /* Two samples a line, so that is half a frame */
   timing->audio_fragment_size = round_to_int(timing->speed * timing->lines_per_frame);

   timing->prebuffer_fragments = timing->headroom + divide_round_up(
         (uint64_t)timing->playback_period * timing->audio_sample_rate,
         (uint64_t)timing->audio_fragment_size * timing->playback_rate);

   needed = divide_round_up(
         (uint64_t)timing->max_cycles_per_timeslice * timing->audio_sample_rate,
         (uint64_t)timing->audio_fragment_size * timing->cycles_per_second);
   if (needed < timing->prebuffer_fragments)
      needed = timing->prebuffer_fragments;
   timing->audio_queue_capacity = needed + timing->extra_fragments;
}
