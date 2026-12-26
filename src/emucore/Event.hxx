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

#ifndef EVENT_HXX
#define EVENT_HXX

#include "bspf.hxx"
#include "events.h"

/**
  The events of events.h, for the C++ code
*/
struct Event
{
  enum Type
  {
#define STELLA_EVENT(name) name,
#include "event_list.h"
#undef STELLA_EVENT
    LastType
  };

  // The same as enum event_group
  enum Group
  {
    Menu, Emulation,
    Misc, AudioVideo, States, Console, Joystick, Paddles, Driving, Keyboard,
    Devices,
    Debug, Combo,
    LastGroup
  };
};

#endif
