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
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <string/stdstring.h>

#include "bankswitch.h"
#include "cart_cm.h"
#include "console.h"
#include "logger.h"
#include "rom_detect.h"

#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))
#define CLAMP(value, low, high) MIN(MAX(value, low), high)

#define tia_of(console)      (&(console)->machine->tia)
#define settings_of(console) ((console)->config.settings)
#define property_of(console, prop) properties_get((console)->config.properties, prop)
#define property_is(console, prop, text) (!strcmp(property_of(console, prop), text))
#define property_int(console, prop) ((int)strtol(property_of(console, prop), NULL, 10))

typedef struct format_info
{
   const char *name;
   enum console_timing timing;
   bool is_60hz;
} format_info_t;

static const format_info_t formats[DISPLAY_NUM_FORMATS] = {
   { "AUTO",    CONSOLE_NTSC,  true  },
   { "NTSC",    CONSOLE_NTSC,  true  },
   { "PAL",     CONSOLE_PAL,   false },
   { "SECAM",   CONSOLE_SECAM, false },
   { "NTSC50",  CONSOLE_NTSC,  false },
   { "PAL60",   CONSOLE_PAL,   true  },
   { "SECAM60", CONSOLE_SECAM, true  }
};

/* ---------------------------------------------------------------------- */
/* Format of the display                                                  */
/* ---------------------------------------------------------------------- */

const char *display_format_name(enum display_format format)
{
   return formats[format].name;
}

static enum display_format format_from_name(const char *name)
{
   int i;

   for (i = DISPLAY_FORMAT_NTSC; i < DISPLAY_NUM_FORMATS; i++)
      if (!strcmp(formats[i].name, name))
         return (enum display_format)i;
   return DISPLAY_FORMAT_AUTO;
}

/* What tells the format in the name of a file: something that opens a word, the
   word in any case, and what belongs to it, maybe apart from it. The end of it
   has to be seen where 'closed' says so. */
typedef struct format_hint
{
   const char *word;
   const char *suffix;
   bool closed;
   enum display_format format;
} format_hint_t;

static const format_hint_t hints[] = {
   { "NTSC",  "50", false, DISPLAY_FORMAT_NTSC50  },
   { "PAL",   "N",  true,  DISPLAY_FORMAT_NTSC50  },   /* PAL-N */
   { "PAL",   "60", false, DISPLAY_FORMAT_PAL60   },
   { "SECAM", "60", false, DISPLAY_FORMAT_SECAM60 },
   { "NTSC",  "",   true,  DISPLAY_FORMAT_NTSC    },
   { "PAL",   "M",  true,  DISPLAY_FORMAT_NTSC    },   /* PAL-M */
   { "PAL",   "",   true,  DISPLAY_FORMAT_PAL     },
   { "SECAM", "",   true,  DISPLAY_FORMAT_SECAM   }
};

#define is_one_of(c, set) ((c) && strchr(set, c))

/* What follows 'word', or NULL if 'text' doesn't begin with it. */
static const char *skip_word(const char *text, const char *word)
{
   for (; *word; text++, word++)
   {
      const char c = *text >= 'a' && *text <= 'z' ? (char)(*text - ('a' - 'A')) : *text;

      if (c != *word)
         return NULL;
   }
   return text;
}

static enum display_format format_from_file_name(const char *file)
{
   unsigned i;

   for (i = 0; i < sizeof(hints) / sizeof(hints[0]); i++)
   {
      const char *start;

      for (start = file; *start; start++)
      {
         const char *end;

         if (!is_one_of(*start, " _-([<") || !(end = skip_word(start + 1, hints[i].word)))
            continue;
         if (hints[i].suffix[0])
         {
            if (is_one_of(*end, " _-"))
               end++;
            if (!(end = skip_word(end, hints[i].suffix)))
               continue;
         }
         if (!hints[i].closed || is_one_of(*end, " _-)]>."))
            return hints[i].format;
      }
   }
   return DISPLAY_FORMAT_AUTO;
}

