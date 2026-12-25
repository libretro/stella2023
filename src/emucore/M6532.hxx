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

#ifndef M6532_HXX
#define M6532_HXX

class ConsoleIO;
class RiotDebug;
class System;
class Settings;

#include "bspf.hxx"
#include "Device.hxx"
#include "m6532.h"

/**
  The RIOT as the classes that are still C++ see it: the m6532_t itself with
  the names its methods used to have, wired to the controllers, the console
  switches and the settings.

  @author  Bradford W. Mott and Stephen Anthony
*/
class M6532 : public m6532_t
{
  public:
    /**
      Create a new 6532 for the specified console

      @param console  The console the 6532 is associated with
      @param settings The settings used by the system
    */
    M6532(const ConsoleIO& console, const Settings& settings);

   public:
    void reset() { m6532_reset(this); }

    /**
      Update the entire digital and analog pin state of ports A and B.
    */
    void update() { m6532_update(this); }

    /**
      Install 6532 in the specified system and device.  All devices
      which invoke this method take responsibility for chaining
      requests back to the 6532.
    */
    void installDelegate(System& system, Device& device);

    uInt8 peek(uInt16 address) { return m6532_peek(this, address); }
    bool poke(uInt16 address, uInt8 value) { return m6532_poke(this, address, value); }

    void updateEmulation() { m6532_update_emulation(this); }

    const uInt8* getRAM() const { return ram; }

  #ifdef DEBUGGER_SUPPORT
    /**
      Query the access counters

      @return  The access counters as comma separated string
    */
    string getAccessCounters() const;

    uInt8 intim() { return m6532_intim(this); }
    uInt8 timint() { return m6532_timint(this); }
    Int32 intimClocks() { return m6532_intim_clocks(this); }
    uInt32 timerClocks() const { return m6532_timer_clocks(this); }
  #endif

  private:
    // Reference to the console
    const ConsoleIO& myConsole;

    // Reference to the settings
    const Settings& mySettings;

  private:
    // Following constructors and assignment operators not supported
    M6532() = delete;
    M6532(const M6532&) = delete;
    M6532(M6532&&) = delete;
    M6532& operator=(const M6532&) = delete;
    M6532& operator=(M6532&&) = delete;
};

#endif
