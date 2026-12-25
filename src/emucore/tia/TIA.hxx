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
  The TIA as a device of the system: the chip itself is the tia_t in core(),
  and everybody but the system talks to that. What is left here is what the
  chip needs from the C++ side of the emulator, until that side is gone:
  the controllers, the settings, the CPU.
*/
class TIA : public Device
{
  public:
    using ConsoleTimingProvider = std::function<ConsoleTiming()>;
    using onPhosphorCallback = std::function<void(bool)>;

    TIA(ConsoleIO& console, const ConsoleTimingProvider& timingProvider,
        Settings& settings, const onPhosphorCallback callback);
    ~TIA() override;

  public:
    tia_t* core() { return &myCore; }

    void reset() override;
    void install(System& system) override;
    uInt8 peek(uInt16 address) override { return tia_peek(&myCore, address); }
    bool poke(uInt16 address, uInt8 value) override
    {
      tia_poke(&myCore, address, value);
      return true;
    }
    bool save(serializer_t* out) const override { return tia_save(&myCore, out); }
    bool load(serializer_t* in) override { return tia_load(&myCore, in); }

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
    string getAccessCounters() const override;
  #endif // DEBUGGER_SUPPORT

  private:
    void createAccessArrays();
    void readConfig(tia_config_t& config) const;

  #ifdef DEBUGGER_SUPPORT
    Device::AccessFlags getAccessFlags(uInt16 address) const override;
    void setAccessFlags(uInt16 address, Device::AccessFlags flags) override;
    void increaseAccessCounter(uInt16 address, bool isWrite) override;
  #endif // DEBUGGER_SUPPORT

  private:
    ConsoleIO& myConsole;
    ConsoleTimingProvider myTimingProvider;
    Settings& mySettings;
    onPhosphorCallback myPhosphorCallback;

    mutable tia_t myCore;

    static constexpr uInt16
      TIA_SIZE = 0x40, TIA_MASK = TIA_SIZE - 1,
      TIA_READ_SIZE = 0x10, TIA_READ_MASK = TIA_READ_SIZE - 1,
      TIA_BIT = 0x080, TIA_DELAY = 2 * 2;

  #ifdef DEBUGGER_SUPPORT
    // The arrays containing information about every byte of TIA
    // indicating whether and how (RW) it is used.
    std::array<Device::AccessFlags, TIA_SIZE> myAccessBase;
    // The arrays containing information about every byte of TIA
    // indicating how often it is accessed (read and write).
    std::array<Device::AccessCounter, TIA_SIZE + TIA_READ_SIZE> myAccessCounter;
    // The array used to skip the first two TIA access trackings
    std::array<uInt8, TIA_SIZE> myAccessDelay;
  #endif // DEBUGGER_SUPPORT

  private:
    TIA() = delete;
    TIA(const TIA&) = delete;
    TIA(TIA&&) = delete;
    TIA& operator=(const TIA&) = delete;
    TIA& operator=(TIA&&) = delete;
};

#endif // TIA_TIA
