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

#define set_flag(console, key, on) \
   settings_set(settings_of(console), key, (on) ? "1" : "0")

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
/* Messages                                                               */
/* ---------------------------------------------------------------------- */

static void say(const console_t *console, const char *text)
{
   console->config.host.message(console->config.host.data, text);
}

static void say_switch(const console_t *console, const char *what, bool on)
{
   char text[80];

   sprintf(text, "%.60s %s", what, on ? "enabled" : "disabled");
   say(console, text);
}

static void show_gauge(const console_t *console, const char *what, const char *text,
                       int value, int min, int max)
{
   console->config.host.gauge(console->config.host.data, what, text, value, min, max);
}

/* With a sign, or something as wide for 0 */
static void show_offset(const console_t *console, const char *what, int value, int scale,
                        const char *unit, int min, int max)
{
   char text[32];

   sprintf(text, "%s%d%.4s", value > 0 ? "+" : value ? "" : " ", value * scale, unit);
   show_gauge(console, what, text, value, min, max);
}

static void open_video(console_t *console)
{
   console->config.host.open_video(console->config.host.data);
}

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
   settings_put(settings, "fastscbios", "1");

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
   settings_put(settings, "fastscbios", fast_bios ? "1" : "0");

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

/* The same in the middle of a game, which doesn't notice */
static enum display_format detect_format_again(console_t *console)
{
   serializer_t state;
   enum display_format format;

   serializer_init(&state);
   machine_save(console->machine, &state);
   format = detect_format(console, false);
   machine_load(console->machine, &state);
   serializer_free(&state);

   return format;
}

const char *console_format_text(console_t *console)
{
   sprintf(console->format_text, "%.10s%s", formats[console->format].name,
         console->format_detected ? "*" : "");
   return console->format_text;
}

float console_frame_rate(const console_t *console)
{
   return (console->machine->system.timing == CONSOLE_NTSC ? 262.0f * 60.0f : 312.0f * 50.0f) /
      tia_frame_buffer_scanlines_last_frame(tia_of(console));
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

void console_set_format(console_t *console, enum display_format format, bool force)
{
   char text[48];
   bool detected = false;

   if (!force && console->chosen_format == format)
      return;

   console->chosen_format = format;
   if (format != DISPLAY_FORMAT_AUTO)
      console->format = format;
   else
   {
      if (!force && console->format_detected)
         return;

      console->format = format_from_file_name(console->config.rom_name);
      if (console->format == DISPLAY_FORMAT_AUTO)
      {
         console->format = detect_format_again(console);
         detected        = true;
      }
   }
   console->format_detected        = detected;
   console->machine->system.timing = formats[console->format].timing;
   properties_set(console->config.properties, PROP_DISPLAY_FORMAT, formats[format].name);

   console_set_picture(console);
   if (console->config.host.format_changed(console->config.host.data))
   {
      console_open_audio(console);
      tia_enable_color_loss(tia_of(console),
            settings_mode_get_bool(settings_of(console), "colorloss"));

      if (detected)
         sprintf(text, "Auto-detect mode: %.10s", formats[console->format].name);
      else
         sprintf(text, "%.10s mode", formats[console->format].name);
      say(console, text);
   }
   else if (detected)
      console_open_audio(console);

   system_console_changed(&console->machine->system, console->machine->system.timing);
}

void console_change_format(console_t *console, int direction)
{
   if (direction)
      console_set_format(console, (enum display_format)
            ((console->chosen_format + DISPLAY_NUM_FORMATS + direction) % DISPLAY_NUM_FORMATS),
            true);
   else
   {
      char text[48];

      sprintf(text, "%.15s mode", console_format_text(console));
      say(console, text);
   }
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
static bool plug(console_t *console, controller_t *left, controller_t *right)
{
   if (!left || !right)
   {
      controller_delete(left);
      controller_delete(right);
      return false;
   }

   machine_plug(console->machine, left, right);
   controller_delete(console->controllers[0]);
   controller_delete(console->controllers[1]);
   console->controllers[0] = left;
   console->controllers[1] = right;
   return true;
}

void console_close_controllers(console_t *console)
{
   controller_close(console->controllers[0]);
   controller_close(console->controllers[1]);
}

/* The keyboard of the CompuMate is both of the controllers, and its cartridge
   says which column of it is read. */
static bool plug_compumate(console_t *console)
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
   return plug(console, left, right);
}

static bool plug_controllers(console_t *console)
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
   return swapped ? plug(console, right, left) : plug(console, left, right);
}