/* Press or release what may lead past a title screen. */
static void simulate_input(console_t *console, bool pressed)
{
   static const enum event_type buttons[] = {
      EVENT_ConsoleSelect, EVENT_ConsoleReset,
      EVENT_LeftJoystickFire, EVENT_RightJoystickFire,
      EVENT_LeftPaddleAFire, EVENT_LeftPaddleBFire,
      EVENT_RightPaddleAFire, EVENT_RightPaddleBFire,
      EVENT_LeftDrivingFire, EVENT_RightDrivingFire
   };
   unsigned i;

   for (i = 0; i < sizeof(buttons) / sizeof(buttons[0]); i++)
      events_set(console->config.events, buttons[i], pressed);
   m6532_update(&console->machine->riot);
}

static void run_frames(console_t *console, int frames)
{
   while (frames-- > 0)
      machine_run(console->machine, NULL, MACHINE_FRAME_CYCLES);
}

/* Run the program for a while, and look for lines as a PAL picture has them. */
static enum display_format detect_format(console_t *console, bool reset)
{
   frame_manager_t detector;
   settings_t *settings  = settings_of(console);
   machine_t *machine    = console->machine;
   const bool fast_bios  = settings_get_bool(settings, "fastscbios");

   /* The progress bars of the Supercharger take over 250 frames. It asks for
      this when it is reset. */
   settings_set(settings, "fastscbios", "1");

   frame_manager_init(&detector, FRAME_MANAGER_DETECTOR);
   tia_set_frame_manager(&machine->tia, &detector, true);

   if (reset)
   {
      system_reset(&machine->system, true);
      m6532_update(&machine->riot);
   }

   /* One third is the title screen (if there is one), the rest is the game */
   run_frames(console, 20);
   simulate_input(console, true);
   run_frames(console, 1);
   simulate_input(console, false);
   run_frames(console, 40);

   tia_set_frame_manager(&machine->tia, &machine->frame_manager, false);
   settings_set(settings, "fastscbios", fast_bios ? "1" : "0");

   switch (frame_manager_detected_layout(&detector,
            settings_get_bool(settings, "detectpal60"),
            settings_get_bool(settings, "detectntsc50")))
   {
      case FRAME_LAYOUT_PAL:
         return DISPLAY_FORMAT_PAL;
      case FRAME_LAYOUT_PAL60:
         logger_debug("TV format changed from NTSC to PAL-60");
         return DISPLAY_FORMAT_PAL60;
      case FRAME_LAYOUT_NTSC50:
         logger_debug("TV format changed from PAL to NTSC-50");
         return DISPLAY_FORMAT_NTSC50;
      default:
         return DISPLAY_FORMAT_NTSC;
   }
}

const char *console_format_text(console_t *console)
{
   sprintf(console->format_text, "%.10s%s", formats[console->format].name,
         console->format_detected ? "*" : "");
   return console->format_text;
}

int console_refresh_rate(const console_t *console)
{
   return formats[console->format].is_60hz ? 60 : 50;
}

void console_set_picture(console_t *console)
{
   tia_t *tia        = tia_of(console);
   const bool is_60  = formats[console->format].is_60hz;
   const int vcenter = property_int(console, PROP_DISPLAY_VCENTER);

   tia_set_layout(tia, is_60 ? FRAME_LAYOUT_NTSC : FRAME_LAYOUT_PAL);
   tia_set_adjust_vsize(tia, settings_get_int(settings_of(console), "tia.vsizeadjust"));
   tia_set_vcenter(tia, CLAMP(vcenter, FRAME_MANAGER_MIN_VCENTER, FRAME_MANAGER_MAX_VCENTER));

   console->timing.is_50hz = !is_60;
   console->timing.console = console->machine->system.timing;
   emulation_timing_update(&console->timing);
}

/* ---------------------------------------------------------------------- */
/* Controllers                                                            */
/* ---------------------------------------------------------------------- */

