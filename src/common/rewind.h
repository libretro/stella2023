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

#ifndef REWIND_H
#define REWIND_H

#include <stddef.h>
#include <stdint.h>

#include <boolean.h>
#include <retro_common_api.h>

#include "machine.h"
#include "serializer.h"
#include "settings.h"

RETRO_BEGIN_DECLS

/* How often a state is kept, and how far back they go: the names are those of
   the settings, the cycles those of NTSC */
typedef struct rewind_span
{
   const char *name;
   uint64_t cycles;
} rewind_span_t;

#define REWIND_NUM_INTERVALS 7
#define REWIND_NUM_HORIZONS  8
#define REWIND_MAX_STATES    1000
#define REWIND_TEXT_SIZE     400

extern const rewind_span_t rewind_intervals[REWIND_NUM_INTERVALS];
extern const rewind_span_t rewind_horizons[REWIND_NUM_HORIZONS];

typedef struct rewind_state
{
   serializer_t data;
   uint64_t cycles;     /* since the emulation has started */
   char message[256];   /* where it comes from */
} rewind_state_t;

/**
  States of the past, and those of the future after going back. A new one
  replaces all of the future.

  When there is no more room, one of them is dropped: so that the intervals
  between them grow the older they are, and all of them together reach back as
  far as the settings say.
*/
typedef struct rewind_buffer
{
   /* The states come first, in their order, and then what can be used again.
      Those that never were in use are NULL. */
   rewind_state_t **states;
   unsigned capacity;
   unsigned count;
   int current;         /* -1 if there are none */

   unsigned uncompressed;
   uint32_t interval;
   double factor;       /* by which the intervals grow */
   /* The last one was added while the game went on, which is in between then */
   bool is_between;
} rewind_buffer_t;

/* False if there is no memory; there is no room for any state then. */
bool rewind_init(rewind_buffer_t *rewind, const settings_t *settings);
void rewind_free(rewind_buffer_t *rewind);
void rewind_clear(rewind_buffer_t *rewind);

/* By the settings. All states are gone if there is room for another number of
   them. */
bool rewind_setup(rewind_buffer_t *rewind, const settings_t *settings);

/* Keep the state of the machine. With 'only_if_due' just after an interval. */
bool rewind_add(rewind_buffer_t *rewind, machine_t *machine, const char *message,
                bool only_if_due);

/* Go 'count' states back, or into the future, and say so in 'text' (of
   REWIND_TEXT_SIZE). Returns how many it were. */
unsigned rewind_back(rewind_buffer_t *rewind, machine_t *machine, unsigned count, char *text);
unsigned rewind_forward(rewind_buffer_t *rewind, machine_t *machine, unsigned count,
                        char *text);

/* All of them in a file; 'text' says what came out of it. */
bool rewind_save_all(const rewind_buffer_t *rewind, const char *path, char *text);
bool rewind_load_all(rewind_buffer_t *rewind, machine_t *machine, const char *path,
                     char *text);

#define rewind_at_first(rewind) ((rewind)->current <= 0)
#define rewind_at_last(rewind)  ((rewind)->current == (int)(rewind)->count - 1)
/* From 1 on, 0 if there are none */
#define rewind_position(rewind) ((unsigned)((rewind)->current + 1))

#define rewind_first_cycles(rewind) ((rewind)->count ? (rewind)->states[0]->cycles : 0)
#define rewind_current_cycles(rewind) \
   ((rewind)->current >= 0 ? (rewind)->states[(rewind)->current]->cycles : 0)
#define rewind_last_cycles(rewind) \
   ((rewind)->count ? (rewind)->states[(rewind)->count - 1]->cycles : 0)

/* A time in the unit that suits it, as "3 frames" */
void rewind_time_text(const machine_t *machine, int64_t cycles, char text[40]);

RETRO_END_DECLS

#endif /* REWIND_H */
