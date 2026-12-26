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

#ifndef CONSOLE_HXX
#define CONSOLE_HXX

#include "bspf.hxx"
#include "Cart.hxx"
#include "Control.hxx"
#include "Props.hxx"
#include "app.h"

/**
  This class connects a console (see console.h) with what is still in C++.

  @author  Bradford W. Mott
*/
class Console
{
  public:
    /**
      Show this console, which has to live longer.
    */
    explicit Console(app_t* app) : myApp{app}, myCore{app->console}, myCart{myCore->config.cart} {
      updateControllers();
    }

    /**
      The console itself, for the functions of console.h
    */
    console_t* core() const { return myCore; }

    /**
      The emulated machine, and its parts
    */
    machine_t* machine() const   { return myCore->machine; }
    system_t* system() const     { return &myCore->machine->system; }
    m6502_t* cpu() const         { return &myCore->machine->cpu; }
    m6532_t* riot() const        { return &myCore->machine->riot; }
    tia_t* tia() const           { return &myCore->machine->tia; }
    switches_t* switches() const { return &myCore->machine->switches; }

    /**
      Get the controller plugged into the specified jack
    */
    Controller& leftController() const  { return *myLeftControl;  }
    Controller& rightController() const { return *myRightControl; }

    Cartridge& cartridge() { return myCart; }

    /**
      Timing information for this console.
    */
    console_timing timing() const { return myCore->machine->system.timing; }

    /**
      The properties being used by the game
    */
    const Properties& properties() const { return Properties::of(&myApp->properties); }
    void setProperties(const Properties& props) {
      Properties::of(&myApp->properties) = props;
      console_properties_changed(myCore);
    }

    /**
      There are other controllers.
    */
    void updateControllers() {
      myLeftControl  = make_unique<Controller>(myCore->controllers[0]);
      myRightControl = make_unique<Controller>(myCore->controllers[1]);
    }

  private:
    app_t* const myApp;
    console_t* const myCore;
    Cartridge myCart;

    // Pointers to the left and right controllers
    unique_ptr<Controller> myLeftControl, myRightControl;

  private:
    // Following constructors and assignment operators not supported
    Console() = delete;
    Console(const Console&) = delete;
    Console(Console&&) = delete;
    Console& operator=(const Console&) = delete;
    Console& operator=(Console&&) = delete;
};

#endif
