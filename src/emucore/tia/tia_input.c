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

#include <math.h>

#include "tia_input.h"

#define R0              1.8e3
#define C               68e-9
#define R_POT           1e6
#define R_DUMP          50
#define U_SUPP          5
#define TRIPPOINT_LINES 379.

void analog_connection_save(analog_connection_t connection, serializer_t *out)
{
   serializer_put_int(out, analog_connection_type(connection) & 0xff);
   serializer_put_int(out, analog_connection_resistance(connection));
}

analog_connection_t analog_connection_load(serializer_t *in)
{
   /* Only the low byte has ever been written */
   analog_connection_t type = serializer_get_int(in) & 0xff;

   return (type << 32) | serializer_get_int(in);
}

static void set_console_timing(analog_readout_t *readout, uint32_t console_timing)
{
   readout->console_timing = console_timing;

   readout->clock_freq = console_timing == 0 ? 60 * 228 * 262 : 50 * 228 * 312;
   readout->u_thresh   = U_SUPP * (1. - exp(-TRIPPOINT_LINES * 228 / readout->clock_freq
            / (R_POT + R0) / C));
}

static void update_charge(analog_readout_t *readout, uint64_t timestamp)
{
   if (readout->is_dumped)
      readout->u *= exp(-(double)(timestamp - readout->timestamp) / R_DUMP / C
            / readout->clock_freq);
   else
   {
      switch (analog_connection_type(readout->connection))
      {
         case ANALOG_CONNECTION_VCC:
            readout->u = U_SUPP * (1 - (1 - readout->u / U_SUPP) *
                  exp(-(double)(timestamp - readout->timestamp)
                     / (analog_connection_resistance(readout->connection) + R0) / C
                     / readout->clock_freq));
            break;

         case ANALOG_CONNECTION_GROUND:
            readout->u *= exp(-(double)(timestamp - readout->timestamp)
                  / (analog_connection_resistance(readout->connection) + R0) / C
                  / readout->clock_freq);
            break;

         default:
            break;
      }
   }

   readout->timestamp = timestamp;
}

void analog_readout_init(analog_readout_t *readout)
{
   readout->u          = 0.0;
   readout->connection = analog_disconnect();
   readout->timestamp  = 0;
   readout->is_dumped  = false;

   set_console_timing(readout, 0);
}

void analog_readout_reset(analog_readout_t *readout, uint64_t timestamp)
{
   analog_readout_init(readout);
   readout->timestamp = timestamp;
}

void analog_readout_vblank(analog_readout_t *readout, uint8_t value, uint64_t timestamp)
{
   update_charge(readout, timestamp);

   readout->is_dumped = (value & 0x80) != 0;
}

uint8_t analog_readout_inpt(analog_readout_t *readout, uint64_t timestamp)
{
   update_charge(readout, timestamp);

   return !readout->is_dumped && readout->u > readout->u_thresh ? 0x80 : 0;
}

void analog_readout_update(analog_readout_t *readout, analog_connection_t connection,
      uint64_t timestamp, uint32_t console_timing)
{
   if (console_timing != readout->console_timing)
      set_console_timing(readout, console_timing);

   if (!analog_connection_equal(connection, readout->connection))
   {
      update_charge(readout, timestamp);

      readout->connection = connection;
   }
}

bool analog_readout_save(const analog_readout_t *readout, serializer_t *out)
{
   serializer_put_double(out, readout->u_thresh);
   serializer_put_double(out, readout->u);

   analog_connection_save(readout->connection, out);
   serializer_put_long(out, readout->timestamp);

   serializer_put_int(out, readout->console_timing);
   serializer_put_double(out, readout->clock_freq);

   serializer_put_bool(out, readout->is_dumped);

   return serializer_ok(out);
}

bool analog_readout_load(analog_readout_t *readout, serializer_t *in)
{
   readout->u_thresh = serializer_get_double(in);
   readout->u        = serializer_get_double(in);

   readout->connection = analog_connection_load(in);
   readout->timestamp  = serializer_get_long(in);

   readout->console_timing = serializer_get_int(in);
   readout->clock_freq     = serializer_get_double(in);

   readout->is_dumped = serializer_get_bool(in);

   return serializer_ok(in);
}

void latched_input_vblank(latched_input_t *input, uint8_t value)
{
   if (value & 0x40)
      input->mode_latched = true;
   else
   {
      input->mode_latched  = false;
      input->latched_value = 0x80;
   }
}

uint8_t latched_input_inpt(latched_input_t *input, bool pin_state)
{
   uint8_t value = pin_state ? 0 : 0x80;

   if (input->mode_latched)
   {
      input->latched_value &= value;
      value = input->latched_value;
   }

   return value;
}
