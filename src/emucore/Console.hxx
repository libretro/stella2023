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

class OSystem;

#include "bspf.hxx"
#include "Cart.hxx"
#include "Control.hxx"
#include "FrameBufferConstants.hxx"
#include "Props.hxx"
#include "console.h"

/**
  This class connects a console (see console.h) with what is still in C++.

  @author  Bradford W. Mott
*/
class Console
{
  public:
    /**
      Create a new console for emulating the specified game.

      @param osystem  The OSystem object to use
      @param cart     The cartridge, which belongs to the console from now on
      @param props    The properties for the cartridge
      @param romName  The name of the ROM file
    */
    Console(OSystem& osystem, cartridge_t* cart, const Properties& props,
            string_view romName);
    ~Console();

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

    Cartridge& cartridge() const { return *myCart; }

    /**
      Timing information for this console.
    */
    console_timing timing() const { return myCore->machine->system.timing; }

    /**
      The properties being used by the game
    */
    const Properties& properties() const { return myProperties; }
    void setProperties(const Properties& props) {
      myProperties = props;
      console_properties_changed(myCore);
    }

    /**
      Initialize the video subsystem wrt this class.
      This is required for changing window size, title, etc.

      @return  The results from FrameBuffer::initialize()
    */
    FBInitStatus initializeVideo();

  private:
    static console_host_t host(Console& console);

    void updateControllers();

  private:
    // Reference to the osystem object
    OSystem& myOSystem;

    // Properties for the game
    Properties myProperties;

    unique_ptr<Cartridge> myCart;

    const string myRomName;

    console_t* myCore{nullptr};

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
