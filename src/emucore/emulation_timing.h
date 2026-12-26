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

#ifndef EMULATION_TIMING_H
#define EMULATION_TIMING_H

#include <stdint.h>

#include <boolean.h>
#include <retro_common_api.h>

#include "system.h"

RETRO_BEGIN_DECLS

/**
  How fast everything runs, and how much sound has to be kept ready for that.
*/
typedef struct emulation_timing
{
   /* Set these, and update the others */
   double speed;
   uint32_t playback_rate;             /* of the sound device, samples per second */
   uint32_t playback_period;           /* and what it takes at a time */
   uint32_t extra_fragments;
   uint32_t headroom;                  /* fragments that are ready at the start */
   enum console_timing console;
   bool is_50hz;                       /* the picture has 312 lines, and not 262 */

   uint32_t lines_per_frame;
   uint32_t cycles_per_frame;
   uint32_t cycles_per_second;
   uint32_t max_cycles_per_timeslice;
   uint32_t min_cycles_per_timeslice;
   uint32_t audio_sample_rate;         /* what the TIA puts out */
   uint32_t audio_fragment_size;
   uint32_t audio_queue_capacity;
   uint32_t prebuffer_fragments;
} emulation_timing_t;

/* NTSC at normal speed */
void emulation_timing_init(emulation_timing_t *timing);
void emulation_timing_update(emulation_timing_t *timing);

RETRO_END_DECLS

#endif /* EMULATION_TIMING_H */
