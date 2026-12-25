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

#include "Device.hxx"
#include "M6502.hxx"
#include "M6532.hxx"
#include "TIA.hxx"
#include "Cart.hxx"
#include "System.hxx"

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
Device::Device()
{
  // What the system calls ends up in the methods of the class
  myDevice.data = this;
  myDevice.peek = [] (void* self, uInt16 address) {
    return static_cast<Device*>(self)->peek(address);
  };
  myDevice.poke = [] (void* self, uInt16 address, uInt8 value) {
    return static_cast<Device*>(self)->poke(address, value);
  };
  myDevice.install = [] (void* self, system_t* system) {
    static_cast<Device*>(self)->install(*static_cast<System*>(system));
  };
  myDevice.reset = [] (void* self) {
    static_cast<Device*>(self)->reset();
  };
  myDevice.console_changed = [] (void* self, unsigned timing) {
    static_cast<Device*>(self)->consoleChanged(static_cast<ConsoleTiming>(timing));
  };
  myDevice.save = [] (void* self, serializer_t* out) {
    return static_cast<Device*>(self)->save(out);
  };
  myDevice.load = [] (void* self, serializer_t* in) {
    return static_cast<Device*>(self)->load(in);
  };
#ifdef DEBUGGER_SUPPORT
  myDevice.get_access_flags = [] (void* self, uInt16 address) {
    return static_cast<Device*>(self)->getAccessFlags(address);
  };
  myDevice.set_access_flags = [] (void* self, uInt16 address, AccessFlags flags) {
    static_cast<Device*>(self)->setAccessFlags(address, flags);
  };
  myDevice.increase_access_counter = [] (void* self, uInt16 address, bool isWrite) {
    static_cast<Device*>(self)->increaseAccessCounter(address, isWrite);
  };
#else
  myDevice.get_access_flags = nullptr;
  myDevice.set_access_flags = nullptr;
  myDevice.increase_access_counter = nullptr;
#endif
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
System::System(rng_t* random, M6502& m6502, M6532& m6532,
               TIA& mTIA, Cartridge& mCart)
{
  system_init(this, random, &m6502, &m6532, &mTIA, mCart.device());
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
M6502& System::m6502() const { return *static_cast<M6502*>(cpu); }
M6532& System::m6532() const { return *static_cast<M6532*>(riot); }
TIA& System::tia() const { return *static_cast<TIA*>(system_t::tia); }
Cartridge& System::cart() const {
  return *static_cast<Cartridge*>(static_cast<Device*>(system_t::cart->data));
}