void console_set_controllers(console_t *console)
{
   /* The new ones may need the EEPROM file or the serial port of the old ones */
   console_close_controllers(console);

   if (console->config.cart->image_type == BS_CM ? plug_compumate(console) :
         plug_controllers(console))
      console->config.host.controllers_changed(console->config.host.data);
}

static void change_controller(console_t *console, int jack, enum property prop, int direction)
{
   char text[80];
   int type = controller_type_from_prop(property_of(console, prop));

   if (type == CONTROLLER_UNKNOWN)
   {
      /* It is on the other side if the ports are swapped */
      const bool swapped = property_is(console, PROP_CONSOLE_SWAP_PORTS, "YES");

      type = console->controllers[swapped ? 1 - jack : jack]->type;
   }
   if (direction)
   {
      type += direction;
      if (type < 1)
         type = CONTROLLER_LAST - 1;
      else if (type >= CONTROLLER_LAST)
         type = 1;
      properties_set(console->config.properties, prop, controller_list[type].prop_name);
      console_set_controllers(console);
   }

   sprintf(text, "%s controller %.50s", jack ? "Right" : "Left", controller_list[type].name);
   say(console, text);
}

void console_change_left_controller(console_t *console, int direction)
{
   change_controller(console, 0, PROP_CONTROLLER_LEFT, direction);
}

void console_change_right_controller(console_t *console, int direction)
{
   change_controller(console, 1, PROP_CONTROLLER_RIGHT, direction);
}

static void change_swap(console_t *console, enum property prop, const char *what, int direction)
{
   bool swapped = property_is(console, prop, "YES");

   if (direction)
   {
      swapped = !swapped;
      properties_set(console->config.properties, prop, swapped ? "YES" : "NO");
      console_set_controllers(console);
   }
   say_switch(console, what, swapped);
}

void console_change_swap_ports(console_t *console, int direction)
{
   change_swap(console, PROP_CONSOLE_SWAP_PORTS, "Swap ports", direction);
}

void console_change_swap_paddles(console_t *console, int direction)
{
   change_swap(console, PROP_CONTROLLER_SWAP_PADDLES, "Swap paddles", direction);
}

static void change_paddle_center(console_t *console, int axis, enum property prop,
                                 const char *what, int direction)
{
   char text[SETTINGS_NUMBER_SIZE];
   int center = property_int(console, prop) + direction;

   center = CLAMP(center, PADDLES_MIN_ANALOG_CENTER, PADDLES_MAX_ANALOG_CENTER);
   sprintf(text, "%d", center);
   properties_set(console->config.properties, prop, text);
   paddles_set_center(axis, center);

   show_offset(console, what, center, 5, "px",
         PADDLES_MIN_ANALOG_CENTER, PADDLES_MAX_ANALOG_CENTER);
}

void console_change_paddle_center_x(console_t *console, int direction)
{
   change_paddle_center(console, 0, PROP_CONTROLLER_PADDLES_X_CENTER,
         "Paddles x-center ", direction);
}

void console_change_paddle_center_y(console_t *console, int direction)
{
   change_paddle_center(console, 1, PROP_CONTROLLER_PADDLES_Y_CENTER,
         "Paddles y-center ", direction);
}

