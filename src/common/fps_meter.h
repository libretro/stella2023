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

#ifndef FPS_METER_H
#define FPS_METER_H

#include <stdint.h>

#include <retro_common_api.h>

RETRO_BEGIN_DECLS

#define FPS_METER_ENTRIES 100

/**
  How many frames there are in a second, as of the last ones that were shown.
*/
typedef struct fps_meter
{
   struct
   {
      int64_t time;
      uint32_t frames;
   } entries[FPS_METER_ENTRIES];
   uint32_t count;
   uint32_t oldest;
   uint32_t frames;     /* of all entries */
   uint32_t garbage;    /* frames to come that don't count */
   float fps;
} fps_meter_t;

void fps_meter_reset(fps_meter_t *meter, uint32_t garbage);
/* This many frames, of which the last one was shown, have passed by now, which
   is in microseconds. */
void fps_meter_add(fps_meter_t *meter, uint32_t frames, int64_t now);

RETRO_END_DECLS

#endif /* FPS_METER_H */
