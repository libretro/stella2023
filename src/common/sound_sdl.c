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

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "sound.h"

#ifdef SOUND_SUPPORT

#include <SDL.h>

#include <compat/strl.h>
#include <retro_atomic.h>

#include "logger.h"
#include "resampler.h"

/**
  A WAV file. The emulation asks for a part of it at any time, and the thread of
  the device takes that over as soon as it needs more. While 'request' is odd it is
  being written; the other thread then tries again the next time.
*/
typedef struct wav
{
   char *path;
   uint8_t *samples;
   uint32_t size;
   SDL_AudioSpec spec;
   SDL_AudioDeviceID device;

   retro_atomic_int_t request;
   retro_atomic_int_t request_position;
   retro_atomic_int_t request_size;

   /* The last request that was taken over, and what remains of it */
   retro_atomic_int_t taken;
   retro_atomic_int_t remaining;
   uint32_t position;         /* for the thread of the device */

   double speed;
   /* For any other speed than 1 */
   SDL_AudioCVT converter;
   uint32_t source_size;      /* what one buffer of the device is made from */
} wav_t;

struct sound
{
   audio_settings_t *settings;   /* lent */
   sound_host_t host;
   char (*devices)[128];
   int num_devices;

   SDL_AudioDeviceID device;
   unsigned device_number;    /* the one that 'device' is */
   SDL_AudioSpec spec;
   retro_atomic_int_t volume; /* percent, 0 if muted */

   resampler_t resampler;
   bool is_open;              /* there is a resampler */
   wav_t wav;
   char about[600];
};

#define get_volume(sound) retro_atomic_load_relaxed_int(&(sound)->volume)

static void say_error(const char *what)
{
   char text[400];

   sprintf(text, "WARNING: %s! \n         %.300s\n", what, SDL_GetError());
   logger_error(text);
}

/* ---------------------------------------------------------------------- */
/* On the threads of the devices                                          */
/* ---------------------------------------------------------------------- */

static void SDLCALL on_samples(void *data, Uint8 *stream, int size)
{
   sound_t *sound = (sound_t*)data;

   if (sound->is_open)
      resampler_run(&sound->resampler, (float*)(void*)stream,
            (unsigned)size / (2 * sizeof(float)), (float)get_volume(sound) / 100.0f);
   else
      memset(stream, 0, (size_t)size);
}

static void SDLCALL on_wav_samples(void *data, Uint8 *stream, int stream_size)
{
   sound_t *sound     = (sound_t*)data;
   wav_t *wav         = &sound->wav;
   uint32_t size      = wav->source_size;
   uint32_t remaining = (uint32_t)retro_atomic_load_relaxed_int(&wav->remaining);
   int taken          = retro_atomic_load_relaxed_int(&wav->taken);
   const int request  = retro_atomic_load_acquire_int(&wav->request);
   const int volume   = SDL_MIX_MAXVOLUME * get_volume(sound) / 100;

   if (request != taken && !(request & 1))
   {
      const uint32_t position = (uint32_t)retro_atomic_load_acquire_int(&wav->request_position);
      const uint32_t length   = (uint32_t)retro_atomic_load_acquire_int(&wav->request_size);

      if (retro_atomic_load_acquire_int(&wav->request) == request)
      {
         wav->position = position;
         remaining     = length;
         taken         = request;
      }
   }

   memset(stream, wav->spec.silence, (size_t)stream_size);
   if (size > remaining)
      size = remaining;
   if (size)
   {
      const uint8_t *samples = wav->samples + wav->position;

      if (wav->converter.needed)
      {
         memcpy(wav->converter.buf, samples, size);
         wav->converter.len = (int)size;
         SDL_ConvertAudio(&wav->converter);
         SDL_MixAudioFormat(stream, wav->converter.buf, wav->spec.format,
               (Uint32)SDL_min(wav->converter.len_cvt, stream_size), volume);
      }
      else
         SDL_MixAudioFormat(stream, samples, wav->spec.format, size, volume);
      wav->position += size;
      remaining     -= size;
   }

   retro_atomic_store_relaxed_int(&wav->remaining, (int)remaining);
   retro_atomic_store_release_int(&wav->taken, taken);
}

/* ---------------------------------------------------------------------- */
/* WAV files                                                              */
/* ---------------------------------------------------------------------- */

/* The device may not run. A file is made for the frame rate of the console, so
   it is played as fast as that. */
