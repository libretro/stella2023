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

#ifndef COMBO_MAP_H
#define COMBO_MAP_H

#include <stdint.h>

#include <retro_common_api.h>

#include "settings.h"

RETRO_BEGIN_DECLS

#define COMBO_COUNT      16
#define COMBO_MAX_EVENTS 8

/* The events that each of EVENT_Combo1 to EVENT_Combo16 stands for */
typedef struct combo_map
{
   uint16_t events[COMBO_COUNT][COMBO_MAX_EVENTS];   /* EVENT_NoType for none */
} combo_map_t;

void combo_map_load(combo_map_t *combos, settings_t *settings);
void combo_map_save(const combo_map_t *combos, settings_t *settings);

RETRO_END_DECLS

#endif /* COMBO_MAP_H */
