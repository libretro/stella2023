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

#ifndef TIA_TIA
#define TIA_TIA

#include <functional>

#include "bspf.hxx"
#include "ConsoleIO.hxx"
#include "ConsoleTiming.hxx"
#include "Settings.hxx"
#include "Device.hxx"
#include "Control.hxx"
#include "System.hxx"
#include "tia.h"

class AudioQueue;
class DispatchResult;

/**
  The TIA as the classes that are still C++ see it: the tia_t itself, which
  everybody talks to directly, wired to the controllers and the settings.
*/
class TIA : public tia_t
{
  public:
    using ConsoleTimingProvider = std::function<ConsoleTiming()>;
    using onPhosphorCallback = std::function<void(bool)>;

    TIA(ConsoleIO& console, const ConsoleTimingProvider& timingProvider,
        Settings& settings, const onPhosphorCallback callback);
    ~TIA();

  public:
    tia_t* core() { return this; }

    uInt8 peek(uInt16 address) { return tia_peek(this, address); }
    bool poke(uInt16 address, uInt8 value)
    {
      tia_poke(this, address, value);
      return true;
    }

    /**
      Install TIA in the specified system and device.  Invoked by
      the system when the TIA is attached to it.  All devices
      which invoke this method take responsibility for chaining
      requests back to the TIA.
    */
    void installDelegate(System& system, Device& device);

    /**
      Bind to controllers.
    */
    void bindToControllers();

  #ifndef __LIB_RETRO__
    void setAudioQueue(const shared_ptr<AudioQueue>& audioQueue);
  #endif

    /**
      Run the CPU until a frame is complete or 'maxCycles' are used up, and
      have the chip catch up with it.
    */
    void update(DispatchResult& result, uInt64 maxCycles = 50000);
    void update(uInt64 maxCycles = 50000);

    /**
      Run the CPU to the end of the scanline, or for one instruction.
    */
    void updateScanline();
    void updateScanlineByStep();

  #ifdef DEBUGGER_SUPPORT
    string getAccessCounters() const;
  #endif // DEBUGGER_SUPPORT

  private:
    void readConfig(tia_config_t& config) const;

  private:
    ConsoleIO& myConsole;
    ConsoleTimingProvider myTimingProvider;
    Settings& mySettings;
    onPhosphorCallback myPhosphorCallback;

  private:
    TIA() = delete;
    TIA(const TIA&) = delete;
    TIA(TIA&&) = delete;
    TIA& operator=(const TIA&) = delete;
    TIA& operator=(TIA&&) = delete;
};

#endif // TIA_TIA
