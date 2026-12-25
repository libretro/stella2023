/*============================================================================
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
//==========================================================================*/

#include <string/stdstring.h>

#include "controller_type.h"

const controller_info_t controller_list[CONTROLLER_LAST] = {
   { "Unknown",        "AUTO" },
   { "Amiga mouse",    "AMIGAMOUSE" },
   { "Atari mouse",    "ATARIMOUSE" },
   { "AtariVox",       "ATARIVOX" },
   { "Booster Grip",   "BOOSTERGRIP" },
   { "CompuMate",      "COMPUMATE" },
   { "Driving",        "DRIVING" },
   { "Sega Genesis",   "GENESIS" },
   { "Joystick",       "JOYSTICK" },
   { "Keyboard",       "KEYBOARD" },
   { "Kid Vid",        "KIDVID" },
   { "MindLink",       "MINDLINK" },
   { "Paddles",        "PADDLES" },
   { "Paddles_IAxis",  "PADDLES_IAXIS" },
   { "Paddles_IAxDr",  "PADDLES_IAXDR" },
   { "SaveKey",        "SAVEKEY" },
   { "Trak-Ball",      "TRAKBALL" },
   { "Light Gun",      "LIGHTGUN" },
   { "QuadTari",       "QUADTARI" },
   { "Joy 2B+",        "JOY_2B+" }
};

enum controller_type controller_type_from_prop(const char *name)
{
   int i;

   for (i = 0; i < CONTROLLER_LAST; i++)
      if (string_is_equal_case_insensitive(name, controller_list[i].prop_name))
         return (enum controller_type)i;

   if (string_is_equal_case_insensitive(name, "KEYPAD"))
      return CONTROLLER_KEYBOARD;

   return CONTROLLER_UNKNOWN;
}
