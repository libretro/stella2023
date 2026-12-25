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

#ifndef EEPROM_H
#define EEPROM_H

#include <stdint.h>

#include <boolean.h>
#include <retro_common_api.h>

#include "serializer.h"

/*
  The Microchip 24LC256, an EEPROM of 32K that is accessed with the I2C
  protocol over two pins, SDA and SCL. Most of it is by J. Payson, aka Supercat.
*/

RETRO_BEGIN_DECLS

#define EEPROM_SIZE          (32 * 1024)
#define EEPROM_PAGE_SIZE     64
#define EEPROM_NUM_PAGES     (EEPROM_SIZE / EEPROM_PAGE_SIZE)
#define EEPROM_INITIAL_VALUE 0xff

#define EEPROM_PACKET_SIZE   70

enum eeprom_state
{
   EEPROM_IDLE = 0,
   EEPROM_RECEIVE,        /* a byte, until bit 8 is set */
   EEPROM_ACKNOWLEDGE,    /* that byte */
   EEPROM_SEND,           /* a byte, until the lower 8 bits are clear */
   EEPROM_WAIT            /* for it to be acknowledged */
};

/* What an access did, for a message to the player */
#define EEPROM_HAS_READ    (1 << 0)
#define EEPROM_HAS_WRITTEN (1 << 1)

typedef struct eeprom
{
   uint8_t *data;         /* EEPROM_SIZE bytes, lent to it */

   /* In CPU cycles, that a write takes some of */
   uint64_t busy_since;
   uint64_t sda_set;
   uint64_t scl_set;

   int32_t data_in;       /* SDA, from the console and from here */
   int32_t data_out;
   int32_t clock;
   int32_t packet_size;
   int32_t state;         /* enum eeprom_state */
   int32_t shift;         /* the byte on its way */
   uint32_t address;
   uint32_t address_known;
   uint8_t packet[EEPROM_PACKET_SIZE];

   bool sda;              /* as they were written last */
   bool scl;
   bool busy;
   bool changed;          /* since it was set up */
   bool page_used[EEPROM_NUM_PAGES];   /* since the last reset */
} eeprom_t;

void eeprom_init(eeprom_t *eeprom, uint8_t *data);
void eeprom_reset(eeprom_t *eeprom);

#define eeprom_read_sda(eeprom) ((eeprom)->data_in && (eeprom)->data_out)
/* Both pins change at once, but come one after the other in any order. So it
   waits until they are of the same cycle. These answer what was done then, see
   EEPROM_HAS_READ. */
#define eeprom_write_sda(eeprom, value, now) \
   ((eeprom)->sda = (value), (eeprom)->sda_set = (now), \
    (eeprom)->scl_set == (now) ? eeprom_update(eeprom, now) : 0)
#define eeprom_write_scl(eeprom, value, now) \
   ((eeprom)->scl = (value), (eeprom)->scl_set = (now), \
    (eeprom)->sda_set == (now) ? eeprom_update(eeprom, now) : 0)
unsigned eeprom_update(eeprom_t *eeprom, uint64_t now);

/* Everything, or the pages that were used since the last reset */
void eeprom_erase(eeprom_t *eeprom, bool only_used);

/* The state with a transfer that is going on, but not the contents */
void eeprom_save(const eeprom_t *eeprom, serializer_t *out);
bool eeprom_load(eeprom_t *eeprom, serializer_t *in);

RETRO_END_DECLS

#endif
