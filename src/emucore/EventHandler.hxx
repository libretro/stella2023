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

#ifndef EVENTHANDLER_HXX
#define EVENTHANDLER_HXX

class DialogContainer;

#include "Event.hxx"
#include "EventHandlerConstants.hxx"
#include "StellaKeys.hxx"
#include "Variant.hxx"
#include "event_actions.h"
#include "gui_dialog.h"
#include "event_handler.h"
#include "event_source_sdl.h"
#include "bspf.hxx"

/**
  The event handler for the C++ code of the dialogs, the debugger and the
  picture: what it does is in event_handler.c.
*/
class EventHandler
{
  public:
    explicit EventHandler(app_t* app) : myApp{app}, myCore{app->events} { }

    event_handler_t* core() { return &myCore; }

    EventHandlerState state() const { return static_cast<EventHandlerState>(myCore.state); }
    bool inTIAMode() const { return event_handler_has_picture(&myCore); }

    // Process all input; the time is in microseconds
    void poll(uInt64 time) {
      event_source_poll(&myCore);
      event_handler_update(&myCore, time);
    }
    void reset(EventHandlerState state) {
      event_handler_reset(&myCore, static_cast<event_state>(state));
    }
    void handleEvent(Event::Type event, Int32 value = 1, bool repeated = false) {
      event_handler_send(&myCore, event, value, repeated);
    }
    bool changeStateByEvent(Event::Type event) {
      return event_handler_change_state(&myCore, event);
    }
    void quit() { handleEvent(Event::Quit); }

    void enterMenuMode(EventHandlerState state) {
      event_handler_enter_menu(&myCore, static_cast<event_state>(state));
    }
    void leaveMenuMode() { event_handler_leave_menu(&myCore); }
    bool enterDebugMode() { return app_enter_debugger(myApp); }
    void leaveDebugMode() { app_leave_debugger(myApp); }

    // The dialogs in use, if there are any
    DialogContainer& overlay() const {
      return *static_cast<DialogContainer*>(myApp->dialogs->owner);
    }
    bool hasOverlay() const { return myApp->dialogs != nullptr; }

    void enableTextEvents(bool enable);
    void copyText(const string& text) const;
    string pasteText(string& text) const;

    // What keys and joystick controls are for
    Event::Type eventForKey(EventMode mode, StellaKey key, StellaMod mod) const {
      return static_cast<Event::Type>(
        keyboard_find_event(&myCore.keyboard, static_cast<int>(mode), key, mod));
    }
    bool checkEventForKey(EventMode mode, StellaKey key, StellaMod mod) const {
      return keyboard_is_mapped(&myCore.keyboard, static_cast<int>(mode), key, mod);
    }
    Event::Type eventForJoyAxis(EventMode mode, int stick, JoyAxis axis, JoyDir adir, int button) const {
      return eventForJoy(mode, stick, button, axis, adir, JOY_CTRL_NONE, JoyHatDir::CENTER);
    }
    Event::Type eventForJoyButton(EventMode mode, int stick, int button) const {
      return eventForJoy(mode, stick, button, JoyAxis::NONE, JoyDir::NONE, JOY_CTRL_NONE,
                         JoyHatDir::CENTER);
    }
    Event::Type eventForJoyHat(EventMode mode, int stick, int hat, JoyHatDir hdir, int button) const {
      return eventForJoy(mode, stick, button, JoyAxis::NONE, JoyDir::NONE, hat, hdir);
    }
    // The keys only
    string getMappingDesc(Event::Type event, EventMode mode) const;

    // The lists of events which can be mapped, and the entries of these
    static StringList getActionList(Event::Group group);
    static Event::Type eventAtIndex(int idx, Event::Group group);
    static string actionAtIndex(int idx, Event::Group group);
    string keyAtIndex(int idx, Event::Group group) const;

    // The tags of the combo list are indices of the list for the emulation
    static VariantList getComboList();
    StringList getComboListForEvent(Event::Type event) const;
    void setComboListForEvent(Event::Type event, const StringList& events);

  private:
    Event::Type eventForJoy(EventMode mode, int stick, int button, JoyAxis axis, JoyDir adir,
                            int hat, JoyHatDir hdir) const {
      return static_cast<Event::Type>(joysticks_find_event(&myCore.joysticks,
        static_cast<int>(mode), stick, button, static_cast<int>(axis),
        static_cast<int>(adir), hat, static_cast<int>(hdir)));
    }

  private:
    app_t* const myApp;
    event_handler_t& myCore;

    // Following constructors and assignment operators not supported
    EventHandler() = delete;
    EventHandler(const EventHandler&) = delete;
    EventHandler(EventHandler&&) = delete;
    EventHandler& operator=(const EventHandler&) = delete;
    EventHandler& operator=(EventHandler&&) = delete;
};

#endif
