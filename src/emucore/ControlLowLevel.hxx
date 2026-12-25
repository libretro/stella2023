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

#ifndef CONTROLLER_LOW_LEVEL_HXX
#define CONTROLLER_LOW_LEVEL_HXX

#include "Control.hxx"

/**
  Some subsystems (ie, the debugger) need low-level access to the controller
  ports.  In particular, they need to be able to bypass the normal read/write
  methods and operate directly on the individual pins.  This class provides
  an abstraction for that functionality.

  @author  Stephen Anthony
*/
class ControllerLowLevel
{
  public:
    explicit ControllerLowLevel(Controller& controller)
      : myController(controller) { }
    virtual ~ControllerLowLevel() = default;

    inline bool setPin(Controller::DigitalPin pin, bool value) {
      return core()->digital[static_cast<int>(pin)] = value;
    }
    inline bool togglePin(Controller::DigitalPin pin) {
      return setPin(pin, !getPin(pin));
    }
    inline bool getPin(Controller::DigitalPin pin) const {
      return core()->digital[static_cast<int>(pin)];
    }
    inline void setPin(Controller::AnalogPin pin, analog_connection_t value) {
      controller_set_analog(core(), static_cast<unsigned>(pin), value);
    }
    inline analog_connection_t getPin(Controller::AnalogPin pin) const {
      return core()->analog[static_cast<int>(pin)];
    }
    inline void resetDigitalPins() {
      std::fill_n(core()->digital, CONTROLLER_NUM_DIGITAL_PINS, true);
    }
    inline void resetAnalogPins() {
      setPin(Controller::AnalogPin::Five, analog_disconnect());
      setPin(Controller::AnalogPin::Nine, analog_disconnect());
    }
    inline Controller& controller() const { return myController; }
    inline controller_t* core() const { return myController.core(); }

  protected:
    Controller& myController;

  private:
    // Following constructors and assignment operators not supported
    ControllerLowLevel() = delete;
    ControllerLowLevel(const ControllerLowLevel&) = delete;
    ControllerLowLevel(ControllerLowLevel&&) = delete;
    ControllerLowLevel& operator=(const ControllerLowLevel&) = delete;
    ControllerLowLevel& operator=(ControllerLowLevel&&) = delete;
};

#endif
