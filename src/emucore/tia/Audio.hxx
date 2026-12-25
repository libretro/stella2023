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

#ifndef TIA_AUDIO_HXX
#define TIA_AUDIO_HXX

class AudioQueue;

#include "bspf.hxx"
#include "AudioChannel.hxx"
#include "Serializable.hxx"

class Audio : public Serializable
{
  public:
    Audio();

    void reset();

  #ifdef __LIB_RETRO__
    /**
      The core has no audio queue.  The samples are written as stereo pairs,
      and lent to the frontend after each frame.
    */
    void setStereo(bool stereo) { myIsStereo = stereo; }

    /**
      Lends the samples generated since the last call, until the next frame
      is emulated.

      @param frames  The number of stereo pairs
    */
    Int16* takeFrame(uInt32& frames)
    {
      frames = mySampleIndex;
      mySampleIndex = 0;
      return myFrame.data();
    }
  #else
    void setAudioQueue(const shared_ptr<AudioQueue>& queue);
  #endif

    /**
      Enable/disable pushing audio samples. These are required for TimeMachine
      playback with sound.
    */
    void setAudioRewindMode(bool enable)
    {
    #ifdef GUI_SUPPORT
      myRewindMode = enable;
    #endif
    }

    FORCE_INLINE void tick();

    inline AudioChannel& channel0() { return myChannel0; }

    inline AudioChannel& channel1() { return myChannel1; }

    /**
      Serializable methods (see that class for more information).
    */
    bool save(serializer_t* out) const override;
    bool load(serializer_t* in) override;

  private:
    void phase1();
    void addSample(uInt8 sample0, uInt8 sample1);

  private:
  #ifdef __LIB_RETRO__
    // Two samples per scanline; a frame never gets near this many lines
    static constexpr uInt32 MAX_FRAMES = 2 * 1024;

    std::array<Int16, static_cast<size_t>(2) * MAX_FRAMES> myFrame;
    bool myIsStereo{false};
  #else
    shared_ptr<AudioQueue> myAudioQueue;
    Int16* myCurrentFragment{nullptr};
  #endif

    uInt8 myCounter{0};

    AudioChannel myChannel0;
    AudioChannel myChannel1;

    std::array<Int16, 0x1e + 1> myMixingTableSum;
    std::array<Int16, 0x0f + 1> myMixingTableIndividual;

    uInt32 mySampleIndex{0};
  #ifdef GUI_SUPPORT
    bool myRewindMode{false};
    mutable ByteArray mySamples;
  #endif

  private:
    Audio(const Audio&) = delete;
    Audio(Audio&&) = delete;
    Audio& operator=(const Audio&) = delete;
    Audio& operator=(Audio&&) = delete;
};

// ############################################################################
// Implementation
// ############################################################################

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void Audio::tick()
{
  switch (myCounter) {
    case 9:
    case 81:
      myChannel0.phase0();
      myChannel1.phase0();
      break;

    case 37:
    case 149:
      phase1();
      break;

    default:
      break;
  }

  if (++myCounter == 228) myCounter = 0;
}

#endif // TIA_AUDIO_HXX