void console_change_paddle_range(console_t *console, int direction)
{
   char mode[16];
   char text[48];
   int range = PADDLES_MAX_MOUSE_RANGE;

   /* What the axes are for, and then the range if it isn't the usual one */
   strcpy(mode, "AUTO");
   sscanf(property_of(console, PROP_CONTROLLER_MOUSE_AXIS), "%15s %d", mode, &range);

   range += direction;
   range  = CLAMP(range, PADDLES_MIN_MOUSE_RANGE, PADDLES_MAX_MOUSE_RANGE);
   if (range != PADDLES_MAX_MOUSE_RANGE)
      sprintf(text, "%s %d", mode, range);
   else
      strcpy(text, mode);
   properties_set(console->config.properties, PROP_CONTROLLER_MOUSE_AXIS, text);
   paddles_set_range(range);

   sprintf(text, "%d%%", range);
   show_gauge(console, "Mouse axes range", text, range, 0, 100);
}

void console_change_auto_fire(console_t *console, int direction)
{
   bool enabled = settings_get_bool(settings_of(console), "autofire");

   if (direction)
   {
      enabled = !enabled;
      set_flag(console, "autofire", enabled);
      controller_set_auto_fire(enabled);
   }
   say_switch(console, "Autofire", enabled);
}

void console_change_auto_fire_rate(console_t *console, int direction)
{
   char text[SETTINGS_NUMBER_SIZE + 4];
   /* Half of the frames that there are in a second */
   const int max = tia_scanlines_last_frame(tia_of(console)) <= 287 ? 30 : 25;
   int rate      = settings_get_int(settings_of(console), "autofirerate");

   if (direction)
   {
      rate = CLAMP(rate + direction, 0, max);
      settings_set_int(settings_of(console), "autofirerate", rate);
      controller_set_auto_fire_rate(rate, true);
      if (rate)
      {
         set_flag(console, "autofire", true);
         controller_set_auto_fire(true);
      }
   }

   if (rate)
      sprintf(text, "%d Hz", rate);
   else
      strcpy(text, "Off");
   show_gauge(console, "Autofire rate", text, rate, 0, max);
}

/* ---------------------------------------------------------------------- */
/* Picture                                                                */
/* ---------------------------------------------------------------------- */

void console_change_interpolation(console_t *console, int direction)
{
   bool enabled = settings_get_bool(settings_of(console), "tia.inter");

   if (!strcmp(settings_get(settings_of(console), "video"), "software"))
   {
      say(console, "Interpolation not available for Software renderer");
      return;
   }

   if (direction)
   {
      enabled = !enabled;
      set_flag(console, "tia.inter", enabled);
      console->config.host.filter_changed(console->config.host.data);
   }
   say_switch(console, "Interpolation", enabled);
}

void console_change_aspect_ratio(console_t *console, int direction)
{
   bool enabled = settings_get_bool(settings_of(console), "tia.correct_aspect");

   if (direction)
   {
      enabled = !enabled;
      set_flag(console, "tia.correct_aspect", enabled);
      open_video(console);
   }
   say_switch(console, "Correct aspect ratio", enabled);
}

void console_change_vcenter(console_t *console, int direction)
{
   char text[SETTINGS_NUMBER_SIZE];
   tia_t *tia    = tia_of(console);
   const int min = tia_min_vcenter(tia);
   const int max = tia_max_vcenter(tia);
   int vcenter   = tia_vcenter(tia) + direction;

   vcenter = CLAMP(vcenter, min, max);
   sprintf(text, "%d", vcenter);
   properties_set(console->config.properties, PROP_DISPLAY_VCENTER, text);
   if (vcenter != tia_vcenter(tia))
      tia_set_vcenter(tia, vcenter);

   show_offset(console, "V-Center", vcenter, 1, "px", min, max);
}

void console_change_vsize(console_t *console, int direction)
{
   tia_t *tia = tia_of(console);
   int adjust = tia_adjust_vsize(tia) + direction;

   adjust = CLAMP(adjust, -5, 5);
   if (adjust != tia_adjust_vsize(tia))
   {
      tia_set_adjust_vsize(tia, adjust);
      settings_set_int(settings_of(console), "tia.vsizeadjust", adjust);
      open_video(console);
   }
   show_offset(console, "V-Size", adjust, 1, "%", -5, 5);
}

static void set_phosphor(const console_t *console, bool enable, int blend)
{
   console->config.host.set_phosphor(console->config.host.data, enable, blend);
}

