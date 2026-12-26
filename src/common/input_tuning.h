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

#ifndef INPUT_TUNING_H
#define INPUT_TUNING_H

#include <retro_common_api.h>

#include "input_host.h"
#include "settings.h"

RETRO_BEGIN_DECLS

/* What the player can adjust while playing */
enum input_tuning
{
   INPUT_DIGITAL_DEAD_ZONE,
   INPUT_ANALOG_DEAD_ZONE,
   INPUT_PADDLE_SENSITIVITY,
   INPUT_PADDLE_LINEARITY,
   INPUT_DEJITTER_AVERAGING,
   INPUT_DEJITTER_REACTION,
   INPUT_DIGITAL_SENSITIVITY,
   INPUT_MOUSE_SENSITIVITY,
   INPUT_TRACKBALL_SENSITIVITY,
   INPUT_DRIVING_SENSITIVITY
};

/* By 'direction' steps, which are 0 to just show the value */
void input_tune(const input_host_t *host, settings_t *settings, enum input_tuning which,
      int direction);

RETRO_END_DECLS

#endif /* INPUT_TUNING_H */
