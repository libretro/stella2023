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

#ifndef ROM_DETECT_H
#define ROM_DETECT_H

#include <stddef.h>
#include <stdint.h>

#include <boolean.h>
#include <retro_common_api.h>

#include "bankswitch.h"
#include "controller_type.h"

/*
  Finds out what a ROM image needs by looking for the code that uses it: its
  bankswitch scheme, and the controllers in the two ports. Everything is read
  from the caller's image.
*/

RETRO_BEGIN_DECLS

enum bankswitch_type rom_detect_bankswitch(const uint8_t *image, size_t size);

/* How much of the file to read if it is a movie, which is streamed while it
   plays; 0 for anything else */
size_t rom_detect_streamed(const char *path);

/* The controller in 'port'. A known 'type' is kept, or with 'always'
   compared with the detected one, which is returned then. 'is_quad_tari'
   asks for one behind a QuadTari */
enum controller_type rom_detect_controller(const uint8_t *image, size_t size,
                                           enum controller_type type,
                                           enum controller_jack port,
                                           bool always, bool is_quad_tari);

RETRO_END_DECLS

#endif
