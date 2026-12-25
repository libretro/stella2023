//============================================================================
//
// MM     MM  6666  555555  0000   2222
// MMMM MMMM 66  66 55     00  00 22  22
// MM MMM MM 66     55     00  00     22
// MM  M  MM 66666  55555  00  00  22222  --  "A 6502 Microprocessor Emulator"
// MM     MM 66  66     55 00  00 22
// MM     MM 66  66 55  55 00  00 22
// MM     MM  6666   5555   0000  222222
//
// Copyright (c) 1995-2024 by Bradford W. Mott, Stephen Anthony
// and the Stella Team
//
// See the file "License.txt" for information on usage and redistribution of
// this file, and for a DISCLAIMER OF ALL WARRANTIES.
//============================================================================

#ifndef DEVICE_HXX
#define DEVICE_HXX

class System;

#include "bspf.hxx"
#include "ConsoleTiming.hxx"
#include "Serializable.hxx"
#include "system.h"

/**
  Abstract base class for devices which can be attached to a 6502
  based system.

  @author  Bradford W. Mott
*/
class Device : public Serializable
{
  public:
    enum AccessType {
      NONE        = SYSTEM_ACCESS_NONE,
      REFERENCED  = SYSTEM_ACCESS_REFERENCED,
      VALID_ENTRY = SYSTEM_ACCESS_VALID_ENTRY,
      ROW   = SYSTEM_ACCESS_ROW,
      DATA  = SYSTEM_ACCESS_DATA,
      AUD   = SYSTEM_ACCESS_AUD,
      BCOL  = SYSTEM_ACCESS_BCOL,
      PCOL  = SYSTEM_ACCESS_PCOL,
      COL   = SYSTEM_ACCESS_COL,
      PGFX  = SYSTEM_ACCESS_PGFX,
      GFX   = SYSTEM_ACCESS_GFX,
      TCODE = SYSTEM_ACCESS_TCODE,
      CODE  = SYSTEM_ACCESS_CODE,
      HADDR = SYSTEM_ACCESS_HADDR,
      WRITE = SYSTEM_ACCESS_WRITE
    };
    using AccessFlags = uInt16;

    using AccessCounter = uInt32;

  public:
    Device();
    ~Device() override = default;

    /**
      The device as the system, which is written in C, sees it.
    */
    system_device_t* device() { return &myDevice; }

  public:
    /**
      Reset device to its power-on state.

      *DO NOT* call this method until the device has been attached to
      the System.  In fact, it should never be necessary to call this
      method directly at all.
    */
    virtual void reset() = 0;

    /**
      Notification method invoked by the system when the console type
      has changed.  It may be necessary to override this method for
      devices that want to know about console changes.

      @param timing  Enum representing the new console type
    */
    virtual void consoleChanged(ConsoleTiming timing) { }

    /**
      Install device in the specified system.  Invoked by the system
      when the device is attached to it.

      @param system The system the device should install itself in
    */
    virtual void install(System& system) = 0;

    /**
      Save the current state of this device to the given Serializer.

      @param out  The Serializer object to use
      @return  False on any errors, else true
    */
    virtual bool save(serializer_t* out) const override = 0;

    /**
      Load the current state of this device from the given Serializer.

      @param in  The Serializer object to use
      @return  False on any errors, else true
    */
    virtual bool load(serializer_t* in) override = 0;

  public:
    /**
      Get the byte at the specified address

      @return The byte at the specified address
    */
    virtual uInt8 peek(uInt16 address) = 0;

    /**
      Change the byte at the specified address to the given value

      @param address The address where the value should be stored
      @param value The value to be stored at the address

      @return  True if the poke changed the device address space, else false
    */
    virtual bool poke(uInt16 address, uInt8 value) { return false; }

  #ifdef DEBUGGER_SUPPORT
    /**
      Query the given address for its access flags

      @param address The address to modify
    */
    virtual AccessFlags getAccessFlags(uInt16 address) const { return AccessType::NONE; }

    /**
      Change the given address type to use the given access flags

      @param address The address to modify
      @param flags   A bitfield of AccessType directives for the given address
    */
    virtual void setAccessFlags(uInt16 address, AccessFlags flags) { }

    /**
      Increase the given address's access counter

      @param address The address to modify
    */
    virtual void increaseAccessCounter(uInt16 address, bool isWrite = false) { }

    /**
      Query the access counters

      @return  The access counters as comma separated string
    */
    virtual string getAccessCounters() const { return ""; }
  #endif

  protected:
    /// Pointer to the system the device is installed in or the null pointer
    System* mySystem{nullptr};

  private:
    system_device_t myDevice;

  private:
    // Following constructors and assignment operators not supported
    Device(const Device&) = delete;
    Device(Device&&) = delete;
    Device& operator=(const Device&) = delete;
    Device& operator=(Device&&) = delete;
};

#endif