static bool wav_set_speed(wav_t *wav, double speed)
{
   uint32_t frame;

   wav->speed = speed;
   if (!wav->device)
      return true;

   free(wav->converter.buf);
   memset(&wav->converter, 0, sizeof(wav->converter));
   wav->source_size = wav->spec.size;

   frame = SDL_AUDIO_BITSIZE(wav->spec.format) / 8 * wav->spec.channels;
   if (speed != 1.0)
   {
      const uint32_t size = (uint32_t)(wav->spec.size / speed / frame + 0.5) * frame;

      if (size && SDL_BuildAudioCVT(&wav->converter, wav->spec.format, wav->spec.channels,
               wav->spec.freq, wav->spec.format, wav->spec.channels,
               (int)((double)wav->spec.freq * wav->spec.size / size + 0.5)) > 0)
      {
         if (!(wav->converter.buf = (Uint8*)malloc((size_t)size * wav->converter.len_mult)))
         {
            wav->converter.needed = 0;
            return false;
         }
         wav->source_size = size;
      }
   }
   return true;
}

void sound_stop_wav(sound_t *sound)
{
   wav_t *wav         = &sound->wav;
   const double speed = wav->speed;

   if (wav->device)
      SDL_CloseAudioDevice(wav->device);
   if (wav->samples)
      SDL_FreeWAV(wav->samples);
   free(wav->path);
   free(wav->converter.buf);

   memset(wav, 0, sizeof(*wav));
   wav->speed = speed;
   retro_atomic_int_init(&wav->request, 0);
   retro_atomic_int_init(&wav->request_position, 0);
   retro_atomic_int_init(&wav->request_size, 0);
   retro_atomic_int_init(&wav->taken, 0);
   retro_atomic_int_init(&wav->remaining, 0);
}

static const char *get_device(const sound_t *sound)
{
   return sound->device_number ? sound->devices[sound->device_number] : NULL;
}

static bool load_wav(sound_t *sound, const char *path)
{
   wav_t *wav = &sound->wav;
   SDL_AudioSpec wanted;

   sound_stop_wav(sound);
   if (!SDL_LoadWAV(path, &wanted, &wav->samples, &wav->size))
      return false;
   if (!(wav->path = (char*)malloc(strlen(path) + 1)))
      return false;
   strcpy(wav->path, path);

   wanted.callback = on_wav_samples;
   wanted.userdata = sound;
   /* All of the rest is there before it starts. */
   if (!(wav->device = SDL_OpenAudioDevice(get_device(sound), 0, &wanted, &wav->spec, 0)))
      return false;
   return wav_set_speed(wav, wav->speed);
}

bool sound_play_wav(sound_t *sound, const char *path, uint32_t position, uint32_t length)
{
   int request;
   wav_t *wav        = &sound->wav;
   const bool is_new = !wav->device || strcmp(path, wav->path);

   if (is_new && !load_wav(sound, path))
   {
      sound_stop_wav(sound);
      return false;
   }
   if (position > wav->size)
      return false;
   if (!length || length > wav->size - position)
      length = wav->size - position;

   request = (int)(((unsigned)retro_atomic_load_relaxed_int(&wav->request) + 1) & 0x7fffffff);
   retro_atomic_store_release_int(&wav->request, request);
   retro_atomic_store_release_int(&wav->request_position, (int)position);
   retro_atomic_store_release_int(&wav->request_size, (int)length);
   retro_atomic_store_release_int(&wav->request, (int)(((unsigned)request + 1) & 0x7fffffff));

   if (is_new)
      SDL_PauseAudioDevice(wav->device, 0);
   return true;
}

uint32_t sound_wav_size(sound_t *sound)
{
   wav_t *wav = &sound->wav;

   if (retro_atomic_load_acquire_int(&wav->taken) != retro_atomic_load_relaxed_int(&wav->request))
      return (uint32_t)retro_atomic_load_relaxed_int(&wav->request_size);
   return (uint32_t)retro_atomic_load_relaxed_int(&wav->remaining);
}

/* ---------------------------------------------------------------------- */
/* The device                                                             */
/* ---------------------------------------------------------------------- */

static bool find_devices(sound_t *sound)
{
   int i;
   char text[180];
   const int count = SDL_max(SDL_GetNumAudioDevices(0), 0);

   if (!(sound->devices = (char(*)[128])malloc((size_t)(count + 1) * sizeof(*sound->devices))))
      return false;
   sound->num_devices = count + 1;
   strcpy(sound->devices[0], "Default");

   sprintf(text, "Supported audio devices (%d):", count);
   logger_debug(text);
   for (i = 1; i <= count; i++)
   {
      const char *name = SDL_GetAudioDeviceName(i - 1, 0);

      strlcpy(sound->devices[i], name ? name : "", sizeof(sound->devices[i]));
      sprintf(text, "  %d: %s", i, sound->devices[i]);
      logger_debug(text);
   }
   return true;
}