void console_change_phosphor(console_t *console, int direction)
{
   bool enabled = console->config.host.has_phosphor(console->config.host.data);

   if (direction)
   {
      enabled = !enabled;
      properties_set(console->config.properties, PROP_DISPLAY_PHOSPHOR, enabled ? "YES" : "NO");
      set_phosphor(console, enabled, -1);
      tia_enable_auto_phosphor(tia_of(console), false, false);
   }
   say_switch(console, "Phosphor effect", enabled);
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

void console_change_phosphor_mode(console_t *console, int direction)
{
   static const char *const messages[4] = {
      "Phosphor mode by ROM", "Phosphor mode always on", "Phosphor mode auto-enabled",
      "Phosphor mode auto-enabled/disabled"
   };
   int mode = get_phosphor_mode(console);

   if (direction)
   {
      mode = (mode + 4 + direction) & 3;
      settings_set(settings_of(console), "tv.phosphor", phosphor_modes[mode]);
      console_set_phosphor(console);
   }
   say(console, messages[mode]);
}

void console_change_phosphor_blend(console_t *console, int direction)
{
   char text[SETTINGS_NUMBER_SIZE];
   int blend = property_int(console, PROP_DISPLAY_PP_BLEND);

   if (direction)
   {
      blend = CLAMP(blend + direction * 2, 0, 100);
      set_phosphor(console, true, blend);
      sprintf(text, "%d", blend);
      properties_set(console->config.properties, PROP_DISPLAY_PP_BLEND, text);
   }

   if (blend)
      sprintf(text, "%d%%", blend);
   else
      strcpy(text, "Off");
   show_gauge(console, "Phosphor blend", text, blend, 0, 100);
}

/* ---------------------------------------------------------------------- */
/* Sound and speed                                                        */
/* ---------------------------------------------------------------------- */

#ifndef __LIB_RETRO__
static int16_t *next_fragment(void *queue, int16_t *fragment)
{
   return audio_queue_enqueue((audio_queue_t*)queue, fragment);
}
#endif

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

#ifdef __LIB_RETRO__
   tia_set_audio_stereo(tia_of(console), stereo);
#else
   {
      audio_queue_t *old   = console->audio_queue;
      audio_queue_t *queue = audio_queue_new(timing->audio_fragment_size,
            timing->audio_queue_capacity, stereo);

      if (!queue)
      {
         logger_error("no memory for the sound");
         return;
      }

      console->audio_queue = queue;
      tia_audio_set_queue(&tia_of(console)->audio, next_fragment, queue,
            audio_queue_enqueue(queue, NULL), queue->fragment_size, queue->is_stereo);
      tia_set_audio_rewind_mode(tia_of(console),
            console->config.host.is_recording(console->config.host.data));

      console->config.host.open_audio(console->config.host.data, queue, timing);
      audio_queue_free(old);
   }
#endif
}

void console_change_turbo(console_t *console, int direction)
{
   bool enabled = settings_get_bool(settings_of(console), "turbo");

   if (direction)
   {
      enabled = !enabled;
      set_flag(console, "turbo", enabled);
      console_open_audio(console);
      /* There is no waiting for the screen then */
      open_video(console);
   }
   say_switch(console, "Turbo mode", enabled);
}

/* The speed goes in steps of a factor or a part: 1/10, 1/9 .. 1/2, 1, 2 .. 10,
   and a tenth of that in between. These are hundredths, 0 being the normal one. */
#define SPEED_MAX  900
#define SPEED_STEP 10

static int speed_to_steps(double speed)
{
   double steps;

   speed = fabs(speed);
   if (speed < 0.1)
      return -SPEED_MAX;
   steps = 100 * (speed >= 1 ? speed - 1 : 1 - 1 / speed);
   steps = steps < 0 ? -floor(0.5 - steps) : floor(steps + 0.5);
   return steps > SPEED_MAX ? SPEED_MAX : steps < -SPEED_MAX ? -SPEED_MAX : (int)steps;
}

