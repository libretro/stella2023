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

/*
 * This class is the core of stella's scheduling. Scheduling is a two step process
 * that is shared between the main loop in OSystem and this class.
 *
 * In emulation mode (as opposed to debugger, menu, etc.), each iteration of the main loop
 * instructs the emulation worker to start emulation on a separate thread and then proceeds
 * to render the last frame produced by the TIA (if any). After the frame has been rendered,
 * the worker is stopped, and the main thread sleeps until the time allotted to the emulation
 * timeslice (as calculated from the 6507 cycles that have passed) has been reached. After
 * that, it iterates.
 *
 * The emulation worker does its own microscheduling. After emulating a timeslice, it sleeps
 * until either the allotted time is up or it has been signalled to stop. If the time is up
 * without being signalled, the worker will emulate another timeslice, etc.
 *
 * In combination, the scheduling in the main loop and the microscheduling in the worker
 * ensure that the emulation continues to run even if rendering blocks, ensuring the real
 * time scheduling required for cycle exact audio to work.
 */

#ifndef EMULATION_WORKER_HXX
#define EMULATION_WORKER_HXX

#include <exception>

#include <retro_atomic.h>
#include <rthreads/retro_eventcount.h>

#include "bspf.hxx"
#include "machine.h"
#include "machine.h"

struct sthread;

/**
  Runs the emulation on a thread of its own while the main thread renders.

  Every start() hands the worker a numbered run. The worker emulates one
  timeslice, and further ones at emulation speed for as long as the main thread
  is busy, until stop() names the same run; it then retires the run. The three
  run numbers are all that is shared, each written by one side only, and an
  idle side parks on an eventcount. The run parameters and results belong to
  the worker between start() and the retirement of the run, and to the main
  thread otherwise.
*/
class EmulationWorker
{
  public:

    /**
      The constructor starts the worker thread.
     */
    EmulationWorker();

    /**
      The destructor signals quit to the worker and joins.
     */
    ~EmulationWorker();

    /**
      Wake up the worker and start emulation with the specified parameters.
     */
    void start(uInt32 cyclesPerSecond, uInt64 maxCycles, uInt64 minCycles, dispatch_result_t* dispatchResult, machine_t* machine);

    /**
      Stop emulation and return the number of 6507 cycles emulated. An exception
      that occurred on the worker is passed on from here.
     */
    uInt64 stop();

  private:

    /**
      The thread entry point.
     */
    static void threadMain(void* self);

    /**
      Wait for runs and emulate them until told to quit.
     */
    void work();

    /**
      Emulate one run.
     */
    void emulate(int run);

    /**
      Park until the main thread stops the run or the time is up.

      @return  True if the run has been stopped
     */
    bool waitForStop(int run, Int64 microseconds);

  private:

    // The worker parks on the first, the main thread on the second
    retro_eventcount_t myWakeup;
    retro_eventcount_t myRetirement;

    struct sthread* myThread{nullptr};

    // Any exception on the worker is saved here to be rethrown on the main thread.
    std::exception_ptr myPendingException;

    // Emulation parameters
    machine_t* myMachine{nullptr};
    dispatch_result_t* myDispatchResult{nullptr};
    uInt64 myCyclesPerSecond{0};
    uInt64 myMaxCycles{0};
    uInt64 myMinCycles{0};

    // Total number of cycles during this run
    uInt64 myTotalCycles{0};

    // Written by the main thread: the last run started and the last one stopped
    retro_atomic_int_t myStarted;
    retro_atomic_int_t myStopped;
    // Written by the worker: the last run retired
    retro_atomic_int_t myRetired;
    retro_atomic_int_t myQuit;

  private:

    EmulationWorker(const EmulationWorker&) = delete;

    EmulationWorker(EmulationWorker&&) = delete;

    EmulationWorker& operator=(const EmulationWorker&) = delete;

    EmulationWorker& operator=(EmulationWorker&&) = delete;
};

#endif // EMULATION_WORKER_HXX
