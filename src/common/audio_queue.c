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

#include <stdio.h>
#include <stdlib.h>

#include "audio_queue.h"
#include "logger.h"

audio_queue_t *audio_queue_new(uint32_t fragment_size, uint32_t capacity, bool is_stereo)
{
   size_t ring_size;
   const size_t bytes   = (size_t)fragment_size * (is_stereo ? 4 : 2);
   audio_queue_t *queue = (audio_queue_t*)calloc(1, sizeof(*queue));

   if (!queue)
      return NULL;

   queue->fragment_size    = fragment_size;
   queue->is_stereo        = is_stereo;
   queue->ignore_overflows = true;
   queue->slot_size        = 1;
   while (queue->slot_size < bytes)
      queue->slot_size <<= 1;

   /* One slot more for each side to work on */
   ring_size = queue->slot_size * ((size_t)capacity + 2);
   if (!retro_spsc_init(&queue->ring, ring_size))
   {
      free(queue);
      return NULL;
   }
   queue->ring.capacity = ring_size;
   return queue;
}

void audio_queue_free(audio_queue_t *queue)
{
   if (!queue)
      return;

   if (queue->overflows)
   {
      char text[80];

      sprintf(text, "audio buffer overflow, fragments dropped: %lu",
            (unsigned long)queue->overflows);
      logger_info(text);
   }
   retro_spsc_free(&queue->ring);
   free(queue);
}

uint32_t audio_queue_size(const audio_queue_t *queue)
{
   return (uint32_t)(retro_spsc_read_avail(&queue->ring) / queue->slot_size) -
      (queue->is_held ? 1 : 0);
}

int16_t *audio_queue_enqueue(audio_queue_t *queue, int16_t *fragment)
{
   void *slot = NULL;

   if (fragment)
   {
      /* Without room for another slot behind this one, fill it again */
      if (retro_spsc_write_avail(&queue->ring) < 2 * queue->slot_size)
      {
         if (!queue->ignore_overflows)
            queue->overflows++;
         return fragment;
      }
      retro_spsc_write_end(&queue->ring, queue->slot_size);
   }

   /* There always is room now */
   retro_spsc_write_reserve(&queue->ring, &slot, queue->slot_size);
   return (int16_t*)slot;
}

int16_t *audio_queue_dequeue(audio_queue_t *queue, int16_t *fragment)
{
   const void *slot = NULL;

   if (audio_queue_size(queue) == 0)
      return NULL;

   if (fragment && queue->is_held)
      retro_spsc_read_end(&queue->ring, queue->slot_size);
   retro_spsc_read_begin(&queue->ring, &slot);
   queue->is_held = true;

   return (int16_t*)slot;
}
