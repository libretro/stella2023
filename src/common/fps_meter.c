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

#include <string.h>

#include "fps_meter.h"

void fps_meter_reset(fps_meter_t *meter, uint32_t garbage)
{
   memset(meter, 0, sizeof(*meter));
   meter->garbage = garbage;
}

void fps_meter_add(fps_meter_t *meter, uint32_t frames, int64_t now)
{
   uint32_t newest;
   int64_t passed;

   if (meter->garbage)
   {
      meter->garbage -= meter->garbage < frames ? meter->garbage : frames;
      return;
   }

   if (meter->count < FPS_METER_ENTRIES)
      newest = meter->count++;
   else
   {
      newest         = meter->oldest;
      meter->oldest  = (newest + 1) % FPS_METER_ENTRIES;
      meter->frames -= meter->entries[newest].frames;
   }
   meter->entries[newest].frames = frames;
   meter->entries[newest].time   = now;
   meter->frames                += frames;

   /* The frames of the oldest one came before the time that is known of it */
   if ((passed = now - meter->entries[meter->oldest].time) > 0)
      meter->fps = (float)((meter->frames - meter->entries[meter->oldest].frames) * 1e6 / passed);
}
