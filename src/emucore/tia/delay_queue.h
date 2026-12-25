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

#ifndef TIA_DELAY_QUEUE_H
#define TIA_DELAY_QUEUE_H

#include <stddef.h>
#include <stdint.h>

#include <boolean.h>
#include <retro_common_api.h>

#include "serializer.h"

RETRO_BEGIN_DECLS

/**
  Writes to TIA registers that take effect some color clocks later. There is
  one member for each of the next DELAY_QUEUE_LENGTH clocks; a register is
  queued at most once.
*/
#define DELAY_QUEUE_LENGTH   16
#define DELAY_QUEUE_CAPACITY 16

typedef struct delay_queue_entry
{
   uint8_t address;
   uint8_t value;
} delay_queue_entry_t;

typedef struct delay_queue_member
{
   delay_queue_entry_t entries[DELAY_QUEUE_CAPACITY];
   uint8_t size;
} delay_queue_member_t;

typedef struct delay_queue
{
   delay_queue_member_t members[DELAY_QUEUE_LENGTH];
   uint8_t indices[0xFF];  /* the member each register is queued in, or 0xFF */
   uint8_t index;          /* the member of the current color clock          */
} delay_queue_t;

/* Goes through what is queued, in the order it takes effect. */
typedef struct delay_queue_iterator
{
   const delay_queue_t *queue;
   uint8_t delay_cycle;
   uint8_t index;
} delay_queue_iterator_t;

void delay_queue_reset(delay_queue_t *queue);

/* 'delay' is below DELAY_QUEUE_LENGTH. */
void delay_queue_push(delay_queue_t *queue, uint8_t address, uint8_t value, uint8_t delay);

bool delay_queue_save(const delay_queue_t *queue, serializer_t *out);
bool delay_queue_load(delay_queue_t *queue, serializer_t *in);

/* How many bytes 'delay_queue_save' stays below its maximum; only what is
 * queued is written. */
size_t delay_queue_save_room(const delay_queue_t *queue);

void delay_queue_iterator_start(delay_queue_iterator_t *it, const delay_queue_t *queue);
bool delay_queue_iterator_next(delay_queue_iterator_t *it);

#define delay_queue_iterator_is_valid(it) ((it)->delay_cycle < DELAY_QUEUE_LENGTH)
#define delay_queue_iterator_entry(it) \
   (&(it)->queue->members[((it)->queue->index + (it)->delay_cycle) % DELAY_QUEUE_LENGTH] \
      .entries[(it)->index])

RETRO_END_DECLS

#endif