static void init_controller_config(const console_t *console, controller_config_t *config,
                                   enum controller_type type, enum controller_jack jack)
{
   memset(config, 0, sizeof(*config));
   config->events = console->config.events;
   config->system = &console->machine->system;
   config->host   = console->config.host.controllers;
   config->type   = type;
   config->jack   = jack;
}

/* The type if it is known, and else what the program seems to be made for */
static enum controller_type detect_controller(const console_t *console,
                                              enum controller_type type,
                                              enum controller_jack jack, bool on_quad_tari)
{
   size_t size;
   const cartridge_t *cart = console->config.cart;
   const uint8_t *image    = cart->ops->image(cart, &size);

   if (!image || !size)
      return type;
   return rom_detect_controller(image, size, type, jack,
         settings_get_bool(settings_of(console), "rominfo"), on_quad_tari);
}

static void map_controller(const console_t *console, enum controller_type type,
                           enum controller_jack jack, enum controller_type first,
                           enum controller_type second)
{
   console->config.host.map_controller(console->config.host.data, type, jack, first, second);
}

static controller_t *make_controller(const console_t *console, enum controller_type type,
                                     enum controller_jack jack)
{
   controller_config_t config;
   controller_t *controller;
   const settings_t *settings = settings_of(console);

   if (type != CONTROLLER_QUAD_TARI)
      map_controller(console, type, jack, CONTROLLER_UNKNOWN, CONTROLLER_UNKNOWN);

   switch (type)
   {
      case CONTROLLER_PADDLES:
      case CONTROLLER_PADDLES_IAXIS:
      case CONTROLLER_PADDLES_IAXDR:
         paddles_set_center(0, property_int(console, PROP_CONTROLLER_PADDLES_X_CENTER));
         paddles_set_center(1, property_int(console, PROP_CONTROLLER_PADDLES_Y_CENTER));
         paddles_set_sensitivity(settings_get_int(settings, "psense"));
         break;

      case CONTROLLER_COMPUMATE:
         /* It doesn't work without its cartridge, but it may have been chosen */
         type = CONTROLLER_JOYSTICK;
         break;

      default:
         break;
   }

   init_controller_config(console, &config, type, jack);
   config.rom_md5      = property_of(console, PROP_CART_MD5);
   config.serial_port  = settings_get(settings, "avoxport");
   config.swap_paddles = property_is(console, PROP_CONTROLLER_SWAP_PADDLES, "YES");

   if (type == CONTROLLER_QUAD_TARI)
   {
      int i;
      const bool left = jack == CONTROLLER_JACK_LEFT;

      config.attached[0] = controller_type_from_prop(property_of(console,
               left ? PROP_CONTROLLER_LEFT1 : PROP_CONTROLLER_RIGHT1));
      config.attached[1] = controller_type_from_prop(property_of(console,
               left ? PROP_CONTROLLER_LEFT2 : PROP_CONTROLLER_RIGHT2));
      for (i = 0; i < 2; i++)
         if (config.attached[i] == CONTROLLER_UNKNOWN)
            config.attached[i] = detect_controller(console, CONTROLLER_UNKNOWN, jack, true);
   }

   controller = controller_new(&config);
   if (controller && type == CONTROLLER_QUAD_TARI)
      map_controller(console, type, jack, controller_attached(controller, 0)->type,
            controller_attached(controller, 1)->type);
   return controller;
}

/* Instead of those that are plugged in; false if one of them is missing. */
static void plug(console_t *console, controller_t *left, controller_t *right)
{
   if (!left || !right)
   {
      controller_delete(left);
      controller_delete(right);
      return;
   }

   machine_plug(console->machine, left, right);
   controller_delete(console->controllers[0]);
   controller_delete(console->controllers[1]);
   console->controllers[0] = left;
   console->controllers[1] = right;
}

void console_close_controllers(console_t *console)
{
   controller_close(console->controllers[0]);
   controller_close(console->controllers[1]);
}

/* The keyboard of the CompuMate is both of the controllers, and its cartridge
   says which column of it is read. */
