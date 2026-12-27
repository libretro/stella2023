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

#ifndef TIA_AUDIO_H
#define TIA_AUDIO_H

#include <stddef.h>
#include <stdint.h>

#include <boolean.h>
#include <retro_common_api.h>

#include "serializer.h"

RETRO_BEGIN_DECLS

/* Two samples per scanline; a frame never gets near this many lines */
#define TIA_AUDIO_FRAME_SAMPLES (2 * 1024)

typedef struct tia_audio_channel
{
   uint8_t audc;
   uint8_t audv;
   uint8_t audf;
   uint8_t div_counter;
   uint8_t pulse_counter;
   uint8_t noise_counter;
   bool clock_enable;
   bool noise_feedback;
   bool noise_counter_bit4;
   bool pulse_counter_hold;
} tia_audio_channel_t;

typedef struct tia_audio
{
   uint32_t sample_index;   /* how many pairs there are in the frame */

   int16_t mixing_table_sum[0x1e + 1];
   int16_t mixing_table_individual[0x0f + 1];

   /* The samples of one frame, as pairs */
   int16_t frame[2 * TIA_AUDIO_FRAME_SAMPLES];

   tia_audio_channel_t channel0;
   tia_audio_channel_t channel1;

   uint8_t counter;
   bool is_stereo;      /* each channel has its own side */
} tia_audio_t;

void tia_audio_init(tia_audio_t *audio);
void tia_audio_reset(tia_audio_t *audio);

bool tia_audio_save(const tia_audio_t *audio, serializer_t *out);
bool tia_audio_load(tia_audio_t *audio, serializer_t *in);

void tia_audio_channel_phase0(tia_audio_channel_t *channel);
void tia_audio_phase1(tia_audio_t *audio);

#define tia_audio_channel_audc(channel, value) ((void)((channel)->audc = (value) & 0x0f))
#define tia_audio_channel_audv(channel, value) ((void)((channel)->audv = (value) & 0x0f))
#define tia_audio_channel_audf(channel, value) ((void)((channel)->audf = (value) & 0x1f))

/* One color clock; there are two samples in the 228 of a scanline. 'counter' is
   the one of 'audio', or a copy of it that goes back there at the end. */
#define tia_audio_tick(audio, counter) \
   do \
   { \
      switch (counter) \
      { \
         case 9: \
         case 81: \
            tia_audio_channel_phase0(&(audio)->channel0); \
            tia_audio_channel_phase0(&(audio)->channel1); \
            break; \
         case 37: \
         case 149: \
            tia_audio_phase1(audio); \
            break; \
         default: \
            break; \
      } \
      if (++(counter) == 228) \
         (counter) = 0; \
   } while (0)

RETRO_END_DECLS

#endif