static double steps_to_speed(int steps)
{
   return steps < 0 ? 1 / (1 - steps / 100.0) : 1 + steps / 100.0;
}

void console_change_speed(console_t *console, int direction)
{
   char text[SETTINGS_NUMBER_SIZE];
   settings_t *settings = settings_of(console);
   int steps            = speed_to_steps(settings_get_double(settings, "speed"));

   if (direction)
   {
      const bool turbo = settings_get_bool(settings, "turbo");

      steps = CLAMP(steps + direction * SPEED_STEP, -SPEED_MAX, SPEED_MAX);
      settings_set_double(settings, "speed", steps_to_speed(steps));
      if (turbo)
         set_flag(console, "turbo", false);

      console_open_audio(console);
      if (turbo)
         open_video(console);
   }

   sprintf(text, "%3.0f%%", steps_to_speed(steps) * 100);
   show_gauge(console, "Emulation speed", text, steps, -SPEED_MAX, SPEED_MAX);
}

/* ---------------------------------------------------------------------- */
/* For developers                                                         */
/* ---------------------------------------------------------------------- */

/* Let the settings of the developer or the player take effect. */
static void apply_mode(console_t *console)
{
   const settings_t *settings = settings_of(console);
   const bool developer       = settings_developer(settings);
   tia_t *tia                 = tia_of(console);
   m6502_t *cpu               = &console->machine->cpu;

   console->config.cart->random_hotspots =
      developer && settings_get_bool(settings, "dev.hsrandom");
   cpu->read_from_write_port_break = developer && settings_get_bool(settings, "dev.rwportbreak");
   cpu->write_to_read_port_break   = developer && settings_get_bool(settings, "dev.wrportbreak");

   tia_apply_settings(tia);
   tia_set_jitter_sensitivity(tia, tia->jitter_sensitivity);
   tia_set_jitter_recovery_factor(tia, tia->jitter_recovery);
   if (tia_using_fixed_colors(tia) != settings_mode_get_bool(settings, "debugcolors"))
      tia_toggle_fixed_colors(tia);
}

void console_change_developer(console_t *console, int direction)
{
   bool developer = settings_developer(settings_of(console));

   if (direction)
   {
      developer = !developer;
      set_flag(console, "dev.settings", developer);
      apply_mode(console);
      console->config.host.mode_changed(console->config.host.data);
   }
   say(console, developer ? "Developer settings enabled" : "Player settings enabled");
}

bool console_check_7800(console_t *console)
{
   return console->machine->switches.is_7800 = settings_is_7800(settings_of(console));
}

void console_fry(console_t *console)
{
   int i;
   system_t *system = &console->machine->system;

   /* Original frying research and code by Fred Quimby.
      These variations have been tried on this code:
      - Both OR and Exclusive OR instead of AND. This generally crashes the game
        without ever giving us realistic "fried" effects.
      - Loop only over the RIOT RAM. This still gave us frying-like effects, but
        it seemed harder to duplicate most effects. I have no idea why, but
        munging the TIA regs seems to have some effect (I'd think it wouldn't).

      Fred says he also tried mangling the PC and registers, but usually it'd just
      crash the game (e.g. black screen, no way out of it).

      It's definitely easier to get some effects (e.g. 255 lives in Battlezone)
      with this code than it is on a real console. My guess is that most "good"
      frying effects come from a RIOT location getting cleared to 0. Fred's
      code is more likely to accomplish this than frying a real console is...

      Until someone comes up with a more accurate way to emulate frying, I'm
      leaving this as Fred posted it.   -- B. */
   for (i = 0; i < 0x100; i += rng_next(system->rng) % 4)
   {
      const uint8_t value = system_peek(system, (uint16_t)i, SYSTEM_ACCESS_NONE);

      system_poke(system, (uint16_t)i, value & (uint8_t)rng_next(system->rng),
            SYSTEM_ACCESS_NONE);
   }
}

