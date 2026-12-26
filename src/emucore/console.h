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

#ifndef CONSOLE_H
#define CONSOLE_H

#include <stdint.h>

#include <boolean.h>
#include <retro_common_api.h>

#include "audio_queue.h"
#include "audio_settings.h"
#include "cart_create.h"
#include "cartridge.h"
#include "controller.h"
#include "emulation_timing.h"
#include "events.h"
#include "machine.h"
#include "properties.h"
#include "settings.h"

RETRO_BEGIN_DECLS

/**
  A 2600 as somebody would have it at home: a machine, the cartridge and the
  controllers that are plugged in, the kind of TV it is made for, and
  everything that can be changed while it runs.
*/

enum display_format
{
   DISPLAY_FORMAT_AUTO = 0,
   DISPLAY_FORMAT_NTSC,
   DISPLAY_FORMAT_PAL,
   DISPLAY_FORMAT_SECAM,
   DISPLAY_FORMAT_NTSC50,
   DISPLAY_FORMAT_PAL60,
   DISPLAY_FORMAT_SECAM60,
   DISPLAY_NUM_FORMATS
};

/* What is around the console. All of these are needed unless it is said that
   they may be NULL. */
typedef struct console_host
{
   void *data;

   void (*message)(void *data, const char *text);
   void (*gauge)(void *data, const char *what, const char *value_text,
                 int value, int min, int max);

   /* Show the picture anew, whose size, format or timing has changed */
   void (*open_video)(void *data);
   /* The format has changed. If the picture is on the screen, show it anew and
      return true. */
   bool (*format_changed)(void *data);
   /* The settings for the look of the picture have changed */
   void (*filter_changed)(void *data);
   /* 'blend' is in percent, or -1 for no change of it */
   void (*set_phosphor)(void *data, bool enable, int blend);
   bool (*has_phosphor)(void *data);
   /* The picture has begun or stopped to flicker */
   void (*phosphor_detected)(void *data, bool enable);

   /* Play from this queue, and no longer from any other one; NULL is silence.
      Can be NULL itself if the samples are taken from the TIA. */
   void (*open_audio)(void *data, audio_queue_t *queue, const emulation_timing_t *timing);

   /* Define what the keys and joysticks do for a controller that will be in
      this jack. The other two are those on a QuadTari. */
   void (*map_controller)(void *data, enum controller_type type, enum controller_jack jack,
                          enum controller_type first, enum controller_type second);
   /* There are new controllers, and the old ones are gone */
   void (*controllers_changed)(void *data);

   /* The other set of settings (developer or player) is in use now */
   void (*mode_changed)(void *data);
   /* Whether states are recorded, so that they can be played backwards */
   bool (*is_recording)(void *data);

   controller_host_t controllers;
} console_host_t;

/* All of it is lent for as long as there is the console, but for the host. */
typedef struct console_config
{
   console_host_t host;
   settings_t *settings;
   audio_settings_t *audio_settings;
   properties_t *properties;
   cartridge_t *cart;
   events_t *events;
   rng_t *rng;
   uint32_t seed;
   const char *rom_name;      /* of the file, which may tell the format */
} console_config_t;

typedef struct console
{
   console_config_t config;
   machine_t *machine;
   controller_t *controllers[2];      /* left and right */
   audio_queue_t *audio_queue;
   emulation_timing_t timing;

   /* What was chosen, and what that is (never DISPLAY_FORMAT_AUTO) */
   enum display_format chosen_format;
   enum display_format format;
   bool format_detected;              /* by looking at the picture */
   char format_text[16];
} console_t;

/* Find the properties of a ROM, put the options in their place, and make its
   cartridge. It gets this name if it has none. 'source' needs the MD5, but no
   type. NULL if it isn't possible, for the reason that 'source' has then. */
cartridge_t *console_open_cart(cart_source_t *source, const char *name,
                               properties_set_t *known, properties_t *properties);

/* What all controllers have in common */
void console_load_controller_settings(const settings_t *settings);

/* NULL if there is no memory. */
console_t *console_new(const console_config_t *config);
void console_delete(console_t *console);

/* Put the options that stand for properties in their place, and with 'cart_only'
   just those that are needed to make a cartridge. */
void console_apply_options(properties_t *properties, const settings_t *settings,
                           bool cart_only);

/* The properties have been replaced. */
void console_properties_changed(console_t *console);

/* Plug in the controllers that the properties ask for. */
void console_set_controllers(console_t *console);
/* Write what they keep in files, and give them back. */
void console_close_controllers(console_t *console);

/* The switch for that is where the settings say. */
bool console_check_7800(console_t *console);

const char *display_format_name(enum display_format format);
/* With a star behind it if it was detected. Lent until the next call. */
const char *console_format_text(console_t *console);
void console_set_format(console_t *console, enum display_format format, bool force);
/* Layout, size and position of the picture, by format, settings and properties */
void console_set_picture(console_t *console);
/* How it afterglows, by settings and properties */
void console_set_phosphor(console_t *console);

/* Begin to play with the current settings. */
void console_open_audio(console_t *console);

/* The frame rate for the lines of the last frame, and the nominal one */
float console_frame_rate(const console_t *console);
int console_refresh_rate(const console_t *console);

/* Mangle RAM and TIA, as a bad contact at the power switch does. */
void console_fry(console_t *console);

/**
  What the player can change. 'direction' is 1 or -1 for the next or the
  previous value, and what is just on or off is switched by either of them.
  With 0 nothing is changed. All of them tell about the current value.
*/
void console_change_format(console_t *console, int direction);
void console_change_left_controller(console_t *console, int direction);
void console_change_right_controller(console_t *console, int direction);
void console_change_swap_ports(console_t *console, int direction);
void console_change_swap_paddles(console_t *console, int direction);
void console_change_paddle_center_x(console_t *console, int direction);
void console_change_paddle_center_y(console_t *console, int direction);
void console_change_paddle_range(console_t *console, int direction);
void console_change_auto_fire(console_t *console, int direction);
void console_change_auto_fire_rate(console_t *console, int direction);

void console_change_interpolation(console_t *console, int direction);
void console_change_aspect_ratio(console_t *console, int direction);
void console_change_vcenter(console_t *console, int direction);
void console_change_vsize(console_t *console, int direction);
void console_change_phosphor(console_t *console, int direction);
void console_change_phosphor_mode(console_t *console, int direction);
void console_change_phosphor_blend(console_t *console, int direction);
void console_change_turbo(console_t *console, int direction);
void console_change_speed(console_t *console, int direction);

void console_change_developer(console_t *console, int direction);
void console_change_color_loss(console_t *console, int direction);
void console_change_fixed_colors(console_t *console, int direction);
void console_change_jitter(console_t *console, int direction);
void console_change_jitter_sense(console_t *console, int direction);
void console_change_jitter_recovery(console_t *console, int direction);

/* One of enum tia_bit, or all of them for 0 */
void console_change_object(console_t *console, unsigned bit, int direction);
void console_change_collision(console_t *console, unsigned bit, int direction);

RETRO_END_DECLS

#endif /* CONSOLE_H */
