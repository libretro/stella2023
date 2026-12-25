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

#ifndef SWITCHES_H
#define SWITCHES_H

#include <stdint.h>

#include <boolean.h>
#include <retro_common_api.h>

#include "events.h"

/*
  The switches of the console, as the bits of port B that they are. Select and
  Reset are low while they are pressed.
*/

RETRO_BEGIN_DECLS

#define SWITCH_RESET   0x01
#define SWITCH_SELECT  0x02
#define SWITCH_COLOR   0x08   /* or black and white */
#define SWITCH_LEFT_A  0x40   /* the difficulty, A or B */
#define SWITCH_RIGHT_A 0x80

typedef struct switches
{
   const events_t *events;
   uint8_t value;
   /* A 7800 has a Pause button instead of the color switch */
   bool is_7800;
} switches_t;

/* 'value' has those of SWITCH_COLOR, SWITCH_LEFT_A and SWITCH_RIGHT_A that are
   set at first */
void switches_init(switches_t *switches, const events_t *events, uint8_t value, bool is_7800);

void switches_update(switches_t *switches);

#define switches_is_set(switches, which) (((switches)->value & (which)) != 0)
#define switches_set(switches, which, on) \
   ((void)((on) ? ((switches)->value |= (which)) \
                : ((switches)->value &= (uint8_t)~(which))))

RETRO_END_DECLS

#endif
