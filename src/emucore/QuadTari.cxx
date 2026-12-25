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

#include "OSystem.hxx"
#include "EventHandler.hxx"
#include "Console.hxx"
#include "System.hxx"
#include "TIA.hxx"
#include "FrameBuffer.hxx"
#include "rom_detect.h"
#include "Cart.hxx"
#include "AtariVox.hxx"
#include "Driving.hxx"
#include "Joystick.hxx"
#include "Paddles.hxx"
#include "SaveKey.hxx"
#include "serializer.h"
#include "QuadTari.hxx"

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
QuadTari::QuadTari(controller_jack jack, const OSystem& osystem, const System& system,
                   const Properties& properties, Cartridge& cart)
  : Controller(jack, osystem.eventHandler().event(), system,
               CONTROLLER_QUAD_TARI),
    myOSystem{osystem},
    myProperties{properties}
{
  controller_type firstType, secondType;
  string first, second;

  if(jack == CONTROLLER_JACK_LEFT)
  {
    first = properties.get(PropType::Controller_Left1);
    second = properties.get(PropType::Controller_Left2);
  }
  else
  {
    first = properties.get(PropType::Controller_Right1);
    second = properties.get(PropType::Controller_Right2);
  }
  firstType = controller_type_from_prop(first.c_str());
  secondType = controller_type_from_prop(second.c_str());

  // Autodetect QuadTari controllers:
  // This will detect the same controller for 1st and 2nd controller
  size_t size = 0;
  const ByteBuffer& image = cart.getImage(size);

  if(image != nullptr && size != 0)
  {
    if(firstType == CONTROLLER_UNKNOWN || secondType == CONTROLLER_UNKNOWN)
    {
      controller_type autodetected = CONTROLLER_UNKNOWN;
      autodetected = rom_detect_controller(image.get(), size, autodetected,
          jack, myOSystem.settings().getBool("rominfo"), true);

      if(firstType == CONTROLLER_UNKNOWN)
        firstType = autodetected;
      if(secondType == CONTROLLER_UNKNOWN)
        secondType = autodetected;
    }
  }

  myFirstController = addController(firstType, false);
  mySecondController = addController(secondType, true);

  // QuadTari auto detection setting
  setPin(AnalogPin::Five, analog_connect_to_vcc(0));
  setPin(AnalogPin::Nine, analog_connect_to_ground(0));
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
unique_ptr<Controller> QuadTari::addController(const controller_type type, bool second)
{
  FSNode nvramfile = myOSystem.nvramDir();
  const Controller::onMessageCallback callback = [&os = myOSystem]
    (string_view msg) {
      const bool devSettings = os.settings().getBool("dev.settings");
      if(os.settings().getBool(devSettings ? "dev.extaccess" : "plr.extaccess"))
        os.frameBuffer().showTextMessage(msg);
    };

  switch(type)
  {
    case CONTROLLER_PADDLES:
    {
      // Check if we should swap the paddles plugged into a jack
      const bool swapPaddles = myProperties.get(PropType::Controller_SwapPaddles) == "YES";

      return make_unique<Paddles>(myJack, myEvent, mySystem, swapPaddles,
                                  false, false, second);
    }
    case CONTROLLER_DRIVING:
      return make_unique<Driving>(myJack, myEvent, mySystem, second);

    case CONTROLLER_ATARIVOX:
    {
      nvramfile /= "atarivox_eeprom.dat";
      return make_unique<AtariVox>(myJack, myEvent, mySystem,
                                   myOSystem.settings().getString("avoxport"),
                                   nvramfile, callback); // no alternative mapping here
    }
    case CONTROLLER_SAVE_KEY:
    {
      nvramfile /= "savekey_eeprom.dat";
      return make_unique<SaveKey>(myJack, myEvent, mySystem,
                                  nvramfile, callback); // no alternative mapping here
    }
    default:
      // fall back to good old Joystick
      return make_unique<Joystick>(myJack, myEvent, mySystem, second);
  }
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
bool QuadTari::isFirst() const
{
  constexpr int MIN_CYCLES = 76; // minimal cycles required for stable input switch (just to be safe)

  if(tia_dump_ports_cycles(mySystem.tia().core()) < MIN_CYCLES)
    // Random controller if read too soon after dump ports changed
    return rng_next(mySystem.randGenerator()) % 2;
  else
    // If bit 7 of VBlank is not set, read first, else second controller
    return !(tia_register_value(mySystem.tia().core(), VBLANK) & 0x80);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
bool QuadTari::read(DigitalPin pin)
{
  // We need to override the Controller::read() method, since the QuadTari
  // can switch the controller multiple times per frame
  // (we can't just read 60 times per second in the ::update() method)

  if(isFirst())
    return myFirstController->read(pin);
  else
    return mySecondController->read(pin);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void QuadTari::write(DigitalPin pin, bool value)
{
  if(isFirst())
    myFirstController->write(pin, value);
  else
    mySecondController->write(pin, value);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void QuadTari::saveMotion(serializer_t* out) const
{
  myFirstController->saveMotion(out);
  mySecondController->saveMotion(out);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void QuadTari::loadMotion(serializer_t* in)
{
  myFirstController->loadMotion(in);
  mySecondController->loadMotion(in);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void QuadTari::update()
{
  myFirstController->update();
  mySecondController->update();
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
bool QuadTari::save(serializer_t* out) const
{
  try
  {
    serializer_put_byte(out, ATTACHED_STATE);
    return Controller::save(out) && myFirstController->save(out) &&
           mySecondController->save(out);
  }
  catch(...)
  {
    cerr << "ERROR: QuadTari::save() exception\n";
    return false;
  }
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
bool QuadTari::load(serializer_t* in)
{
  try
  {
    // Older states only have the pins of the QuadTari
    if(serializer_peek_byte(in) != ATTACHED_STATE)
      return Controller::load(in);

    serializer_get_byte(in);
    return Controller::load(in) && myFirstController->load(in) &&
           mySecondController->load(in);
  }
  catch(...)
  {
    cerr << "ERROR: QuadTari::load() exception\n";
    return false;
  }
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
string QuadTari::name() const
{
  return "QT(" + myFirstController->name() + "/" + mySecondController->name() + ")";
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
bool QuadTari::isAnalog() const
{
  // For now, use mouse for first controller only
  return myFirstController->isAnalog();
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
bool QuadTari::setMouseControl(
    controller_type xtype, int xid, controller_type ytype, int yid)
{
  // Use mouse for first controller only
  if(xtype == CONTROLLER_QUAD_TARI && ytype == CONTROLLER_QUAD_TARI)
    return myFirstController->setMouseControl(myFirstController->type(), xid,
                                              myFirstController->type(), yid);
  else
    // required for creating the MouseControl mode list
    return myFirstController->setMouseControl(xtype, xid, ytype, yid);
}