static bool open_device(sound_t *sound)
{
   SDL_AudioSpec wanted;
   const unsigned device = audio_settings_device(sound->settings);

   memset(&wanted, 0, sizeof(wanted));
   wanted.freq     = (int)audio_settings_sample_rate(sound->settings);
   wanted.format   = AUDIO_F32SYS;
   wanted.channels = 2;
   wanted.samples  = (Uint16)audio_settings_fragment_size(sound->settings);
   wanted.callback = on_samples;
   wanted.userdata = sound;

   if (sound->device)
      SDL_CloseAudioDevice(sound->device);
   sound->device_number = SDL_min(device, (unsigned)sound->num_devices - 1);
   sound->device        = SDL_OpenAudioDevice(get_device(sound), 0, &wanted, &sound->spec,
         SDL_AUDIO_ALLOW_FREQUENCY_CHANGE);
   if (!sound->device)
      say_error("Couldn't open SDL audio device");
   return sound->device != 0;
}

sound_t *sound_new(audio_settings_t *settings, const sound_host_t *host)
{
   sound_t *sound = (sound_t*)calloc(1, sizeof(*sound));

   if (!sound)
      return NULL;
   sound->settings  = settings;
   sound->host      = *host;
   sound->wav.speed = 1.0;
   retro_atomic_int_init(&sound->volume, 0);
   sound_stop_wav(sound);

   if (SDL_InitSubSystem(SDL_INIT_AUDIO) < 0)
      say_error("Failed to initialize SDL audio system");
   if (!find_devices(sound))
   {
      sound_free(sound);
      return NULL;
   }
   if (SDL_WasInit(SDL_INIT_AUDIO))
      open_device(sound);
   return sound;
}

static void close_queue(sound_t *sound)
{
   char text[60];

   if (!sound->is_open)
      return;
   if (sound->resampler.underruns)
   {
      sprintf(text, "audio buffer underruns: %u", sound->resampler.underruns);
      logger_info(text);
   }
   resampler_free(&sound->resampler);
   sound->is_open = false;
}

void sound_free(sound_t *sound)
{
   if (!sound)
      return;
   sound_stop_wav(sound);
   if (sound->device)
      SDL_CloseAudioDevice(sound->device);
   close_queue(sound);
   free(sound->devices);
   free(sound);
   if (SDL_WasInit(SDL_INIT_AUDIO))
      SDL_QuitSubSystem(SDL_INIT_AUDIO);
}

static void describe(sound_t *sound, bool is_stereo)
{
   static const char *const presets[] = {
      "Custom", "Low quality, medium lag", "High quality, medium lag", "High quality, low lag",
      "Ultra quality, minimal lag"
   };
   static const char *const qualities[] = {
      "nearest neighbor", "Lanczos (a = 2)", "Lanczos (a = 3)"
   };
   char text[sizeof(sound->about)];
   audio_settings_t *settings = sound->settings;
   const int quality          = audio_settings_resampling_quality(settings);

   sprintf(text, "Sound enabled:\n"
         "  Volume:   %u%%\n"
         "  Device:   %s\n"
         "  Channels: %d (%s)\n"
         "  Preset:   %s\n"
         "    Fragment size: %d bytes\n"
         "    Sample rate:   %d Hz\n"
         "    Resampling:    Quality %d, %s\n"
         "    Headroom:      %.1f frames\n"
         "    Buffer size:   %.1f frames\n",
         audio_settings_volume(settings), sound->devices[sound->device_number],
         sound->spec.channels, is_stereo ? "Stereo" : "Mono",
         presets[audio_settings_preset(settings) - AUDIO_PRESET_CUSTOM], sound->spec.samples,
         sound->spec.freq, quality, qualities[quality - RESAMPLING_NEAREST],
         0.5 * audio_settings_headroom(settings), 0.5 * audio_settings_buffer_size(settings));
   if (strcmp(text, sound->about))
   {
      strcpy(sound->about, text);
      logger_info(text);
   }
}

void sound_open(sound_t *sound, audio_queue_t *queue, const emulation_timing_t *timing)
{
   static const uint8_t taps[] = { 0, 4, 6 };
   audio_settings_t *settings  = sound->settings;

   /* The callback doesn't run any more after this. */
   sound_pause(sound, true);
   close_queue(sound);
   if (!queue)
      return;

   /* Only when necessary */
   if (audio_settings_sample_rate(settings) != (unsigned)sound->spec.freq ||
         audio_settings_fragment_size(settings) != sound->spec.samples ||
         audio_settings_device(settings) != sound->device_number)
      open_device(sound);

   wav_set_speed(&sound->wav, 262 * 60 * 2.0 / timing->audio_sample_rate);

   queue->ignore_overflows = !audio_settings_enabled(settings);
   if (!audio_settings_enabled(settings))
   {
      logger_info("Sound disabled\n");
      return;
   }
   if (!sound->device)
      return;

   sound_set_volume(sound, audio_settings_volume(settings));
   sound->is_open = resampler_init(&sound->resampler, queue, timing->prebuffer_fragments,
         timing->audio_sample_rate, (unsigned)sound->spec.freq,
         taps[audio_settings_resampling_quality(settings) - RESAMPLING_NEAREST]);
   describe(sound, queue->is_stereo);
   sound_pause(sound, false);
}

