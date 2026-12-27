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
#include <stdlib.h>
#include <string.h>

#include "tia_audio.h"

#define R_MAX 30.
#define R     1.

static int16_t mixing_table_entry(uint8_t v, uint8_t v_max)
{
   return (int16_t)floor(0x7fff * (double)v / (double)v_max
         * (R_MAX + R * (double)v_max) / (R_MAX + R * (double)v));
}

static void channel_reset(tia_audio_channel_t *channel)
{
   memset(channel, 0, sizeof(*channel));
}

static void channel_phase0(tia_audio_channel_t *channel)
{
   if (channel->clock_enable)
   {
      channel->noise_counter_bit4 = channel->noise_counter & 0x01;

      switch (channel->audc & 0x03)
      {
         case 0x00:
         case 0x01:
            channel->pulse_counter_hold = false;
            break;

         case 0x02:
            channel->pulse_counter_hold = (channel->noise_counter & 0x1e) != 0x02;
            break;

         case 0x03:
            channel->pulse_counter_hold = !channel->noise_counter_bit4;
            break;
      }

      switch (channel->audc & 0x03)
      {
         case 0x00:
            channel->noise_feedback =
               ((channel->pulse_counter ^ channel->noise_counter) & 0x01) ||
               !(channel->noise_counter || (channel->pulse_counter != 0x0a)) ||
               !(channel->audc & 0x0c);
            break;

         default:
            channel->noise_feedback =
               (((channel->noise_counter & 0x04) ? 1 : 0) ^ (channel->noise_counter & 0x01)) ||
               channel->noise_counter == 0;
            break;
      }
   }

   channel->clock_enable = channel->div_counter == channel->audf;

   if (channel->div_counter == channel->audf || channel->div_counter == 0x1f)
      channel->div_counter = 0;
   else
      ++channel->div_counter;
}

static uint8_t channel_phase1(tia_audio_channel_t *channel)
{
   if (channel->clock_enable)
   {
      bool pulse_feedback = false;

      switch (channel->audc >> 2)
      {
         case 0x00:
            pulse_feedback =
               (((channel->pulse_counter & 0x02) ? 1 : 0) ^ (channel->pulse_counter & 0x01)) &&
               (channel->pulse_counter != 0x0a) &&
               (channel->audc & 0x03);
            break;

         case 0x01:
            pulse_feedback = !(channel->pulse_counter & 0x08);
            break;

         case 0x02:
            pulse_feedback = !channel->noise_counter_bit4;
            break;

         case 0x03:
            pulse_feedback = !((channel->pulse_counter & 0x02) || !(channel->pulse_counter & 0x0e));
            break;

         default:
            break;
      }

      channel->noise_counter >>= 1;
      if (channel->noise_feedback)
         channel->noise_counter |= 0x10;

      if (!channel->pulse_counter_hold)
      {
         channel->pulse_counter = ~(channel->pulse_counter >> 1) & 0x07;

         if (pulse_feedback)
            channel->pulse_counter |= 0x08;
      }
   }

   return (channel->pulse_counter & 0x01) * channel->audv;
}

static void channel_save(const tia_audio_channel_t *channel, serializer_t *out)
{
   serializer_put_byte(out, channel->audc);
   serializer_put_byte(out, channel->audv);
   serializer_put_byte(out, channel->audf);

   serializer_put_bool(out, channel->clock_enable);
   serializer_put_bool(out, channel->noise_feedback);
   serializer_put_bool(out, channel->noise_counter_bit4);
   serializer_put_bool(out, channel->pulse_counter_hold);

   serializer_put_byte(out, channel->div_counter);
   serializer_put_byte(out, channel->pulse_counter);
   serializer_put_byte(out, channel->noise_counter);
}

static void channel_load(tia_audio_channel_t *channel, serializer_t *in)
{
   channel->audc = serializer_get_byte(in) & 0x0f;
   channel->audv = serializer_get_byte(in) & 0x0f;
   channel->audf = serializer_get_byte(in) & 0x1f;

   channel->clock_enable       = serializer_get_bool(in);
   channel->noise_feedback     = serializer_get_bool(in);
   channel->noise_counter_bit4 = serializer_get_bool(in);
   channel->pulse_counter_hold = serializer_get_bool(in);

   channel->div_counter   = serializer_get_byte(in) & 0x1f;
   channel->pulse_counter = serializer_get_byte(in) & 0x0f;
   channel->noise_counter = serializer_get_byte(in) & 0x1f;
}

void tia_audio_init(tia_audio_t *audio)
{
   uint8_t i;

   memset(audio, 0, sizeof(*audio));

   for (i = 0; i <= 0x1e; ++i)
      audio->mixing_table_sum[i] = mixing_table_entry(i, 0x1e);
   for (i = 0; i <= 0x0f; ++i)
      audio->mixing_table_individual[i] = mixing_table_entry(i, 0x0f);
}

void tia_audio_reset(tia_audio_t *audio)
{
   audio->counter       = 0;
   audio->sample_index  = 0;
   audio->clocks_behind = 0;

   channel_reset(&audio->channel0);
   channel_reset(&audio->channel1);
}

static void add_sample(tia_audio_t *audio)
{
   int16_t *pair;
   const uint8_t sample0 = channel_phase1(&audio->channel0);
   const uint8_t sample1 = channel_phase1(&audio->channel1);

   /* What doesn't fit is dropped */
   if (audio->sample_index == TIA_AUDIO_FRAME_SAMPLES)
      return;

   pair = &audio->frame[2 * (size_t)audio->sample_index++];

   if (audio->is_stereo)
   {
      pair[0] = audio->mixing_table_individual[sample0];
      pair[1] = audio->mixing_table_individual[sample1];
   }
   else
      pair[0] = pair[1] = audio->mixing_table_sum[sample0 + sample1];
}

void tia_audio_catch_up(tia_audio_t *audio)
{
   /* What comes next, after the clock with this number of the line */
   static const uint8_t ends[5] = { 9, 37, 81, 149, 227 };
   uint32_t clocks  = audio->clocks_behind;
   uint32_t counter = audio->counter;
   unsigned next    = (counter > 9) + (counter > 37) + (counter > 81) + (counter > 149);

   while (clocks > ends[next] - counter)
   {
      clocks -= ends[next] - counter + 1;
      counter = ends[next] + 1u;

      switch (next++)
      {
         case 0:
         case 2:
            channel_phase0(&audio->channel0);
            channel_phase0(&audio->channel1);
            break;
         case 4:
            counter = 0;
            next    = 0;
            break;
         default:
            add_sample(audio);
            break;
      }
   }
   counter += clocks;
   audio->counter       = (uint8_t)counter;
   audio->clocks_behind = 0;
}

bool tia_audio_save(const tia_audio_t *audio, serializer_t *out)
{
   serializer_put_byte(out, audio->counter);

   channel_save(&audio->channel0, out);
   channel_save(&audio->channel1, out);

   return serializer_ok(out);
}

bool tia_audio_load(tia_audio_t *audio, serializer_t *in)
{
   audio->counter       = serializer_get_byte(in) % 228;
   audio->clocks_behind = 0;

   channel_load(&audio->channel0, in);
   channel_load(&audio->channel1, in);

   return serializer_ok(in);
}
