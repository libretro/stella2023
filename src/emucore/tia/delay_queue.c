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

#include <string.h>

#include "delay_queue.h"

void delay_queue_reset(delay_queue_t *queue)
{
   int i;

   for (i = 0; i < DELAY_QUEUE_LENGTH; ++i)
      queue->members[i].size = 0;

   queue->index = 0;
   memset(queue->indices, 0xFF, sizeof(queue->indices));
}

void delay_queue_push(delay_queue_t *queue, uint8_t address, uint8_t value, uint8_t delay)
{
   delay_queue_member_t *member;
   uint8_t current = queue->indices[address];

   if (delay >= DELAY_QUEUE_LENGTH)
      return;

   /* It replaces a write to the same register that is still queued */
   if (current < DELAY_QUEUE_LENGTH)
   {
      uint8_t i;

      member = &queue->members[current];
      for (i = 0; i < member->size; ++i)
         if (member->entries[i].address == address)
            break;

      if (i < member->size)
      {
         for (++i; i < member->size; ++i)
            member->entries[i - 1] = member->entries[i];
         --member->size;
      }
   }

   current = (queue->index + delay) % DELAY_QUEUE_LENGTH;
   member  = &queue->members[current];
   if (member->size == DELAY_QUEUE_CAPACITY)
      return;

   member->entries[member->size].address = address;
   member->entries[member->size++].value = value;

   queue->indices[address] = current;
}

bool delay_queue_save(const delay_queue_t *queue, serializer_t *out)
{
   int i;
   uint8_t j;

   serializer_put_int(out, DELAY_QUEUE_LENGTH);

   for (i = 0; i < DELAY_QUEUE_LENGTH; ++i)
   {
      const delay_queue_member_t *member = &queue->members[i];

      serializer_put_byte(out, member->size);
      for (j = 0; j < member->size; ++j)
      {
         serializer_put_byte(out, member->entries[j].address);
         serializer_put_byte(out, member->entries[j].value);
      }
   }

   serializer_put_byte(out, queue->index);
   serializer_put_byte_array(out, queue->indices, sizeof(queue->indices));

   return serializer_ok(out);
}

bool delay_queue_load(delay_queue_t *queue, serializer_t *in)
{
   int i;
   uint8_t j;

   if (serializer_get_int(in) != DELAY_QUEUE_LENGTH)
      return false;

   for (i = 0; i < DELAY_QUEUE_LENGTH; ++i)
   {
      delay_queue_member_t *member = &queue->members[i];

      member->size = serializer_get_byte(in);
      if (member->size > DELAY_QUEUE_CAPACITY)
      {
         /* A damaged state; nothing after this can be trusted */
         delay_queue_reset(queue);
         return false;
      }
      for (j = 0; j < member->size; ++j)
      {
         member->entries[j].address = serializer_get_byte(in);
         member->entries[j].value   = serializer_get_byte(in);
      }
   }

   queue->index = serializer_get_byte(in) % DELAY_QUEUE_LENGTH;
   serializer_get_byte_array(in, queue->indices, sizeof(queue->indices));

   return serializer_ok(in);
}

size_t delay_queue_save_room(const delay_queue_t *queue)
{
   size_t room = DELAY_QUEUE_LENGTH * DELAY_QUEUE_CAPACITY;
   int i;

   for (i = 0; i < DELAY_QUEUE_LENGTH; ++i)
      room -= queue->members[i].size;
   return 2 * room;
}

#define CURRENT_MEMBER(it) \
   ((it)->queue->members[((it)->queue->index + (it)->delay_cycle) % DELAY_QUEUE_LENGTH])

void delay_queue_iterator_start(delay_queue_iterator_t *it, const delay_queue_t *queue)
{
   it->queue       = queue;
   it->delay_cycle = 0;
   it->index       = 0;

   while (delay_queue_iterator_is_valid(it) && CURRENT_MEMBER(it).size == 0)
      it->delay_cycle++;
}

bool delay_queue_iterator_next(delay_queue_iterator_t *it)
{
   if (!delay_queue_iterator_is_valid(it))
      return false;

   if (++it->index < CURRENT_MEMBER(it).size)
      return true;

   it->index = 0;

   do
      ++it->delay_cycle;
   while (delay_queue_iterator_is_valid(it) && CURRENT_MEMBER(it).size == 0);

   return delay_queue_iterator_is_valid(it);
}
