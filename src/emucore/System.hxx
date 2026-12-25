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

#ifndef SYSTEM_HXX
#define SYSTEM_HXX

class M6502;
class M6532;
class TIA;
class Cartridge;

#include "bspf.hxx"
#include "Device.hxx"
#include "rng.h"
#include "system.h"

/**
  The system as the classes that are still C++ see it: the system_t itself,
  with the names its methods used to have. Nothing is added to it, so a
  system_t that was created as a System can be used as one.

  @author  Bradford W. Mott
*/
class System : public system_t
{
  public:
    /**
      Create a new system with an addressing space of 2^13 bytes and
      pages of 2^6 bytes.
    */
    System(rng_t* random, M6502& m6502, M6532& m6532,
           TIA& mTIA, Cartridge& mCart);

    // Mask to apply to an address before accessing memory
    static constexpr uInt16 ADDRESS_MASK = SYSTEM_ADDRESS_MASK;

    // Amount to shift an address by to determine what page it's on
    static constexpr uInt16 PAGE_SHIFT = SYSTEM_PAGE_SHIFT;

    // Size of a page
    static constexpr uInt16 PAGE_SIZE = SYSTEM_PAGE_SIZE;

    // Mask to apply to an address to obtain its page offset
    static constexpr uInt16 PAGE_MASK = SYSTEM_PAGE_MASK;

    // Number of pages in the system
    static constexpr uInt16 NUM_PAGES = SYSTEM_NUM_PAGES;

  public:
    void initialize() { system_initialize(this); }

    void reset(bool autodetect = false) { system_reset(this, autodetect); }

  public:
    M6502& m6502() const;
    M6532& m6532() const;
    TIA& tia() const;
    Cartridge& cart() const { return myCart; }

    rng_t* randGenerator() const { return rng; }

  public:
    uInt64 cycles() const { return system_t::cycles; }

    void incrementCycles(uInt32 amount) { system_t::cycles += amount; }

    void consoleChanged(ConsoleTiming timing) {
      system_console_changed(this, static_cast<unsigned>(timing));
    }

    bool autodetectMode() const { return autodetect; }

  public:
    uInt8 getDataBusState() const { return data_bus_state; }

    uInt8 peek(uInt16 address, Device::AccessFlags flags = Device::NONE) {
      return system_peek(this, address, flags);
    }

    void poke(uInt16 address, uInt8 value, Device::AccessFlags flags = Device::NONE) {
      system_poke(this, address, value, flags);
    }

    void lockDataBus()   { data_bus_locked = true;  }
    void unlockDataBus() { data_bus_locked = false; }

  #ifdef DEBUGGER_SUPPORT
    Device::AccessFlags getAccessFlags(uInt16 address) const {
      return system_get_access_flags(this, address);
    }
    void setAccessFlags(uInt16 address, Device::AccessFlags flags) const {
      system_set_access_flags(this, address, flags);
    }
    void increaseAccessCounter(uInt16 address, bool isWrite) const {
      system_increase_access_counter(this, address, isWrite);
    }
  #endif

  public:
    enum PageAccessType : uInt8 {
      READ      = SYSTEM_PAGE_READ,
      WRITE     = SYSTEM_PAGE_WRITE,
      READWRITE = SYSTEM_PAGE_READWRITE
    };

    struct PageAccess : system_page_access_t
    {
      PageAccess() {
        direct_peek_base = direct_poke_base = nullptr;
        rom_access_base = nullptr;
        rom_peek_counter = rom_poke_counter = nullptr;
        device = nullptr;
        type = READ;
      }
      PageAccess(Device* dev, PageAccessType access) : PageAccess() {
        device = dev->device();
        type = access;
      }
    };

    void setPageAccess(uInt16 addr, const PageAccess& access) {
      page_access_table[system_page_of(addr)] = access;
    }

    const PageAccess& getPageAccess(uInt16 addr) const {
      return static_cast<const PageAccess&>(page_access_table[system_page_of(addr)]);
    }

    PageAccessType getPageAccessType(uInt16 addr) const {
      return static_cast<PageAccessType>(page_access_table[system_page_of(addr)].type);
    }

    void setDirtyPage(uInt16 addr) { system_set_dirty_page(this, addr); }

    bool isPageDirty(uInt16 start_addr, uInt16 end_addr) const {
      return system_is_page_dirty(this, start_addr, end_addr);
    }

    void clearDirtyPages() { system_clear_dirty_pages(this); }

    bool save(serializer_t* out) { return system_save(this, out); }

    bool load(serializer_t* in) { return system_load(this, in); }

  private:
    // What the system calls may be a C part of it
    Cartridge& myCart;

  private:
    // Following constructors and assignment operators not supported
    System() = delete;
    System(const System&) = delete;
    System(System&&) = delete;
    System& operator=(const System&) = delete;
    System& operator=(System&&) = delete;
};

#endif
