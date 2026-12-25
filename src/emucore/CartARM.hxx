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

#ifndef CARTRIDGE_ARM_HXX
#define CARTRIDGE_ARM_HXX

#include "thumbulator.h"
#include "PlusROM.hxx"
#include "Cart.hxx"

/**
  Abstract base class for ARM carts.

  @author  Thomas Jentzsch
*/
class CartridgeARM : public Cartridge
{
  friend class CartridgeARMWidget;

  public:
    CartridgeARM(const Settings& settings, string_view md5);
    ~CartridgeARM() override;

    /**
      Reset device to its power-on state
    */
    void reset() override;

  protected:
    /**
      Notification method invoked by the system when the console type
      has changed.  We need this to inform the Thumbulator that the
      timing has changed.

      @param timing  Enum representing the new console type
    */
    void consoleChanged(ConsoleTiming timing) override;

    /**
      Save the current state of this cart to the given Serializer.

      @param out  The Serializer object to use
      @return  False on any errors, else true
    */
    bool save(serializer_t* out) const override;

    /**
      Load the current state of this cart from the given Serializer.

      @param in  The Serializer object to use
      @return  False on any errors, else true
    */
    bool load(serializer_t* in) override;

    /**
      Sets the initial state of the MAM mode
    */
    virtual void setInitialState();

    void enableCycleCount(bool enable) const { thumbulator_enable_cycle_count(myThumbEmulator, enable); }
    // Get number of memory accesses of last and last but one ARM runs.
    void updateCycles(int cycles);
  #ifdef DEBUGGER_SUPPORT
    const thumb_stats_t& stats() const { return myStats; }
    const thumb_stats_t& prevStats() const { return myPrevStats; }
    uInt32 cycles() const { return myCycles; }
    uInt32 prevCycles() const { return myPrevCycles; }
  #endif

    void incCycles(bool enable);
    void cycleFactor(double factor);
    double cycleFactor() const { return thumbulator_cycle_factor(myThumbEmulator); }
    thumb_chip_props_t setChipType(int chipType) {
      return thumbulator_set_chip_type(myThumbEmulator, chipType);
    }
    void lockMamMode(bool lock) { thumbulator_lock_mam_mode(myThumbEmulator, lock); }
    void setMamMode(enum thumb_mam mamMode) { thumbulator_set_mam_mode(myThumbEmulator, mamMode); }
    enum thumb_mam mamMode() const { return thumbulator_mam_mode(myThumbEmulator); }

    /**
      Set the callback for displaying messages
    */
    void setMessageCallback(const messageCallback& callback) override
    {
      Cartridge::setMessageCallback(callback);
      if(myPlusROM->isValid())
        myPlusROM->setMessageCallback(myMsgCallback);
    }

  protected:
    // Pointer to the Thumb ARM emulator object
    /**
      Create the ARM for a ROM and RAM image of the cart; its calls into the
      cart arrive at thumbCallback().
    */
    void createThumbulator(const uInt16* rom, uInt16* ram, uInt32 romSize,
                           uInt32 cBase, uInt32 cStart, uInt32 cStack,
                           const Settings& settings, enum thumb_configure configureFor);

    /**
      Run the ARM program, and stop the 6507 for good if it fails.

      @param irqDrivenAudio  Whether the program is called with audio interrupts on
    */
    void runThumbulator(uInt32 cycles, bool irqDrivenAudio);

    thumbulator_t* myThumbEmulator{nullptr};

    // Handle PlusROM functionality, if available
    unique_ptr<PlusROM> myPlusROM;

    // ARM code increases 6507 cycles
    bool myIncCycles{false};

    // Console clock rate
    double myClockRate{1193191.66666667};
  #ifdef DEBUGGER_SUPPORT
    thumb_stats_t myStats{0};
    thumb_stats_t myPrevStats{0};
    uInt32 myCycles{0};
    uInt32 myPrevCycles{0};
  #endif

  private:
    // Following constructors and assignment operators not supported
    CartridgeARM() = delete;
    CartridgeARM(const CartridgeARM&) = delete;
    CartridgeARM(CartridgeARM&&) = delete;
    CartridgeARM& operator=(const CartridgeARM&) = delete;
    CartridgeARM& operator=(CartridgeARM&&) = delete;
};

#endif
