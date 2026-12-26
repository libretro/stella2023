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

#include "FrameBuffer.hxx"
#include "FSNode.hxx"
#include "OSystem.hxx"
#include "Settings.hxx"
#include "sound.h"
#include "eeprom.h"
#include "serial_port.h"
#include "Control.hxx"


// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
Controller::Controller(controller_t* core)
  : myCore{core}
{
  if(type() == CONTROLLER_QUAD_TARI)
  {
    myFirst  = make_unique<Controller>(controller_attached(myCore, 0));
    mySecond = make_unique<Controller>(controller_attached(myCore, 1));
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

  string eepromFile(void* data, controller_type type)
  {
    FSNode file = osystem(data).nvramDir();
    file /= type == CONTROLLER_ATARIVOX ? "atarivox_eeprom.dat" : "savekey_eeprom.dat";
    return file.getPath();
  }
} // namespace

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
controller_host_t Controller::host(const OSystem& os)
{
  controller_host_t h{};

  h.data = const_cast<OSystem*>(&os);

  h.message = [] (void* data, const char* text, bool force) {
    if(force || settings_mode_get_bool(osystem(data).settings().core(), "extaccess"))
      osystem(data).frameBuffer().showTextMessage(text);
  };

  h.play_wav = [] (void* data, const char* file, uint32_t position, uint32_t length) {
    sound_play_wav(osystem(data).sound(),
        (osystem(data).baseDir().getPath() + file).c_str(), position, length);
  };
  h.stop_wav = [] (void* data) { sound_stop_wav(osystem(data).sound()); };
  h.wav_size = [] (void* data) -> uint32_t { return sound_wav_size(osystem(data).sound()); };
  h.file_exists = [] (void* data, const char* file) {
    return FSNode(osystem(data).baseDir().getPath() + file).exists();
  };

  h.picture = [] (void* data, int rect[4]) {
    const Common::Rect& image = osystem(data).frameBuffer().imageRect();
    rect[0] = image.x();
    rect[1] = image.y();
    rect[2] = image.w();
    rect[3] = image.h();
  };

  h.serial_open  = serial_port_open;
  h.serial_close = serial_port_close;
  h.serial_cts   = serial_port_cts;
  h.serial_read  = serial_port_read;
  h.serial_write = serial_port_write;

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

  return h;
}
