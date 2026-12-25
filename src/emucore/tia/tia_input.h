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

#ifndef TIA_INPUT_H
#define TIA_INPUT_H

#include <stdint.h>

#include <boolean.h>
#include <retro_common_api.h>

#include "serializer.h"

RETRO_BEGIN_DECLS

/**
  What an analog pin of a controller port is connected to: nothing, or ground
  or Vcc through a resistance in Ohm. The kind is in the upper half of the
  value, the resistance in the lower one.
*/
typedef uint64_t analog_connection_t;

#define ANALOG_CONNECTION_GROUND       0
#define ANALOG_CONNECTION_VCC          1
#define ANALOG_CONNECTION_DISCONNECTED 2

#define analog_connect_to_ground(resistance) ((analog_connection_t)(uint32_t)(resistance))
#define analog_connect_to_vcc(resistance) \
   (((analog_connection_t)ANALOG_CONNECTION_VCC << 32) | (uint32_t)(resistance))
#define analog_disconnect() ((analog_connection_t)ANALOG_CONNECTION_DISCONNECTED << 32)

#define analog_connection_type(c)       ((uint32_t)((c) >> 32))
#define analog_connection_resistance(c) ((uint32_t)(c))

/* The resistance of a pin that isn't connected doesn't matter. */
#define analog_connection_equal(a, b) \
   (analog_connection_type(a) == ANALOG_CONNECTION_DISCONNECTED \
      ? analog_connection_type(b) == ANALOG_CONNECTION_DISCONNECTED : (a) == (b))

void analog_connection_save(analog_connection_t connection, serializer_t *out);
analog_connection_t analog_connection_load(serializer_t *in);

/**
  One of the four paddle inputs of the TIA: a capacitor that is charged
  through the pin, and read as high once it is above a threshold.
*/
typedef struct analog_readout
{
   double u_thresh;
   double u;
   double clock_freq;
   analog_connection_t connection;
   uint64_t timestamp;       /* in color clocks */
   uint32_t console_timing;  /* 0 is NTSC       */
   bool is_dumped;
} analog_readout_t;

void analog_readout_init(analog_readout_t *readout);
void analog_readout_reset(analog_readout_t *readout, uint64_t timestamp);

/* A write to VBLANK, which dumps the capacitor to ground with bit 7. */
void analog_readout_vblank(analog_readout_t *readout, uint8_t value, uint64_t timestamp);

/* The value of bit 7 of the INPT register. */
uint8_t analog_readout_inpt(analog_readout_t *readout, uint64_t timestamp);

void analog_readout_update(analog_readout_t *readout, analog_connection_t connection,
      uint64_t timestamp, uint32_t console_timing);

bool analog_readout_save(const analog_readout_t *readout, serializer_t *out);
bool analog_readout_load(analog_readout_t *readout, serializer_t *in);

/**
  One of the two fire button inputs of the TIA, which VBLANK bit 6 turns into
  a latch that stays low once the button was pressed.
*/
typedef struct latched_input
{
   bool mode_latched;
   uint8_t latched_value;
} latched_input_t;

void latched_input_vblank(latched_input_t *input, uint8_t value);

/* The value of bit 7 of the INPT register, for the state of the pin. */
uint8_t latched_input_inpt(latched_input_t *input, bool pin_state);

RETRO_END_DECLS

#endif
