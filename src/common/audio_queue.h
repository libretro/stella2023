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

#ifndef AUDIO_QUEUE_H
#define AUDIO_QUEUE_H

#include <stddef.h>
#include <stdint.h>

#include <boolean.h>
#include <retro_common_api.h>
#include <retro_spsc.h>

RETRO_BEGIN_DECLS

/**
  An audio queue that acts both like a ring buffer and a pool of audio
  fragments. The TIA fills a fragment with samples and then returns it to the
  queue, receiving a new fragment in return. The sound driver removes fragments
  for playback from the queue and returns the used fragment in this process.

  The fragments live in a single producer / single consumer ring: the TIA
  writes into the slot it has reserved and the sound driver reads the slot in
  place, so neither side copies or locks. When the ring is full the newest
  fragment is dropped. Samples are stored as signed 16 bit integers
  (platform endian).
*/
typedef struct audio_queue
{
   /* Fragments travel through this ring, one per slot */
   retro_spsc_t ring;
   /* The size of a slot in bytes, a power of two so that none ever wraps */
   size_t slot_size;
   uint32_t fragment_size;     /* in samples, for one side of stereo sound */
   uint32_t overflows;         /* fragments dropped by the producer */
   bool is_stereo;
   bool is_held;               /* the consumer holds on to a slot */
   bool ignore_overflows;
} audio_queue_t;

/* With room for 'capacity' fragments; NULL if there is no memory. */
audio_queue_t *audio_queue_new(uint32_t fragment_size, uint32_t capacity, bool is_stereo);
/* Nobody may use it any more, and also none of its fragments. */
void audio_queue_free(audio_queue_t *queue);

/* The number of queued fragments. For the consumer only. */
uint32_t audio_queue_size(const audio_queue_t *queue);

/* Queue a fragment and get another one to fill. For the first one there is
   nothing to queue, which is NULL. */
int16_t *audio_queue_enqueue(audio_queue_t *queue, int16_t *fragment);

/* Return the fragment that was played (NULL at first) and get the next one, or
   NULL if there is none yet; then the old one stays with the consumer. */
int16_t *audio_queue_dequeue(audio_queue_t *queue, int16_t *fragment);

RETRO_END_DECLS

#endif /* AUDIO_QUEUE_H */
