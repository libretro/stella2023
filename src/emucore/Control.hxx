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

#ifndef CONTROLLER_HXX
#define CONTROLLER_HXX

class OSystem;

#include "bspf.hxx"
#include "Serializable.hxx"
#include "controller.h"

/**
  A controller for the parts of Stella that are C++. All of the work is done
  by controller.h, for every kind of controller.

  @author  Bradford W. Mott
*/
class Controller : public Serializable
{
  public:
    /**
      Enumeration of the digital and the analog pins of a controller port
    */
    enum class DigitalPin {
      One = CONTROLLER_PIN_ONE, Two = CONTROLLER_PIN_TWO,
      Three = CONTROLLER_PIN_THREE, Four = CONTROLLER_PIN_FOUR,
      Six = CONTROLLER_PIN_SIX
    };
    enum class AnalogPin { Five = CONTROLLER_PIN_FIVE, Nine = CONTROLLER_PIN_NINE };

  public:
    /**
      Create what the configuration says.
    */
    explicit Controller(const controller_config_t& config);
    ~Controller() override;

    /**
      What a controller can use of Stella: messages, sound, files, the serial
      port and the picture. The OSystem has to live longer than the controller.
    */
    static controller_host_t host(const OSystem& osystem);

    /**
      The controller itself.
    */
    controller_t* core() const { return myCore; }

    controller_jack jack() const { return myCore->jack; }
    controller_type type() const { return myCore->type; }
    string name() const          { return myCore->name; }

    /**
      Answers whether the controller is intrinsically an analog controller.
    */
    bool isAnalog() const {
      return myFirst ? myFirst->isAnalog() : myCore->ops->is_analog;
    }

    /**
      Returns more detailed information about this controller.
    */
    string about(bool swappedPorts) const;

    /**
      Update the entire digital and analog pin state according to the
      events currently set.
    */
    void update() { controller_update(myCore); }

    /**
      Writes the EEPROM to its file and gives back the serial port, so that
      another controller can have them.
    */
    void close();

    /**
      Whether it has an EEPROM, whose pages can be erased as far as they
      have been used.
    */
    bool hasEEPROM() const {
      return type() == CONTROLLER_SAVE_KEY || type() == CONTROLLER_ATARIVOX;
    }

    /**
      Determines how this controller will treat values received from the
      X/Y axis and left/right buttons of the mouse.

      @param xtype  The controller to use for x-axis data
      @param xid    The controller ID to use for x-axis data (-1 for no id)
      @param ytype  The controller to use for y-axis data
      @param yid    The controller ID to use for y-axis data (-1 for no id)

      @return  Whether the controller supports using the mouse
    */
    bool setMouseControl(controller_type xtype, int xid, controller_type ytype, int yid) {
      return myCore->ops->set_mouse && myCore->ops->set_mouse(myCore, xtype, xid, ytype, yid);
    }

    /**
      The two controllers that are plugged into a QuadTari.
    */
    Controller& firstController() const  { return *myFirst;  }
    Controller& secondController() const { return *mySecond; }

    bool save(serializer_t* out) const override { return controller_save(myCore, out); }
    bool load(serializer_t* in) override        { return controller_load(myCore, in);  }

    /**
      Saves or loads where the player has moved the controller to, see
      controller_ops_t.
    */
    void saveMotion(serializer_t* out) const { controller_save_motion(myCore, out); }
    void loadMotion(serializer_t* in)        { controller_load_motion(myCore, in);  }

  private:
    // For one on a QuadTari, which belongs to that
    explicit Controller(controller_t* core) : myCore{core} { }

  private:
    controller_t* myCore{nullptr};
    bool myIsOwner{false};

    unique_ptr<Controller> myFirst, mySecond;

  private:
    // Following constructors and assignment operators not supported
    Controller() = delete;
    Controller(const Controller&) = delete;
    Controller(Controller&&) = delete;
    Controller& operator=(const Controller&) = delete;
    Controller& operator=(Controller&&) = delete;
};

#endif
