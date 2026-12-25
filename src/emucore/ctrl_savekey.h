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

#ifndef CTRL_SAVEKEY_H
#define CTRL_SAVEKEY_H

#include <boolean.h>
#include <retro_common_api.h>

#include "controller.h"
#include "eeprom.h"

/*
  Richard Hutchinson's SaveKey, which is an EEPROM, and his AtariVox, which has
  a speech synthesizer as well. That needs a real one on a serial port. Both owe
  a great debt to the documentation and driver code of Alex Herbert.
*/

RETRO_BEGIN_DECLS

typedef struct savekey
{
   controller_t base;
   eeprom_t eeprom;
   uint8_t *buffer;             /* its contents if nobody lends memory for them */
   bool open;                   /* and has not been written to its file */

   /* Of an AtariVox */
   void *port;
   char *about;
   uint64_t last_bit;           /* in CPU cycles */
   uint16_t shift_register;     /* a start bit, 8 data bits and a stop bit */
   uint8_t shift_count;
   bool cts_inverted;           /* some adaptors do that */
   bool ready;                  /* with software flow control */
} savekey_t;

/* Writes the EEPROM to its file, which also happens by itself in the end */
void savekey_close(controller_t *controller);
/* Those pages that were used since the last reset */
void savekey_erase_current(controller_t *controller);
bool savekey_is_page_used(const controller_t *controller, unsigned page);

RETRO_END_DECLS

#endif
