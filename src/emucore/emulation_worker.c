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

#include <rthreads/rthreads.h>

#include "emulation_worker.h"
#include "logger.h"

/* Park until the main thread stops the run or the time is up; true if it has
   been stopped */
static bool wait_for_stop(emulation_worker_t *worker, int run, int64_t microseconds)
{
   for (;;)
   {
      const int key = retro_eventcount_prepare_wait(&worker->wakeup);

      if (retro_atomic_load_acquire_int(&worker->stopped) == run)
      {
         retro_eventcount_cancel_wait(&worker->wakeup);
         return true;
      }

      /* Only stopping a run notifies the worker while it is in one */
      if (!retro_eventcount_commit_wait_timeout(&worker->wakeup, key, microseconds))
         return retro_atomic_load_acquire_int(&worker->stopped) == run;
   }
}

static void emulate(emulation_worker_t *worker, int run)
{
   dispatch_result_t *result = &worker->result;

   for (;;)
   {
      uint64_t cycles = 0;

      do
      {
         machine_run(worker->machine, result,
               cycles > 0 ? worker->min_cycles - cycles : worker->max_cycles);
         cycles += result->cycles;
      } while (cycles < worker->min_cycles && result->status == DISPATCH_OK);

      worker->total_cycles += cycles;

      /* Go on only if the main thread is still busy once the timeslice has
         passed */
      if (result->status != DISPATCH_OK || wait_for_stop(worker, run,
               (int64_t)(cycles * 1000000 / worker->cycles_per_second)))
         return;

      logger_debug("Frame dropped!");
   }
}

/* Wait for runs and emulate them until told to quit */
static void work(emulation_worker_t *worker)
{
   int run = 0;

   for (;;)
   {
      int next = retro_atomic_load_acquire_int(&worker->started);

      if (next == run)
      {
         const int key = retro_eventcount_prepare_wait(&worker->wakeup);

         if (retro_atomic_load_acquire_int(&worker->quit))
         {
            retro_eventcount_cancel_wait(&worker->wakeup);
            return;
         }

         next = retro_atomic_load_acquire_int(&worker->started);
         if (next == run)
         {
            retro_eventcount_commit_wait(&worker->wakeup, key);
            continue;
         }
         retro_eventcount_cancel_wait(&worker->wakeup);
      }

      run = next;
      emulate(worker, run);

      retro_atomic_store_release_int(&worker->retired, run);
      retro_eventcount_notify(&worker->retirement);
   }
}

static void thread_main(void *worker)
{
   work((emulation_worker_t*)worker);
   retro_eventcount_thread_cleanup();
}

bool emulation_worker_init(emulation_worker_t *worker)
{
   memset(worker, 0, sizeof(*worker));
   retro_atomic_int_init(&worker->started, 0);
   retro_atomic_int_init(&worker->stopped, 0);
   retro_atomic_int_init(&worker->retired, 0);
   retro_atomic_int_init(&worker->quit, 0);

   if (!retro_eventcount_init_lock_free(&worker->wakeup))
      return false;
   if (retro_eventcount_init_lock_free(&worker->retirement))
   {
      if ((worker->thread = sthread_create(thread_main, worker)))
         return true;
      retro_eventcount_free(&worker->retirement);
   }
   retro_eventcount_free(&worker->wakeup);
   return false;
}

void emulation_worker_free(emulation_worker_t *worker)
{
   if (!worker->thread)
      return;

   /* Also ends a run that was left behind by an exception on the main thread */
   retro_atomic_store_release_int(&worker->stopped,
         retro_atomic_load_relaxed_int(&worker->started));
   retro_atomic_store_release_int(&worker->quit, 1);
   retro_eventcount_notify(&worker->wakeup);

   sthread_join(worker->thread);
   worker->thread = NULL;

   retro_eventcount_free(&worker->retirement);
   retro_eventcount_free(&worker->wakeup);
}

void emulation_worker_start(emulation_worker_t *worker, const emulation_timing_t *timing,
      machine_t *machine)
{
   worker->machine           = machine;
   worker->cycles_per_second = timing->cycles_per_second;
   worker->max_cycles        = timing->max_cycles_per_timeslice;
   worker->min_cycles        = timing->min_cycles_per_timeslice;
   worker->total_cycles      = 0;

   /* The low 30 bits are plenty to tell two consecutive runs apart */
   retro_atomic_store_release_int(&worker->started,
         (retro_atomic_load_relaxed_int(&worker->started) + 1) & 0x3fffffff);
   retro_eventcount_notify(&worker->wakeup);
}

uint64_t emulation_worker_stop(emulation_worker_t *worker)
{
   const int run = retro_atomic_load_relaxed_int(&worker->started);

   retro_atomic_store_release_int(&worker->stopped, run);
   retro_eventcount_notify(&worker->wakeup);

   while (retro_atomic_load_acquire_int(&worker->retired) != run)
   {
      const int key = retro_eventcount_prepare_wait(&worker->retirement);

      if (retro_atomic_load_acquire_int(&worker->retired) == run)
      {
         retro_eventcount_cancel_wait(&worker->retirement);
         break;
      }
      retro_eventcount_commit_wait(&worker->retirement, key);
   }
   return worker->total_cycles;
}