bool sound_pause(sound_t *sound, bool pause)
{
   bool was_paused;

   if (!sound->device)
      return false;
   was_paused = SDL_GetAudioDeviceStatus(sound->device) == SDL_AUDIO_PAUSED;
   SDL_PauseAudioDevice(sound->device, pause);
   if (sound->wav.device)
      SDL_PauseAudioDevice(sound->wav.device, pause);
   return was_paused;
}

void sound_enable(sound_t *sound, bool enable)
{
   sound_mute(sound, !enable);
   sound_pause(sound, !enable);
}

/* ---------------------------------------------------------------------- */
/* Volume                                                                 */
/* ---------------------------------------------------------------------- */

void sound_set_volume(sound_t *sound, unsigned percent)
{
   if (!sound->device || percent > 100)
      return;
   audio_settings_set(sound->settings, SETTING_AUDIO_VOLUME, (int)percent);
   retro_atomic_store_relaxed_int(&sound->volume,
         audio_settings_enabled(sound->settings) ? (int)percent : 0);
}

void sound_mute(sound_t *sound, bool mute)
{
   if (mute)
      retro_atomic_store_relaxed_int(&sound->volume, 0);
   else
      sound_set_volume(sound, audio_settings_volume(sound->settings));
}

void sound_toggle_mute(sound_t *sound)
{
   const bool was_muted = !get_volume(sound);

   sound_mute(sound, !was_muted);
   sound->host.message(sound->host.data, !audio_settings_enabled(sound->settings) ?
         "Sound disabled" : was_muted ? "Sound unmuted" : "Sound muted");
}

void sound_change_volume(sound_t *sound, int direction)
{
   char text[20];
   int percent = (int)audio_settings_volume(sound->settings) + direction * 2;

   percent = SDL_max(SDL_min(percent, 100), 0);
   if (percent && direction && !audio_settings_enabled(sound->settings))
   {
      sound_enable(sound, true);
      sound->host.enabled(sound->host.data);
   }
   sound_set_volume(sound, (unsigned)percent);

   if (percent)
      sprintf(text, "%d%%", percent);
   else
      strcpy(text, "Off");
   sound->host.gauge(sound->host.data, "Volume", text, percent, 0, 100);
}

int sound_num_devices(const sound_t *sound)
{
   return sound->num_devices;
}

const char *sound_device_name(const sound_t *sound, int device)
{
   return sound->devices[device];
}

#else /* SOUND_SUPPORT */

struct sound
{
   int unused;
};

sound_t *sound_new(audio_settings_t *settings, const sound_host_t *host)
{
   (void)settings;
   (void)host;
   return (sound_t*)calloc(1, sizeof(sound_t));
}

void sound_free(sound_t *sound)
{
   free(sound);
}

void sound_open(sound_t *sound, audio_queue_t *queue, const emulation_timing_t *timing)
{
   (void)sound;
   (void)timing;
   if (queue)
      queue->ignore_overflows = true;
}

bool sound_pause(sound_t *sound, bool pause)
{
   (void)sound;
   (void)pause;
   return false;
}

int sound_num_devices(const sound_t *sound)
{
   (void)sound;
   return 1;
}

const char *sound_device_name(const sound_t *sound, int device)
{
   (void)sound;
   (void)device;
   return "None";
}

bool sound_play_wav(sound_t *sound, const char *path, uint32_t position, uint32_t length)
{
   (void)sound;
   (void)path;
   (void)position;
   (void)length;
   return false;
}

uint32_t sound_wav_size(sound_t *sound)                { (void)sound; return 0; }
void sound_enable(sound_t *sound, bool enable)         { (void)sound; (void)enable; }
void sound_mute(sound_t *sound, bool mute)             { (void)sound; (void)mute; }
void sound_toggle_mute(sound_t *sound)                 { (void)sound; }
void sound_set_volume(sound_t *sound, unsigned percent) { (void)sound; (void)percent; }
void sound_change_volume(sound_t *sound, int direction) { (void)sound; (void)direction; }
void sound_stop_wav(sound_t *sound)                    { (void)sound; }

#endif /* SOUND_SUPPORT */
