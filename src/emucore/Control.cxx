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

#include <fstream>

#include "Console.hxx"
#include "ctrl_savekey.h"
#include "FrameBuffer.hxx"
#include "FSNode.hxx"
#include "MediaFactory.hxx"
#include "OSystem.hxx"
#include "SerialPort.hxx"
#include "Settings.hxx"
#include "Sound.hxx"
#include "Switches.hxx"
#include "Control.hxx"

#ifdef __LIB_RETRO__
extern uint8_t* libretro_lend_save_ram();
#endif

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
Controller::Controller(const controller_config_t& config)
  : myCore{controller_new(&config)},
    myIsOwner{true}
{
  if(!myCore)
    throw std::bad_alloc();

  if(type() == CONTROLLER_QUAD_TARI)
  {
    myFirst.reset(new Controller(controller_attached(myCore, 0)));
    mySecond.reset(new Controller(controller_attached(myCore, 1)));
  }
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
Controller::~Controller()
{
  if(myIsOwner)
    controller_delete(myCore);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void Controller::close()
{
  if(hasEEPROM())
    savekey_close(myCore);
  else if(type() == CONTROLLER_QUAD_TARI)
  {
    myFirst->close();
    mySecond->close();
  }
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
string Controller::about(bool swappedPorts) const
{
  return name() + " in "
    + ((jack() == CONTROLLER_JACK_LEFT) != swappedPorts ? "left port" : "right port")
    + (myCore->about ? myCore->about : "");
}

namespace {
  const OSystem& osystem(void* data)  { return *static_cast<const OSystem*>(data); }
  SerialPort& serialPort(void* port)  { return *static_cast<SerialPort*>(port); }

#ifndef __LIB_RETRO__
  string eepromFile(void* data, controller_type type)
  {
    FSNode file = osystem(data).nvramDir();
    file /= type == CONTROLLER_ATARIVOX ? "atarivox_eeprom.dat" : "savekey_eeprom.dat";
    return file.getPath();
  }
#endif
} // namespace

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
controller_host_t Controller::host(const OSystem& os)
{
  controller_host_t h{};

  h.data = const_cast<OSystem*>(&os);

  h.message = [] (void* data, const char* text, bool force) {
    const Settings& settings = osystem(data).settings();
    if(force || settings.getBool(settings.getBool("dev.settings")
        ? "dev.extaccess" : "plr.extaccess"))
      osystem(data).frameBuffer().showTextMessage(text);
  };

  h.play_wav = [] (void* data, const char* file, uint32_t position, uint32_t length) {
    osystem(data).sound().playWav(osystem(data).baseDir().getPath() + file, position, length);
  };
  h.stop_wav = [] (void* data) { osystem(data).sound().stopWav(); };
  h.wav_size = [] (void* data) -> uint32_t { return osystem(data).sound().wavSize(); };
  h.file_exists = [] (void* data, const char* file) {
    return FSNode(osystem(data).baseDir().getPath() + file).exists();
  };
  h.switches = [] (void* data) -> unsigned {
    if(!osystem(data).hasConsole())
      return 0;
    const Switches& switches = osystem(data).console().switches();
    return CONTROLLER_SWITCHES_VALID
      | (switches.tvColor()          ? CONTROLLER_SWITCH_COLOR   : 0)
      | (switches.leftDifficultyA()  ? CONTROLLER_SWITCH_LEFT_A  : 0)
      | (switches.rightDifficultyA() ? CONTROLLER_SWITCH_RIGHT_A : 0);
  };

  h.picture = [] (void* data, int rect[4]) {
    const Common::Rect& image = osystem(data).frameBuffer().imageRect();
    rect[0] = image.x();
    rect[1] = image.y();
    rect[2] = image.w();
    rect[3] = image.h();
  };

  h.serial_open = [] (void*, const char* name, bool* opened) -> void* {
    unique_ptr<SerialPort> port = MediaFactory::createSerialPort();
    *opened = port->openPort(name);
    return port.release();
  };
  h.serial_close = [] (void* port) { delete &serialPort(port); };
  h.serial_cts   = [] (void* port) { return serialPort(port).isCTS(); };
  h.serial_read  = [] (void* port, uint8_t* value) { return serialPort(port).readByte(*value); };
  h.serial_write = [] (void* port, uint8_t value) { serialPort(port).writeByte(value); };

#ifdef __LIB_RETRO__
  // The frontend loads and saves this memory, so no file is involved
  h.eeprom_lend = [] (void*) -> uint8_t* { return libretro_lend_save_ram(); };
#else
  h.eeprom_read = [] (void* data, controller_type type, uint8_t* contents) {
    std::ifstream in(eepromFile(data, type), std::ios::binary | std::ios::ate);

    // Only a complete one is valid
    return in && in.tellg() == std::streampos(EEPROM_SIZE) && in.seekg(0)
        && in.read(reinterpret_cast<char*>(contents), EEPROM_SIZE);
  };
  h.eeprom_write = [] (void* data, controller_type type, const uint8_t* contents) {
    std::ofstream out(eepromFile(data, type), std::ios::binary);

    if(!out.write(reinterpret_cast<const char*>(contents), EEPROM_SIZE))
      cerr << "ERROR writing the EEPROM of a SaveKey or AtariVox\n";
  };
#endif

  return h;
}
