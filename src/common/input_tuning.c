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

#include <stdio.h>

#include "controller.h"
#include "input_tuning.h"

static const struct
{
   const char *setting;
   const char *name;
   int min;
   int max;
   int step;
   void (*set)(int value);    /* NULL if that gives the number to show */
   int factor;                /* from the value to its text, 0 if that is special */
   const char *unit;
} tunings[] = {
   { "joydeadzone",   "Digital controller dead zone",
      CONTROLLER_MIN_DIGITAL_DEADZONE, CONTROLLER_MAX_DIGITAL_DEADZONE, 1,
      controller_set_digital_dead_zone, 0, "%" },
   { "adeadzone",     "Analog controller dead zone",
      CONTROLLER_MIN_ANALOG_DEADZONE, CONTROLLER_MAX_ANALOG_DEADZONE, 1,
      controller_set_analog_dead_zone, 0, "%" },
   { "psense",        "Analog paddle sensitivity",
      PADDLES_MIN_ANALOG_SENSE, PADDLES_MAX_ANALOG_SENSE, 1, NULL, 0, "%" },
   { "plinear",       "Analog paddle linearity",
      PADDLES_MIN_ANALOG_LINEARITY, PADDLES_MAX_ANALOG_LINEARITY, 5,
      paddles_set_linearity, 1, "%" },
   { "dejitter.base", "Analog paddle dejitter averaging",
      PADDLES_MIN_DEJITTER, PADDLES_MAX_DEJITTER, 1, paddles_set_dejitter_base, 1, "" },
   { "dejitter.diff", "Analog paddle dejitter reaction",
      PADDLES_MIN_DEJITTER, PADDLES_MAX_DEJITTER, 1, paddles_set_dejitter_diff, 1, "" },
   { "dsense",        "Digital sensitivity",
      PADDLES_MIN_DIGITAL_SENSE, PADDLES_MAX_DIGITAL_SENSE, 1,
      paddles_set_digital_sensitivity, 10, "%" },
   { "msense",        "Mouse paddle sensitivity",
      CONTROLLER_MIN_MOUSE_SENSE, CONTROLLER_MAX_MOUSE_SENSE, 1,
      controller_set_mouse_sensitivity, 10, "%" },
   { "tsense",        "Mouse trackball sensitivity",
      POINTING_MIN_SENSE, POINTING_MAX_SENSE, 1, pointing_set_sensitivity, 10, "%" },
   { "dcsense",       "Driving controller sensitivity",
      DRIVING_MIN_SENSE, DRIVING_MAX_SENSE, 1, driving_set_sensitivity, 10, "%" }
};

void input_tune(const input_host_t *host, settings_t *settings, enum input_tuning which,
      int direction)
{
   char text[32];
   int number;
   int value = settings_get_int(settings, tunings[which].setting) +
      direction * tunings[which].step;

   if (value < tunings[which].min)
      value = tunings[which].min;
   if (value > tunings[which].max)
      value = tunings[which].max;
   settings_set_int(settings, tunings[which].setting, value);

   number = value * tunings[which].factor;
   if (tunings[which].set)
      tunings[which].set(value);
   else
      number = (int)(paddles_set_sensitivity(value) * 100.0f + 0.5f);
   if (which == INPUT_DIGITAL_DEAD_ZONE)
      number = (int)(controller_digital_dead_zone(value) * 100.0f / 32768 + 0.5f);
   else if (which == INPUT_ANALOG_DEAD_ZONE)
      number = (int)(controller_analog_dead_zone(value) * 100.0f / 32768 + 0.5f);

   if (!number && tunings[which].factor)
      sprintf(text, "Off");
   else
      sprintf(text, "%d%s", number, tunings[which].unit);
   host->gauge(host->data, tunings[which].name, text, value, tunings[which].min,
         tunings[which].max);
}
