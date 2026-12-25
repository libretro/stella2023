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

#include "switches.h"

void switches_init(switches_t *switches, const events_t *events, uint8_t value, bool is_7800)
{
   switches->events  = events;
   switches->value   = value
      | (uint8_t)~(SWITCH_COLOR | SWITCH_LEFT_A | SWITCH_RIGHT_A);
   switches->is_7800 = is_7800;
}

#define is_on(event) (events_get(events, event) != 0)

void switches_update(switches_t *switches)
{
   const events_t *events = switches->events;
   uint8_t value          = switches->value;

   if (switches->is_7800)
   {
      if (is_on(EVENT_Console7800Pause))
         value &= ~SWITCH_COLOR;
      else
         value |= SWITCH_COLOR;
   }

   if (is_on(EVENT_ConsoleColor))
      value |= SWITCH_COLOR;
   else if (is_on(EVENT_ConsoleBlackWhite))
      value &= ~SWITCH_COLOR;

   if (is_on(EVENT_ConsoleRightDiffA))
      value |= SWITCH_RIGHT_A;
   else if (is_on(EVENT_ConsoleRightDiffB))
      value &= ~SWITCH_RIGHT_A;

   if (is_on(EVENT_ConsoleLeftDiffA))
      value |= SWITCH_LEFT_A;
   else if (is_on(EVENT_ConsoleLeftDiffB))
      value &= ~SWITCH_LEFT_A;

   value |= SWITCH_SELECT | SWITCH_RESET;
   if (is_on(EVENT_ConsoleSelect))
      value &= ~SWITCH_SELECT;
   if (is_on(EVENT_ConsoleReset))
      value &= ~SWITCH_RESET;

   switches->value = value;
}
