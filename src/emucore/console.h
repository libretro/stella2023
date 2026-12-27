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

/* What is around the console. All of these are needed. */
typedef struct console_host
{
   void *data;

   /* 'blend' is in percent */
   void (*set_phosphor)(void *data, bool enable, int blend);
   /* The picture has begun or stopped to flicker */
   void (*phosphor_detected)(void *data, bool enable);

   /* Define what the keys and joysticks do for a controller that will be in
      this jack. The other two are those on a QuadTari. */
   void (*map_controller)(void *data, enum controller_type type, enum controller_jack jack,
                          enum controller_type first, enum controller_type second);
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

const char *display_format_name(enum display_format format);
/* With a star behind it if it was detected. Lent until the next call. */
const char *console_format_text(console_t *console);
/* Layout, size and position of the picture, by format, settings and properties */
void console_set_picture(console_t *console);
/* How it afterglows, by settings and properties */
void console_set_phosphor(console_t *console);

/* Begin to play with the current settings. */
void console_open_audio(console_t *console);

/* The nominal frame rate */
int console_refresh_rate(const console_t *console);

RETRO_END_DECLS

#endif /* CONSOLE_H */
