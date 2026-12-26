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

#ifndef EMULATION_WORKER_H
#define EMULATION_WORKER_H

#include <stdint.h>

#include <boolean.h>
#include <retro_atomic.h>
#include <retro_common_api.h>
#include <rthreads/retro_eventcount.h>

#include "emulation_timing.h"
#include "machine.h"

RETRO_BEGIN_DECLS

struct sthread;

/**
  Runs the emulation on a thread of its own while the main thread renders.

  Every emulation_worker_start() hands the worker a numbered run. The worker
  emulates one timeslice, and further ones at emulation speed for as long as the
  main thread is busy, until emulation_worker_stop() names the same run; it then
  retires the run. The three run numbers are all that is shared, each written by
  one side only, and an idle side parks on an eventcount. The machine, the
  result and the rest belong to the worker between the start and the retirement
  of the run, and to the main thread otherwise.

  Together with the main loop, which sleeps until the time of all that was
  emulated has passed, this keeps the emulation going even if rendering blocks,
  as the sound needs it.
*/
typedef struct emulation_worker
{
   /* The worker parks on the first, the main thread on the second */
   retro_eventcount_t wakeup;
   retro_eventcount_t retirement;
   struct sthread *thread;

   machine_t *machine;
   uint64_t cycles_per_second;
   uint64_t max_cycles;
   uint64_t min_cycles;
   uint64_t total_cycles;     /* of this run */
   dispatch_result_t result;

   /* Written by the main thread: the last run started and the last one stopped */
   retro_atomic_int_t started;
   retro_atomic_int_t stopped;
   /* Written by the worker: the last run retired */
   retro_atomic_int_t retired;
   retro_atomic_int_t quit;
} emulation_worker_t;

/* False if there can't be such a thread. It may not be moved in memory. */
bool emulation_worker_init(emulation_worker_t *worker);
void emulation_worker_free(emulation_worker_t *worker);

/* 'machine' is lent until the run is stopped, which returns the cycles that were
   emulated; 'result' is there then. */
void emulation_worker_start(emulation_worker_t *worker, const emulation_timing_t *timing,
      machine_t *machine);
uint64_t emulation_worker_stop(emulation_worker_t *worker);

RETRO_END_DECLS

#endif /* EMULATION_WORKER_H */
