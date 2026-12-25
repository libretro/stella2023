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

#include "eeprom.h"

#define ADDRESS_MASK (EEPROM_SIZE - 1)
#define PAGE_MASK    (EEPROM_PAGE_SIZE - 1)

/* About 5 ms */
#define WRITE_CYCLES ((uint64_t)(5000000.0 / 838.0))

/* The first byte: which chip, and whether to write or to read, after the 1
   that marks its end */
#define SELECT_WRITE 0x1a0
#define SELECT_READ  0x1a1

static void start_transfer(eeprom_t *eeprom)
{
   eeprom->shift       = 0;
   eeprom->packet_size = 0;
   eeprom->packet[0]   = 0;
}

void eeprom_init(eeprom_t *eeprom, uint8_t *data)
{
   memset(eeprom, 0, sizeof(*eeprom));
   eeprom->data     = data;
   eeprom->data_out = 1;
}

void eeprom_reset(eeprom_t *eeprom)
{
   memset(eeprom->page_used, 0, sizeof(eeprom->page_used));
}

void eeprom_erase(eeprom_t *eeprom, bool only_used)
{
   unsigned page;

   for (page = 0; page < EEPROM_NUM_PAGES; page++)
      if (!only_used || eeprom->page_used[page])
      {
         memset(&eeprom->data[page * EEPROM_PAGE_SIZE], EEPROM_INITIAL_VALUE, EEPROM_PAGE_SIZE);
         eeprom->changed = true;
      }
}

#define USE_PAGE(eeprom) \
   ((eeprom)->page_used[((eeprom)->address & ADDRESS_MASK) / EEPROM_PAGE_SIZE] = true)

/* SDA falls while the clock is high */
static void start_condition(eeprom_t *eeprom, uint64_t now)
{
   /* An unfinished write */
   if (eeprom->state == EEPROM_RECEIVE && (eeprom->shift != 1 || eeprom->packet_size != 3))
      eeprom->address_known = 0;

   if (eeprom->busy)
      eeprom->busy = now - eeprom->busy_since < WRITE_CYCLES;
   eeprom->state = eeprom->busy ? EEPROM_IDLE : EEPROM_ACKNOWLEDGE;
   start_transfer(eeprom);
}

/* SDA rises while the clock is high, which has the bytes written that came */
static unsigned stop_condition(eeprom_t *eeprom, uint64_t now)
{
   unsigned done = 0;

   if ((eeprom->state == EEPROM_RECEIVE && eeprom->shift != 1) || eeprom->state == EEPROM_SEND)
      eeprom->address_known = 0;

   if (eeprom->state == EEPROM_RECEIVE && eeprom->shift == 1 && eeprom->packet_size > 3)
   {
      int i;

      eeprom->busy       = true;
      eeprom->busy_since = now;

      /* That can't go past the end of a page */
      USE_PAGE(eeprom);
      for (i = 3; i < eeprom->packet_size; i++)
      {
         eeprom->data[eeprom->address++ & ADDRESS_MASK] = eeprom->packet[i];
         if (!(eeprom->address & PAGE_MASK))
            eeprom->packet_size = i + 1;
      }
      eeprom->changed       = true;
      eeprom->address_known = 0;
      done                  = EEPROM_HAS_WRITTEN;
   }

   eeprom->state = EEPROM_IDLE;
   return done;
}

