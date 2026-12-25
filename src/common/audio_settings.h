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

#ifndef AUDIO_SETTINGS_H
#define AUDIO_SETTINGS_H

#include <boolean.h>

#include <retro_common_api.h>

#include "settings.h"

RETRO_BEGIN_DECLS

enum audio_preset
{
   AUDIO_PRESET_CUSTOM = 1,
   AUDIO_PRESET_LOW_QUALITY_MEDIUM_LAG,
   AUDIO_PRESET_HIGH_QUALITY_MEDIUM_LAG,
   AUDIO_PRESET_HIGH_QUALITY_LOW_LAG,
   AUDIO_PRESET_ULTRA_QUALITY_MINIMAL_LAG
};

enum resampling_quality
{
   RESAMPLING_NEAREST = 1,
   RESAMPLING_LANCZOS_2,
   RESAMPLING_LANCZOS_3
};

#define SETTING_AUDIO_PRESET             "audio.preset"
#define SETTING_AUDIO_SAMPLE_RATE        "audio.sample_rate"
#define SETTING_AUDIO_FRAGMENT_SIZE      "audio.fragment_size"
#define SETTING_AUDIO_BUFFER_SIZE        "audio.buffer_size"
#define SETTING_AUDIO_HEADROOM           "audio.headroom"
#define SETTING_AUDIO_RESAMPLING_QUALITY "audio.resampling_quality"
#define SETTING_AUDIO_STEREO             "audio.stereo"
#define SETTING_AUDIO_VOLUME             "audio.volume"
#define SETTING_AUDIO_DEVICE             "audio.device"
#define SETTING_AUDIO_ENABLED            "audio.enabled"
#define SETTING_AUDIO_DPC_PITCH          "audio.dpc_pitch"

/* The same as in the defaults of settings.c */
#define AUDIO_DEFAULT_PRESET             AUDIO_PRESET_HIGH_QUALITY_MEDIUM_LAG
#define AUDIO_DEFAULT_SAMPLE_RATE        44100
#define AUDIO_DEFAULT_FRAGMENT_SIZE      512
#define AUDIO_DEFAULT_BUFFER_SIZE        3
#define AUDIO_DEFAULT_HEADROOM           2
#define AUDIO_DEFAULT_RESAMPLING_QUALITY RESAMPLING_LANCZOS_2
#define AUDIO_DEFAULT_STEREO             false
#define AUDIO_DEFAULT_VOLUME             80
#define AUDIO_DEFAULT_DEVICE             0
#define AUDIO_DEFAULT_ENABLED            true
#define AUDIO_DEFAULT_DPC_PITCH          20000

#define AUDIO_MAX_BUFFER_SIZE            10
#define AUDIO_MAX_HEADROOM               10

/**
  How to play the sound. All of it is up to the preset, unless that is the
  custom one, which stands for the single settings.
*/
typedef struct audio_settings
{
   settings_t *settings;
   enum audio_preset preset;
   /* Without this, changes stay here instead of getting to the settings. */
   bool persistent;
} audio_settings_t;

/* Replace what makes no sense. */
void audio_settings_normalize(settings_t *settings);

void audio_settings_init(audio_settings_t *audio, settings_t *settings);

enum audio_preset audio_settings_preset(audio_settings_t *audio);
unsigned audio_settings_sample_rate(audio_settings_t *audio);
unsigned audio_settings_fragment_size(audio_settings_t *audio);
unsigned audio_settings_buffer_size(audio_settings_t *audio);
unsigned audio_settings_headroom(audio_settings_t *audio);
enum resampling_quality audio_settings_resampling_quality(audio_settings_t *audio);
unsigned audio_settings_volume(const audio_settings_t *audio);
unsigned audio_settings_dpc_pitch(const audio_settings_t *audio);

#define audio_settings_stereo(audio) \
   settings_get_bool((audio)->settings, SETTING_AUDIO_STEREO)
#define audio_settings_device(audio) \
   ((unsigned)settings_get_int((audio)->settings, SETTING_AUDIO_DEVICE))
#define audio_settings_enabled(audio) \
   settings_get_bool((audio)->settings, SETTING_AUDIO_ENABLED)

void audio_settings_set_preset(audio_settings_t *audio, enum audio_preset preset);
/* Any of the other settings, by its name; a switch is 0 or 1. */
void audio_settings_set(audio_settings_t *audio, const char *key, int value);

RETRO_END_DECLS

#endif /* AUDIO_SETTINGS_H */
