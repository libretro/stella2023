//============================================================================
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
//============================================================================

#include "EmulationWorker.hxx"
#include "DispatchResult.hxx"
#include "TIA.hxx"
#include "Logger.hxx"

#include <rthreads/rthreads.h>

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
EmulationWorker::EmulationWorker()
{
  retro_atomic_int_init(&myStarted, 0);
  retro_atomic_int_init(&myStopped, 0);
  retro_atomic_int_init(&myRetired, 0);
  retro_atomic_int_init(&myQuit, 0);

  if(!retro_eventcount_init_lock_free(&myWakeup))
    throw runtime_error("failed to initialize emulation worker");

  if(retro_eventcount_init_lock_free(&myRetirement))
  {
    myThread = sthread_create(&EmulationWorker::threadMain, this);
    if(myThread) return;

    retro_eventcount_free(&myRetirement);
  }
  retro_eventcount_free(&myWakeup);
  throw runtime_error("failed to start emulation worker");
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
EmulationWorker::~EmulationWorker()
{
  // Also ends a run that was left behind by an exception on the main thread
  retro_atomic_store_release_int(&myStopped, retro_atomic_load_relaxed_int(&myStarted));
  retro_atomic_store_release_int(&myQuit, 1);
  retro_eventcount_notify(&myWakeup);

  sthread_join(myThread);

  retro_eventcount_free(&myRetirement);
  retro_eventcount_free(&myWakeup);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void EmulationWorker::start(uInt32 cyclesPerSecond, uInt64 maxCycles, uInt64 minCycles, DispatchResult* dispatchResult, TIA* tia)
{
  myTia = tia;
  myCyclesPerSecond = cyclesPerSecond;
  myMaxCycles = maxCycles;
  myMinCycles = minCycles;
  myDispatchResult = dispatchResult;
  myTotalCycles = 0;

  // The low 30 bits are plenty to tell two consecutive runs apart
  retro_atomic_store_release_int(&myStarted,
      (retro_atomic_load_relaxed_int(&myStarted) + 1) & 0x3fffffff);
  retro_eventcount_notify(&myWakeup);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
uInt64 EmulationWorker::stop()
{
  const int run = retro_atomic_load_relaxed_int(&myStarted);

  retro_atomic_store_release_int(&myStopped, run);
  retro_eventcount_notify(&myWakeup);

  while(retro_atomic_load_acquire_int(&myRetired) != run)
  {
    const int key = retro_eventcount_prepare_wait(&myRetirement);

    if(retro_atomic_load_acquire_int(&myRetired) == run)
    {
      retro_eventcount_cancel_wait(&myRetirement);
      break;
    }
    retro_eventcount_commit_wait(&myRetirement, key);
  }

  if(myPendingException)
  {
    const std::exception_ptr ex = myPendingException;

    myPendingException = nullptr;
    std::rethrow_exception(ex);
  }

  return myTotalCycles;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void EmulationWorker::threadMain(void* self)
{
  static_cast<EmulationWorker*>(self)->work();
  retro_eventcount_thread_cleanup();
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void EmulationWorker::work()
{
  int run = 0;

  for(;;)
  {
    int next = retro_atomic_load_acquire_int(&myStarted);

    if(next == run)
    {
      const int key = retro_eventcount_prepare_wait(&myWakeup);

      if(retro_atomic_load_acquire_int(&myQuit))
      {
        retro_eventcount_cancel_wait(&myWakeup);
        return;
      }

      next = retro_atomic_load_acquire_int(&myStarted);
      if(next == run)
      {
        retro_eventcount_commit_wait(&myWakeup, key);
        continue;
      }
      retro_eventcount_cancel_wait(&myWakeup);
    }

    run = next;

    try
    {
      emulate(run);
    }
    catch(...)
    {
      myPendingException = std::current_exception();
    }

    retro_atomic_store_release_int(&myRetired, run);
    retro_eventcount_notify(&myRetirement);
  }
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void EmulationWorker::emulate(int run)
{
  for(;;)
  {
    uInt64 cycles = 0;

    do
    {
      myTia->update(*myDispatchResult, cycles > 0 ? myMinCycles - cycles : myMaxCycles);
      cycles += myDispatchResult->getCycles();
    }
    while(cycles < myMinCycles && myDispatchResult->getStatus() == DispatchResult::Status::ok);

    myTotalCycles += cycles;

    // Go on only if the main thread is still busy once the timeslice has passed
    if(myDispatchResult->getStatus() != DispatchResult::Status::ok ||
       waitForStop(run, static_cast<Int64>(cycles * 1000000 / myCyclesPerSecond)))
      return;

    Logger::debug("Frame dropped!");
  }
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
bool EmulationWorker::waitForStop(int run, Int64 microseconds)
{
  for(;;)
  {
    const int key = retro_eventcount_prepare_wait(&myWakeup);

    if(retro_atomic_load_acquire_int(&myStopped) == run)
    {
      retro_eventcount_cancel_wait(&myWakeup);
      return true;
    }

    // Only stopping a run notifies the worker while it is in one
    if(!retro_eventcount_commit_wait_timeout(&myWakeup, key, microseconds))
      return retro_atomic_load_acquire_int(&myStopped) == run;
  }
}