static unsigned clock_fall(eeprom_t *eeprom)
{
   unsigned done = 0;

   switch (eeprom->state)
   {
      case EEPROM_RECEIVE:
         eeprom->shift = (eeprom->shift << 1) | eeprom->data_in;
         if (!(eeprom->shift & 0x100))
            break;

         if (eeprom->packet_size)
         {
            eeprom->state    = EEPROM_ACKNOWLEDGE;
            eeprom->data_out = 0;
            break;
         }
         eeprom->packet[0] = (uint8_t)eeprom->shift;
         if (eeprom->shift == SELECT_WRITE)
            eeprom->state = EEPROM_ACKNOWLEDGE;
         else if (eeprom->shift == SELECT_READ)
            eeprom->state = EEPROM_WAIT;
         else  /* another chip */
         {
            eeprom->state = EEPROM_IDLE;
            break;
         }
         eeprom->data_out = 0;
         break;

      case EEPROM_ACKNOWLEDGE:
         if (eeprom->shift)
         {
            if (!eeprom->packet_size)
            {
               eeprom->packet[0]   = (uint8_t)eeprom->shift;
               eeprom->packet_size = 1;
            }
            else if (eeprom->packet_size < EEPROM_PACKET_SIZE)
            {
               eeprom->packet[eeprom->packet_size++] = (uint8_t)eeprom->shift;
               eeprom->address = (eeprom->packet[1] << 8) | eeprom->packet[2];
               if (eeprom->packet_size > 2)
                  eeprom->address_known = 1;
            }
         }
         eeprom->data_out = 1;
         eeprom->shift    = 1;
         eeprom->state    = EEPROM_RECEIVE;
         break;

      case EEPROM_WAIT:
         if (eeprom->data_in && eeprom->data_out)
         {
            eeprom->state = EEPROM_IDLE;
            break;
         }
         eeprom->state = EEPROM_SEND;
         eeprom->shift = (eeprom->data[eeprom->address & ADDRESS_MASK] << 1) | 1;
         USE_PAGE(eeprom);
         done = EEPROM_HAS_READ;
         /* fall through */
      case EEPROM_SEND:
         eeprom->data_out = (eeprom->shift & 0x100) != 0;
         eeprom->shift  <<= 1;
         if (!(eeprom->shift & 0x1fe))
         {
            eeprom->state    = EEPROM_WAIT;
            eeprom->data_out = 1;
            eeprom->address++;
         }
         break;
   }
   return done;
}

unsigned eeprom_update(eeprom_t *eeprom, uint64_t now)
{
   unsigned done = 0;

   if (eeprom->clock && !eeprom->scl)
      done = clock_fall(eeprom);
   eeprom->clock = eeprom->scl ? 1 : 0;

   if (eeprom->clock && eeprom->data_out)
   {
      if (!eeprom->data_in && eeprom->sda)
         done |= stop_condition(eeprom, now);
      else if (eeprom->data_in && !eeprom->sda)
         start_condition(eeprom, now);
   }
   eeprom->data_in = eeprom->sda ? 1 : 0;

   return done;
}

void eeprom_save(const eeprom_t *eeprom, serializer_t *out)
{
   serializer_put_bool(out, eeprom->sda);
   serializer_put_bool(out, eeprom->scl);
   serializer_put_bool(out, eeprom->busy);
   serializer_put_long(out, eeprom->busy_since);
   serializer_put_long(out, eeprom->sda_set);
   serializer_put_long(out, eeprom->scl_set);
   serializer_put_int(out, eeprom->data_in);
   serializer_put_int(out, eeprom->data_out);
   serializer_put_int(out, eeprom->clock);
   serializer_put_int(out, eeprom->packet_size);
   serializer_put_int(out, eeprom->state);
   serializer_put_int(out, eeprom->shift);
   serializer_put_int(out, eeprom->address);
   serializer_put_int(out, eeprom->address_known);
   serializer_put_byte_array(out, eeprom->packet, EEPROM_PACKET_SIZE);
}

bool eeprom_load(eeprom_t *eeprom, serializer_t *in)
{
   eeprom->sda           = serializer_get_bool(in);
   eeprom->scl           = serializer_get_bool(in);
   eeprom->busy          = serializer_get_bool(in);
   eeprom->busy_since    = serializer_get_long(in);
   eeprom->sda_set       = serializer_get_long(in);
   eeprom->scl_set       = serializer_get_long(in);
   eeprom->data_in       = serializer_get_int(in);
   eeprom->data_out      = serializer_get_int(in);
   eeprom->clock         = serializer_get_int(in);
   eeprom->packet_size   = serializer_get_int(in);
   eeprom->state         = serializer_get_int(in);
   eeprom->shift         = serializer_get_int(in);
   eeprom->address       = serializer_get_int(in);
   eeprom->address_known = serializer_get_int(in);
   serializer_get_byte_array(in, eeprom->packet, EEPROM_PACKET_SIZE);

   if (eeprom->packet_size < 0 || eeprom->packet_size > EEPROM_PACKET_SIZE)
   {
      start_transfer(eeprom);
      eeprom->state = EEPROM_IDLE;
      return false;
   }
   return serializer_ok(in);
}