static void plug_compumate(console_t *console)
{
   controller_config_t config;
   controller_t *left;
   controller_t *right;
   cart_cm_t *cart = (cart_cm_t*)console->config.cart;

   init_controller_config(console, &config, CONTROLLER_COMPUMATE, CONTROLLER_JACK_LEFT);
   left        = controller_new(&config);
   config.jack = CONTROLLER_JACK_RIGHT;
   right       = controller_new(&config);
   if (left && right)
   {
      cart->column = 0;
      controller_link_compumate(left, right, &cart->column);
      map_controller(console, CONTROLLER_COMPUMATE, CONTROLLER_JACK_LEFT,
            CONTROLLER_UNKNOWN, CONTROLLER_UNKNOWN);
   }
   plug(console, left, right);
}

static void plug_controllers(console_t *console)
{
   char text[200];
   controller_t *left;
   controller_t *right;
   enum controller_type types[2];
   const bool swapped = property_is(console, PROP_CONSOLE_SWAP_PORTS, "YES");

   sprintf(text, "%.190s:", property_of(console, PROP_CART_NAME));
   logger_debug(text);
   types[0] = detect_controller(console,
         controller_type_from_prop(property_of(console, PROP_CONTROLLER_LEFT)),
         swapped ? CONTROLLER_JACK_RIGHT : CONTROLLER_JACK_LEFT, false);
   types[1] = detect_controller(console,
         controller_type_from_prop(property_of(console, PROP_CONTROLLER_RIGHT)),
         swapped ? CONTROLLER_JACK_LEFT : CONTROLLER_JACK_RIGHT, false);

   left  = make_controller(console, types[0], CONTROLLER_JACK_LEFT);
   right = make_controller(console, types[1], CONTROLLER_JACK_RIGHT);
   if (swapped)
      plug(console, right, left);
   else
      plug(console, left, right);
}

void console_set_controllers(console_t *console)
{
   /* The new ones may need the EEPROM file or the serial port of the old ones */
   console_close_controllers(console);

   if (console->config.cart->image_type == BS_CM)
      plug_compumate(console);
   else
      plug_controllers(console);
}

/* ---------------------------------------------------------------------- */
/* Picture                                                                */
/* ---------------------------------------------------------------------- */

static void set_phosphor(const console_t *console, bool enable, int blend)
{
   console->config.host.set_phosphor(console->config.host.data, enable, blend);
}

static const char *const phosphor_modes[4] = { "byrom", "always", "autoon", "auto" };

/* By the ROM for an unknown one */
static int get_phosphor_mode(const console_t *console)
{
   int mode;
   const char *name = settings_get(settings_of(console), "tv.phosphor");

   for (mode = 3; mode > 0; mode--)
      if (!strcmp(name, phosphor_modes[mode]))
         break;
   return mode;
}

void console_set_phosphor(console_t *console)
{
   const int mode       = get_phosphor_mode(console);
   const bool automatic = mode >= 2;

   if (mode == 0)
      set_phosphor(console, property_is(console, PROP_DISPLAY_PHOSPHOR, "YES"),
            property_int(console, PROP_DISPLAY_PP_BLEND));
   else
      set_phosphor(console, !automatic, settings_get_int(settings_of(console), "tv.phosblend"));
   tia_enable_auto_phosphor(tia_of(console), automatic, mode == 2);
}

/* ---------------------------------------------------------------------- */
/* Sound and speed                                                        */
/* ---------------------------------------------------------------------- */

void console_open_audio(console_t *console)
{
   emulation_timing_t *timing = &console->timing;
   audio_settings_t *audio    = console->config.audio_settings;
   const bool stereo          = audio_settings_stereo(audio) ||
      property_is(console, PROP_CART_SOUND, "STEREO");

   timing->playback_rate   = audio_settings_sample_rate(audio);
   timing->playback_period = audio_settings_fragment_size(audio);
   timing->extra_fragments = audio_settings_buffer_size(audio);
   timing->headroom        = audio_settings_headroom(audio);
   timing->speed           = settings_get_bool(settings_of(console), "turbo") ? 50.0 :
      settings_get_double(settings_of(console), "speed");
   emulation_timing_update(timing);

   tia_set_audio_stereo(tia_of(console), stereo);
}

