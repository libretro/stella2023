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

#include "audio_settings.h"

typedef struct preset_values
{
   unsigned sample_rate;
   unsigned fragment_size;
   unsigned buffer_size;
   unsigned headroom;
   enum resampling_quality resampling_quality;
} preset_values_t;

/* Beginning with the one that follows the custom preset */
static const preset_values_t presets[] = {
   { 44100, 1024, 6, 5, RESAMPLING_NEAREST },
   { 44100, 1024, 6, 5, RESAMPLING_LANCZOS_2 },
   { 48000,  512, 3, 2, RESAMPLING_LANCZOS_2 },
   { 96000,  128, 0, 0, RESAMPLING_LANCZOS_3 }
};

#define values_of(audio) \
   (&presets[(audio)->preset - AUDIO_PRESET_LOW_QUALITY_MEDIUM_LAG])

#define is_preset(number) \
   ((number) >= AUDIO_PRESET_CUSTOM && (number) <= AUDIO_PRESET_ULTRA_QUALITY_MINIMAL_LAG)
#define is_resampling_quality(number) \
   ((number) >= RESAMPLING_NEAREST && (number) <= RESAMPLING_LANCZOS_3)

/* The value of a setting, or something else if it isn't positive */
static unsigned positive(const audio_settings_t *audio, const char *key, unsigned otherwise)
{
   const int value = settings_get_int(audio->settings, key);

   return value <= 0 ? otherwise : (unsigned)value;
}

static void keep_in_range(settings_t *settings, const char *key, int max, int otherwise)
{
   const int value = settings_get_int(settings, key);

   if (value < 0 || value > max)
      settings_set_int(settings, key, otherwise);
}

void audio_settings_normalize(settings_t *settings)
{
   if (!is_preset(settings_get_int(settings, SETTING_AUDIO_PRESET)))
      settings_set_int(settings, SETTING_AUDIO_PRESET, AUDIO_DEFAULT_PRESET);

   switch (settings_get_int(settings, SETTING_AUDIO_SAMPLE_RATE))
   {
      case 44100:
      case 48000:
      case 96000:
         break;
      default:
         settings_set_int(settings, SETTING_AUDIO_SAMPLE_RATE, AUDIO_DEFAULT_SAMPLE_RATE);
         break;
   }

   switch (settings_get_int(settings, SETTING_AUDIO_FRAGMENT_SIZE))
   {
      case 128:
      case 256:
      case 512:
      case 1024:
      case 2048:
      case 4096:
         break;
      default:
         settings_set_int(settings, SETTING_AUDIO_FRAGMENT_SIZE, AUDIO_DEFAULT_FRAGMENT_SIZE);
         break;
   }

   keep_in_range(settings, SETTING_AUDIO_BUFFER_SIZE, AUDIO_MAX_BUFFER_SIZE,
         AUDIO_DEFAULT_BUFFER_SIZE);
   keep_in_range(settings, SETTING_AUDIO_HEADROOM, AUDIO_MAX_HEADROOM,
         AUDIO_DEFAULT_HEADROOM);

   if (!is_resampling_quality(settings_get_int(settings, SETTING_AUDIO_RESAMPLING_QUALITY)))
      settings_set_int(settings, SETTING_AUDIO_RESAMPLING_QUALITY,
            AUDIO_DEFAULT_RESAMPLING_QUALITY);

   keep_in_range(settings, SETTING_AUDIO_VOLUME, 100, AUDIO_DEFAULT_VOLUME);
}

/* The preset may have been changed in the settings meanwhile */
static bool is_custom(audio_settings_t *audio)
{
   if (audio->persistent)
   {
      const int preset = settings_get_int(audio->settings, SETTING_AUDIO_PRESET);

      audio->preset = is_preset(preset) ? (enum audio_preset)preset : AUDIO_DEFAULT_PRESET;
   }
   return audio->preset == AUDIO_PRESET_CUSTOM;
}

void audio_settings_init(audio_settings_t *audio, settings_t *settings)
{
   audio->settings   = settings;
   audio->persistent = true;
   is_custom(audio);
}

enum audio_preset audio_settings_preset(audio_settings_t *audio)
{
   is_custom(audio);
   return audio->preset;
}

unsigned audio_settings_sample_rate(audio_settings_t *audio)
{
   return is_custom(audio) ?
      positive(audio, SETTING_AUDIO_SAMPLE_RATE, AUDIO_DEFAULT_SAMPLE_RATE) :
      values_of(audio)->sample_rate;
}

unsigned audio_settings_fragment_size(audio_settings_t *audio)
{
   return is_custom(audio) ?
      positive(audio, SETTING_AUDIO_FRAGMENT_SIZE, AUDIO_DEFAULT_FRAGMENT_SIZE) :
      values_of(audio)->fragment_size;
}

unsigned audio_settings_buffer_size(audio_settings_t *audio)
{
   return is_custom(audio) ? positive(audio, SETTING_AUDIO_BUFFER_SIZE, 0) :
      values_of(audio)->buffer_size;
}

unsigned audio_settings_headroom(audio_settings_t *audio)
{
   return is_custom(audio) ? positive(audio, SETTING_AUDIO_HEADROOM, 0) :
      values_of(audio)->headroom;
}

enum resampling_quality audio_settings_resampling_quality(audio_settings_t *audio)
{
   int quality;

   if (!is_custom(audio))
      return values_of(audio)->resampling_quality;

   quality = settings_get_int(audio->settings, SETTING_AUDIO_RESAMPLING_QUALITY);
   return is_resampling_quality(quality) ? (enum resampling_quality)quality :
      AUDIO_DEFAULT_RESAMPLING_QUALITY;
}

unsigned audio_settings_volume(const audio_settings_t *audio)
{
   return positive(audio, SETTING_AUDIO_VOLUME, 0);
}

unsigned audio_settings_dpc_pitch(const audio_settings_t *audio)
{
   return positive(audio, SETTING_AUDIO_DPC_PITCH, 10000);
}

void audio_settings_set_preset(audio_settings_t *audio, enum audio_preset preset)
{
   audio->preset = preset;
   if (audio->persistent)
      settings_set_int(audio->settings, SETTING_AUDIO_PRESET, preset);
}

void audio_settings_set(audio_settings_t *audio, const char *key, int value)
{
   if (!audio->persistent)
      return;
   settings_set_int(audio->settings, key, value);
   audio_settings_normalize(audio->settings);
}
