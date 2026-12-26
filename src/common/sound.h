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

#ifndef SOUND_H
#define SOUND_H

#include <stdint.h>

#include <boolean.h>
#include <retro_common_api.h>

#include "audio_queue.h"
#include "audio_settings.h"
#include "emulation_timing.h"

RETRO_BEGIN_DECLS

typedef struct sound_host
{
   void *data;
   void (*message)(void *data, const char *text);
   void (*gauge)(void *data, const char *what, const char *text, int value, int min, int max);
   /* The sound was enabled; the console has to call sound_open(). */
   void (*enabled)(void *data);
} sound_host_t;

/**
  The sound device. Without SOUND_SUPPORT there is none, and nothing of this does
  anything. Only one thread may use it at a time.
*/
typedef struct sound sound_t;

/* NULL if there is no memory; without a device there is just no sound. The
   settings are lent. */
sound_t *sound_new(audio_settings_t *settings, const sound_host_t *host);
void sound_free(sound_t *sound);

/* Where the sound comes from. Any other queue isn't used any more afterwards;
   with NULL there is none. */
void sound_open(sound_t *sound, audio_queue_t *queue, const emulation_timing_t *timing);

void sound_enable(sound_t *sound, bool enable);
void sound_mute(sound_t *sound, bool mute);
void sound_toggle_mute(sound_t *sound);
/* Returns whether it was paused. */
bool sound_pause(sound_t *sound, bool pause);
void sound_set_volume(sound_t *sound, unsigned percent);
void sound_change_volume(sound_t *sound, int direction);

/* The first one is that of the system. */
int sound_num_devices(const sound_t *sound);
const char *sound_device_name(const sound_t *sound, int device);

/* From 'position' on; a 'length' of 0 is all of the rest. Both are in bytes. */
bool sound_play_wav(sound_t *sound, const char *path, uint32_t position, uint32_t length);
void sound_stop_wav(sound_t *sound);
/* What remains to be played, in bytes */
uint32_t sound_wav_size(sound_t *sound);

RETRO_END_DECLS

#endif /* SOUND_H */