/* ---------------------------------------------------------------------- */
/* The console itself                                                     */
/* ---------------------------------------------------------------------- */

void console_apply_options(properties_t *properties, const settings_t *settings, bool cart_only)
{
   typedef struct option
   {
      const char *key;
      enum property first;
      unsigned count;            /* of properties that follow each other */
   } option_t;
   /* Those of the cartridge come first, and a later one wins */
   static const option_t options[] = {
      { "bs",        PROP_CART_TYPE, 1 },
      { "type",      PROP_CART_TYPE, 1 },
      { "startbank", PROP_CART_START_BANK, 1 },
      { "sp",        PROP_CONSOLE_SWAP_PORTS, 1 },
      { "lc",        PROP_CONTROLLER_LEFT, 1 },
      { "lq1",       PROP_CONTROLLER_LEFT1, 1 },
      { "lq2",       PROP_CONTROLLER_LEFT2, 1 },
      { "rc",        PROP_CONTROLLER_RIGHT, 1 },
      { "rq1",       PROP_CONTROLLER_RIGHT1, 1 },
      { "rq2",       PROP_CONTROLLER_RIGHT2, 1 },
      { "bc",        PROP_CONTROLLER_LEFT, 1 },
      { "bc",        PROP_CONTROLLER_RIGHT, 1 },
      { "aq",        PROP_CONTROLLER_LEFT1, 2 },
      { "aq",        PROP_CONTROLLER_RIGHT1, 2 },
      { "cp",        PROP_CONTROLLER_SWAP_PADDLES, 1 },
      { "ma",        PROP_CONTROLLER_MOUSE_AXIS, 1 },
      { "channels",  PROP_CART_SOUND, 1 },
      { "ld",        PROP_CONSOLE_LEFT_DIFF, 1 },
      { "rd",        PROP_CONSOLE_RIGHT_DIFF, 1 },
      { "tv",        PROP_CONSOLE_TV_TYPE, 1 },
      { "format",    PROP_DISPLAY_FORMAT, 1 },
      { "vcenter",   PROP_DISPLAY_VCENTER, 1 },
      { "pp",        PROP_DISPLAY_PHOSPHOR, 1 },
      { "ppblend",   PROP_DISPLAY_PP_BLEND, 1 },
      { "pxcenter",  PROP_CONTROLLER_PADDLES_X_CENTER, 1 },
      { "pycenter",  PROP_CONTROLLER_PADDLES_Y_CENTER, 1 },
      { "bezelname", PROP_BEZEL_NAME, 1 }
   };
   unsigned i;
   const unsigned count = cart_only ? 3 : sizeof(options) / sizeof(options[0]);

   for (i = cart_only ? 0 : 3; i < count; i++)
   {
      unsigned j;
      const char *value = settings_get(settings, options[i].key);

      for (j = 0; j < options[i].count && value[0]; j++)
         properties_set(properties, (enum property)(options[i].first + j), value);
   }
}

cartridge_t *console_open_cart(cart_source_t *source, const char *name,
                               properties_set_t *known, properties_t *properties)
{
   cartridge_t *cart;

   if (!properties_set_find(known, source->md5, properties, false))
      properties_set(properties, PROP_CART_MD5, source->md5);
   if (!properties_get(properties, PROP_CART_NAME)[0])
      properties_set(properties, PROP_CART_NAME, name);

   /* Only the bankswitch scheme matters at first */
   console_apply_options(properties, source->settings, true);
   source->type = properties_get(properties, PROP_CART_TYPE);
   if (!(cart = cart_create(source)))
      return NULL;

   /* It may be one of several games in the image, which has its own properties */
   if (strcmp(source->md5, properties_get(properties, PROP_CART_MD5)) != 0)
   {
      char of_all[256];

      sprintf(of_all, "%.240s%s", properties_get(properties, PROP_CART_NAME), cart->game);
      if (!properties_set_find(known, source->md5, properties, false))
      {
         properties_set(properties, PROP_CART_MD5, source->md5);
         properties_set(properties, PROP_CART_NAME, of_all);
         properties_set_insert(known, properties);
      }
   }
   console_apply_options(properties, source->settings, false);
   return cart;
}

