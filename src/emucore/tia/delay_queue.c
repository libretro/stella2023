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

   queue->index   = 0;
   queue->pending = 0;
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
         if (--member->size == 0)
            queue->pending &= ~(1 << current);
      }
   }

   current = (queue->index + delay) % DELAY_QUEUE_LENGTH;
   member  = &queue->members[current];
   if (member->size == DELAY_QUEUE_CAPACITY)
      return;

   member->entries[member->size].address = address;
   member->entries[member->size++].value = value;

   queue->indices[address] = current;
   queue->pending         |= 1 << current;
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

   queue->pending = 0;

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
         if (member->entries[j].address >= sizeof(queue->indices))
         {
            delay_queue_reset(queue);
            return false;
         }
      }
      if (member->size)
         queue->pending |= 1 << i;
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
