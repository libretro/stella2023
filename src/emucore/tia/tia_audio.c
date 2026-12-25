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

void tia_audio_channel_phase0(tia_audio_channel_t *channel)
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
   channel->audc = serializer_get_byte(in);
   channel->audv = serializer_get_byte(in);
   channel->audf = serializer_get_byte(in);

   channel->clock_enable       = serializer_get_bool(in);
   channel->noise_feedback     = serializer_get_bool(in);
   channel->noise_counter_bit4 = serializer_get_bool(in);
   channel->pulse_counter_hold = serializer_get_bool(in);

   channel->div_counter   = serializer_get_byte(in);
   channel->pulse_counter = serializer_get_byte(in);
   channel->noise_counter = serializer_get_byte(in);
}

void tia_audio_init(tia_audio_t *audio)
{
   uint8_t i;

   memset(audio, 0, sizeof(*audio));

   for (i = 0; i <= 0x1e; ++i)
      audio->mixing_table_sum[i] = mixing_table_entry(i, 0x1e);
   for (i = 0; i <= 0x0f; ++i)
      audio->mixing_table_individual[i] = mixing_table_entry(i, 0x0f);

   audio->fragment      = audio->frame;
   audio->fragment_size = TIA_AUDIO_FRAME_SAMPLES;
}

void tia_audio_free(tia_audio_t *audio)
{
   free(audio->rewind_samples);
   audio->rewind_samples  = NULL;
   audio->rewind_count    = 0;
   audio->rewind_capacity = 0;
}

void tia_audio_reset(tia_audio_t *audio)
{
   audio->counter      = 0;
   audio->sample_index = 0;

   channel_reset(&audio->channel0);
   channel_reset(&audio->channel1);
}

void tia_audio_set_queue(tia_audio_t *audio, tia_audio_next_fragment_t next,
      void *data, int16_t *fragment, uint32_t fragment_size, bool stereo)
{
   audio->next_fragment      = next;
   audio->next_fragment_data = data;
   audio->fragment           = fragment;
   audio->fragment_size      = fragment_size;
   audio->is_stereo          = stereo;
   audio->has_queue          = true;
   audio->sample_index       = 0;
}

static void add_sample(tia_audio_t *audio, uint8_t sample0, uint8_t sample1)
{
   if (!audio->has_queue)
   {
      /* Always pairs; what doesn't fit is dropped */
      int16_t *pair;

      if (audio->sample_index == audio->fragment_size)
         return;

      pair = &audio->fragment[2 * (size_t)audio->sample_index++];

      if (audio->is_stereo)
      {
         pair[0] = audio->mixing_table_individual[sample0];
         pair[1] = audio->mixing_table_individual[sample1];
      }
      else
         pair[0] = pair[1] = audio->mixing_table_sum[sample0 + sample1];
      return;
   }

   if (audio->is_stereo)
   {
      audio->fragment[2 * (size_t)audio->sample_index]     = audio->mixing_table_individual[sample0];
      audio->fragment[2 * (size_t)audio->sample_index + 1] = audio->mixing_table_individual[sample1];
   }
   else
      audio->fragment[audio->sample_index] = audio->mixing_table_sum[sample0 + sample1];

   if (++audio->sample_index == audio->fragment_size)
   {
      audio->sample_index = 0;
      audio->fragment     = audio->next_fragment(audio->next_fragment_data, audio->fragment);
   }
}

void tia_audio_phase1(tia_audio_t *audio)
{
   uint8_t sample0 = channel_phase1(&audio->channel0);
   uint8_t sample1 = channel_phase1(&audio->channel1);

   add_sample(audio, sample0, sample1);

   if (audio->rewind_mode)
   {
      if (audio->rewind_count == audio->rewind_capacity)
      {
         size_t capacity  = audio->rewind_capacity ? 2 * audio->rewind_capacity : 1024;
         uint8_t *samples = (uint8_t*)realloc(audio->rewind_samples, capacity);

         if (!samples)
            return;
         audio->rewind_samples  = samples;
         audio->rewind_capacity = capacity;
      }
      audio->rewind_samples[audio->rewind_count++] = sample0 | (sample1 << 4);
   }
}

bool tia_audio_save(tia_audio_t *audio, serializer_t *out)
{
   serializer_put_byte(out, audio->counter);

   /* The queue starts out pristine after loading, so we don't need to save
    * any other parts of our state */

   channel_save(&audio->channel0, out);
   channel_save(&audio->channel1, out);

   if (audio->rewind_state)
   {
      serializer_put_long(out, (uint64_t)audio->rewind_count);
      serializer_put_byte_array(out, audio->rewind_samples, audio->rewind_count);
      audio->rewind_count = 0;
   }

   return serializer_ok(out);
}

bool tia_audio_load(tia_audio_t *audio, serializer_t *in)
{
   audio->counter = serializer_get_byte(in);

   channel_load(&audio->channel0, in);
   channel_load(&audio->channel1, in);

   if (audio->rewind_state)
   {
      /* Feed all loaded samples into the audio queue; a damaged count ends
       * with the first sample that isn't there */
      uint64_t count = serializer_get_long(in);

      while (count-- && serializer_ok(in))
      {
         uint8_t sample = serializer_get_byte(in);

         if (serializer_ok(in))
            add_sample(audio, sample & 0x0f, sample >> 4);
      }
   }

   return serializer_ok(in);
}