void console_load_controller_settings(const settings_t *settings)
{
   controller_set_digital_dead_zone(settings_get_int(settings, "joydeadzone"));
   controller_set_analog_dead_zone(settings_get_int(settings, "adeadzone"));
   controller_set_mouse_sensitivity(settings_get_int(settings, "msense"));
   controller_set_auto_fire(settings_get_bool(settings, "autofire"));
   controller_set_auto_fire_rate(settings_get_int(settings, "autofirerate"), true);
   paddles_set_linearity(settings_get_int(settings, "plinear"));
   paddles_set_dejitter_base(settings_get_int(settings, "dejitter.base"));
   paddles_set_dejitter_diff(settings_get_int(settings, "dejitter.diff"));
   paddles_set_digital_sensitivity(settings_get_int(settings, "dsense"));
   driving_set_sensitivity(settings_get_int(settings, "dcsense"));
   pointing_set_sensitivity(settings_get_int(settings, "tsense"));
}

void console_properties_changed(console_t *console)
{
   char *end;
   const char *bank = property_of(console, PROP_CART_START_BANK);
   const long value = strtol(bank, &end, 10);

   console->config.cart->wanted_bank = string_is_equal_noncase(bank, "AUTO") || !bank[0] ? -1 :
      end == bank ? 0 : (int)value;
}

console_t *console_new(const console_config_t *config)
{
   system_host_t host;
   machine_t *machine;
   console_t *console = (console_t*)calloc(1, sizeof(*console));

   if (!console)
      return NULL;
   console->config = *config;
   emulation_timing_init(&console->timing);

   memset(&host, 0, sizeof(host));
   host.settings      = config->settings;
   host.phosphor      = config->host.phosphor_detected;
   host.phosphor_data = config->host.data;
   if (!(machine = machine_new(config->rng, &config->cart->device, &host)))
   {
      free(console);
      return NULL;
   }
   console->machine = machine;

   switches_init(&machine->switches, config->events, (uint8_t)(
      (property_is(console, PROP_CONSOLE_RIGHT_DIFF, "B") ? 0 : SWITCH_RIGHT_A) |
      (property_is(console, PROP_CONSOLE_LEFT_DIFF, "B") ? 0 : SWITCH_LEFT_A) |
      (property_is(console, PROP_CONSOLE_TV_TYPE, "COLOR") ? SWITCH_COLOR : 0)),
      settings_is_7800(config->settings));
   rng_seed(config->rng, config->seed);

   console_properties_changed(console);
   system_initialize(&machine->system);

   console->format = format_from_name(property_of(console, PROP_DISPLAY_FORMAT));
   if (console->format == DISPLAY_FORMAT_AUTO)
      console->format = format_from_file_name(config->rom_name);

   console_set_controllers(console);
   if (!console->controllers[0])
   {
      console_delete(console);
      return NULL;
   }

   if (console->format == DISPLAY_FORMAT_AUTO || settings_get_bool(config->settings, "rominfo"))
   {
      console->format          = detect_format(console, true);
      console->format_detected =
         format_from_name(property_of(console, PROP_DISPLAY_FORMAT)) == DISPLAY_FORMAT_AUTO;
   }
   console->chosen_format = console->format;
   machine->system.timing = formats[console->format].timing;
   console_set_picture(console);

   /* Switch it on */
   system_reset(&machine->system, false);
   m6532_update(&machine->riot);
   system_console_changed(&machine->system, machine->system.timing);

   return console;
}

void console_delete(console_t *console)
{
   if (!console)
      return;

   controller_delete(console->controllers[0]);
   controller_delete(console->controllers[1]);
   machine_delete(console->machine);
   free(console);
}
