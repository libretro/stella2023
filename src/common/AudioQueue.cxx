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

#include "AudioQueue.hxx"
#include "logger.h"

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
AudioQueue::AudioQueue(uInt32 fragmentSize, uInt32 capacity, bool isStereo)
  : myFragmentSize{fragmentSize},
    myIsStereo{isStereo}
{
  const size_t bytes = static_cast<size_t>(fragmentSize) * (isStereo ? 4 : 2);

  while(mySlotSize < bytes)
    mySlotSize <<= 1;

  // One slot more for each side to work on
  const size_t ringSize = mySlotSize * (static_cast<size_t>(capacity) + 2);

  if(!retro_spsc_init(&myRing, ringSize))
    throw runtime_error("failed to allocate audio queue");

  myRing.capacity = ringSize;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
AudioQueue::~AudioQueue()
{
  retro_spsc_free(&myRing);

  if(myOverflows)
    logger_info(("audio buffer overflow, fragments dropped: " +
                 std::to_string(myOverflows)).c_str());
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
uInt32 AudioQueue::size() const
{
  return static_cast<uInt32>(retro_spsc_read_avail(&myRing) / mySlotSize) -
      (myIsHeld ? 1 : 0);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
bool AudioQueue::isStereo() const
{
  return myIsStereo;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
uInt32 AudioQueue::fragmentSize() const
{
  return myFragmentSize;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
Int16* AudioQueue::enqueue(Int16* fragment)
{
  void* slot = nullptr;

  if(fragment)
  {
    // Without room for another slot behind this one, fill it again
    if(retro_spsc_write_avail(&myRing) < 2 * mySlotSize)
    {
      if(!myIgnoreOverflows) ++myOverflows;
      return fragment;
    }
    retro_spsc_write_end(&myRing, mySlotSize);
  }

  if(!retro_spsc_write_reserve(&myRing, &slot, mySlotSize))
    throw runtime_error("no audio fragment available");

  return static_cast<Int16*>(slot);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
Int16* AudioQueue::dequeue(Int16* fragment)
{
  const void* slot = nullptr;

  if(size() == 0) return nullptr;

  closeSink(fragment);
  retro_spsc_read_begin(&myRing, &slot);
  myIsHeld = true;

  return static_cast<Int16*>(const_cast<void*>(slot));
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void AudioQueue::closeSink(Int16* fragment)
{
  if(fragment && myIsHeld)
  {
    retro_spsc_read_end(&myRing, mySlotSize);
    myIsHeld = false;
  }
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void AudioQueue::ignoreOverflows(bool shouldIgnoreOverflows)
{
  myIgnoreOverflows = shouldIgnoreOverflows;
}
