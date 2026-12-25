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

#include "Console.hxx"
#include "Settings.hxx"
#include "Switches.hxx"
#include "System.hxx"
#include "Base.hxx"

#include "M6532.hxx"

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
M6532::M6532(const ConsoleIO& console, const Settings& settings)
  : myConsole{console},
    mySettings{settings}
{
  m6532_host_t h;

  h.data = this;
  h.config = [] (void* self, bool* console7800, bool* ramRandom) {
    const Settings& s = static_cast<M6532*>(self)->mySettings;
    const bool devSettings = s.getBool("dev.settings");

    *console7800 = s.getString(devSettings ? "dev.console" : "plr.console") == "7800";
    *ramRandom = s.getBool(devSettings ? "dev.ramrandom" : "plr.ramrandom");
  };
  h.reset_controllers = [] (void* self) {
    const ConsoleIO& io = static_cast<M6532*>(self)->myConsole;

    io.leftController().reset();
    io.rightController().reset();
  };
  h.update_inputs = [] (void* self) {
    const ConsoleIO& io = static_cast<M6532*>(self)->myConsole;

    io.leftController().update();
    io.rightController().update();
    io.switches().update();
  };
  h.pa7 = [] (void* self) {
    return static_cast<M6532*>(self)->myConsole.leftController()
        .getPin(Controller::DigitalPin::Four);
  };
  h.read_port_a = [] (void* self) {
    const ConsoleIO& io = static_cast<M6532*>(self)->myConsole;

    return static_cast<uInt8>((io.leftController().read() << 4) |
                               io.rightController().read());
  };
  h.read_port_b = [] (void* self) {
    return static_cast<M6532*>(self)->myConsole.switches().read();
  };
  h.write_port_a = [] (void* self, uInt8 ioport, bool swcha) {
    const ConsoleIO& io = static_cast<M6532*>(self)->myConsole;
    Controller& lport = io.leftController();
    Controller& rport = io.rightController();

    lport.write(Controller::DigitalPin::One,   ioport & 0b00010000);
    lport.write(Controller::DigitalPin::Two,   ioport & 0b00100000);
    lport.write(Controller::DigitalPin::Three, ioport & 0b01000000);
    lport.write(Controller::DigitalPin::Four,  ioport & 0b10000000);
    rport.write(Controller::DigitalPin::One,   ioport & 0b00000001);
    rport.write(Controller::DigitalPin::Two,   ioport & 0b00000010);
    rport.write(Controller::DigitalPin::Three, ioport & 0b00000100);
    rport.write(Controller::DigitalPin::Four,  ioport & 0b00001000);

    if(swcha)
    {
      lport.controlWrite(ioport);
      rport.controlWrite(ioport);
    }
  };

  m6532_init(this, &h);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void M6532::installDelegate(System& system, Device& device)
{
  m6532_install(this, &system);
  system_install_riot(&system, device.device());
}

#ifdef DEBUGGER_SUPPORT
// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
string M6532::getAccessCounters() const
{
  ostringstream out;

  out << "RAM reads:\n";
  for(uInt16 addr = 0x00; addr < M6532_RAM_SIZE; ++addr)
    out << Common::Base::HEX4 << (addr | 0x80) << ","
    << Common::Base::toString(ram_access_counter[addr], Common::Base::Fmt::_10_8) << ", ";
  out << "\n";
  out << "RAM writes:\n";
  for(uInt16 addr = 0x00; addr < M6532_RAM_SIZE; ++addr)
    out << Common::Base::HEX4 << (addr | 0x80) << ","
    << Common::Base::toString(ram_access_counter[M6532_RAM_SIZE + addr], Common::Base::Fmt::_10_8) << ", ";
  out << "\n";


  out << "Stack reads:\n";
  for(uInt16 addr = 0x00; addr < M6532_STACK_SIZE; ++addr)
    out << Common::Base::HEX4 << (addr | 0x180) << ","
    << Common::Base::toString(stack_access_counter[addr], Common::Base::Fmt::_10_8) << ", ";
  out << "\n";
  out << "Stack writes:\n";
  for(uInt16 addr = 0x00; addr < M6532_STACK_SIZE; ++addr)
    out << Common::Base::HEX4 << (addr | 0x180) << ","
    << Common::Base::toString(stack_access_counter[M6532_STACK_SIZE + addr], Common::Base::Fmt::_10_8) << ", ";
  out << "\n";

  out << "IO reads:\n";
  for(uInt16 addr = 0x00; addr < M6532_IO_SIZE; ++addr)
    out << Common::Base::HEX4 << (addr | 0x280) << ","
    << Common::Base::toString(io_access_counter[addr], Common::Base::Fmt::_10_8) << ", ";
  out << "\n";
  out << "IO writes:\n";
  for(uInt16 addr = 0x00; addr < M6532_IO_SIZE; ++addr)
    out << Common::Base::HEX4 << (addr | 0x280) << ","
    << Common::Base::toString(io_access_counter[M6532_IO_SIZE + addr], Common::Base::Fmt::_10_8) << ", ";
  out << "\n";

  return out.str();
}
#endif // DEBUGGER_SUPPORT
