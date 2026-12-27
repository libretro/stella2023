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

#ifndef CORE_OPTIONS_H
#define CORE_OPTIONS_H

#include <libretro.h>
#include <retro_common_api.h>

RETRO_BEGIN_DECLS

/* Tells the frontend which options there are, with categories and descriptions
   if it knows about them. It copies everything. */
void core_options_set(retro_environment_t environment);

RETRO_END_DECLS

#endif /* CORE_OPTIONS_H */