void console_change_color_loss(console_t *console, int direction)
{
   tia_t *tia   = tia_of(console);
   bool enabled = tia_color_loss_enabled(tia);

   if (direction)
   {
      enabled = !enabled;
      if (!tia_enable_color_loss(tia, enabled))
      {
         say(console, "PAL color-loss not available in non PAL modes");
         return;
      }
      settings_mode_set(settings_of(console), "colorloss", enabled ? "1" : "0");
   }
   say_switch(console, "PAL color-loss", enabled);
}

void console_change_fixed_colors(console_t *console, int direction)
{
   say_switch(console, "Fixed debug colors", direction ?
         tia_toggle_fixed_colors(tia_of(console)) : tia_using_fixed_colors(tia_of(console)));
}

void console_change_jitter(console_t *console, int direction)
{
   const bool enabled = tia_toggle_jitter(tia_of(console), direction ? 2 : 3);

   settings_mode_set(settings_of(console), "tv.jitter", enabled ? "1" : "0");
   say_switch(console, "TV scanline jitter", enabled);
}

/* Below 'min' it is switched off, and it is switched on before anything else. */
static void change_jitter_value(console_t *console, const char *key, const char *what,
                                void (*set)(tia_t *tia, int32_t value),
                                int min, int max, int direction)
{
   tia_t *tia           = tia_of(console);
   settings_t *settings = settings_of(console);
   int value            = settings_mode_get_int(settings, key);
   const bool active    = tia_toggle_jitter(tia, 3);
   const bool enabled   = direction ? value + direction > 0 : active;

   if (active)
      value += direction;
   value = CLAMP(value, min, max);

   settings_mode_set(settings, "tv.jitter", enabled ? "1" : "0");
   tia_toggle_jitter(tia, enabled ? 1 : 0);
   if (enabled)
   {
      char text[SETTINGS_NUMBER_SIZE];

      set(tia, value);
      sprintf(text, "%d", value);
      settings_mode_set(settings, key, text);
      show_gauge(console, what, text, value, 0, max);
   }
   else
      say_switch(console, "TV scanline jitter", false);
}

void console_change_jitter_sense(console_t *console, int direction)
{
   change_jitter_value(console, "tv.jitter_sense", "TV jitter sensitivity",
         tia_set_jitter_sensitivity, JITTER_MIN_SENSITIVITY, JITTER_MAX_SENSITIVITY, direction);
}

void console_change_jitter_recovery(console_t *console, int direction)
{
   change_jitter_value(console, "tv.jitter_recovery", "TV jitter roll",
         tia_set_jitter_recovery_factor, JITTER_MIN_RECOVERY, JITTER_MAX_RECOVERY, direction);
}

static const char *object_name(unsigned bit)
{
   switch (bit)
   {
      case P0Bit: return "P0";
      case P1Bit: return "P1";
      case M0Bit: return "M0";
      case M1Bit: return "M1";
      case BLBit: return "BL";
      default:    return "PF";
   }
}

void console_change_object(console_t *console, unsigned bit, int direction)
{
   if (bit)
      say_switch(console, object_name(bit),
            tia_toggle_bit(tia_of(console), (uint8_t)bit, direction ? 2 : 3));
   else
      say_switch(console, "TIA bits", tia_toggle_bits(tia_of(console), direction != 0));
}

void console_change_collision(console_t *console, unsigned bit, int direction)
{
   if (bit)
   {
      char text[16];

      sprintf(text, "%s collision", object_name(bit));
      say_switch(console, text,
            tia_toggle_collision(tia_of(console), (uint8_t)bit, direction ? 2 : 3));
   }
   else
      say_switch(console, "TIA collisions",
            tia_toggle_collisions(tia_of(console), direction != 0));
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
         properties_set_insert(known, properties, false);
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

#ifndef __LIB_RETRO__
   /* What plays the sound has to let go of the queue */
   if (console->audio_queue)
   {
      console->config.host.open_audio(console->config.host.data, NULL, NULL);
      audio_queue_free(console->audio_queue);
   }
#endif
   controller_delete(console->controllers[0]);
   controller_delete(console->controllers[1]);
   machine_delete(console->machine);
   free(console);
}
