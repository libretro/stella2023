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

#ifndef CONTROLLER_H
#define CONTROLLER_H

#include <stddef.h>
#include <stdint.h>

#include <boolean.h>
#include <retro_common_api.h>

#include "controller_type.h"
#include "events.h"
#include "serializer.h"
#include "system.h"
#include "tia_input.h"

/*
  What plugs into one of the two controller jacks of the console:

                           -------------
                           \ 1 2 3 4 5 /
                            \ 6 7 8 9 /
                             ---------

            Left Controller             Right Controller

    pin 1   D4  PIA SWCHA               D0  PIA SWCHA
    pin 2   D5  PIA SWCHA               D1  PIA SWCHA
    pin 3   D6  PIA SWCHA               D2  PIA SWCHA
    pin 4   D7  PIA SWCHA               D3  PIA SWCHA
    pin 5   D7  TIA INPT1 (Dumped)      D7  TIA INPT3 (Dumped)
    pin 6   D7  TIA INPT4 (Latched)     D7  TIA INPT5 (Latched)
    pin 7   +5                          +5
    pin 8   GND                         GND
    pin 9   D7  TIA INPT0 (Dumped)      D7  TIA INPT2 (Dumped)

  The pins of the PIA are inputs or outputs. The dumped ones of the TIA charge
  a capacitor, to read the resistance of a potentiometer.
*/

RETRO_BEGIN_DECLS

enum controller_digital_pin
{
   CONTROLLER_PIN_ONE = 0,
   CONTROLLER_PIN_TWO,
   CONTROLLER_PIN_THREE,
   CONTROLLER_PIN_FOUR,
   CONTROLLER_PIN_SIX,
   CONTROLLER_NUM_DIGITAL_PINS
};

enum controller_analog_pin
{
   CONTROLLER_PIN_FIVE = 0,
   CONTROLLER_PIN_NINE,
   CONTROLLER_NUM_ANALOG_PINS
};

/* What some controllers need from outside of the console. A program that never
   plugs them in can leave it NULL. */
typedef struct controller_host
{
   void *data;

   /* A message for the player, 'force' if it is of the controller itself and
      not about an access to it */
   void (*message)(void *data, const char *text, bool force);

   /* KidVid: samples, in a directory that the host knows */
   bool (*file_exists)(void *data, const char *file);

   /* Light gun: x, y, width and height of the picture in the window */
   void (*picture)(void *data, int rect[4]);

   /* AtariVox: a port that is also there if it couldn't be opened */
   void *(*serial_open)(void *data, const char *name, bool *opened);
   void (*serial_close)(void *port);
   bool (*serial_cts)(void *port);
   bool (*serial_read)(void *port, uint8_t *value);
   void (*serial_write)(void *port, uint8_t value);

   /* SaveKey, AtariVox: memory for the EEPROM that is kept by whoever lends it,
      or else NULL and a file for it */
   uint8_t *(*eeprom_lend)(void *data);
   bool (*eeprom_read)(void *data, enum controller_type type, uint8_t *contents);
   void (*eeprom_write)(void *data, enum controller_type type, const uint8_t *contents);
} controller_host_t;

struct controller;

/* How to make one. The pointers are only used by those that need them. */
typedef struct controller_config
{
   const events_t *events;
   system_t *system;
   controller_host_t host;
   const char *rom_md5;              /* KidVid, light gun */
   const char *serial_port;          /* AtariVox */
   enum controller_type type;
   enum controller_type attached[2]; /* QuadTari */
   enum controller_jack jack;
   bool second;                      /* the other one on a QuadTari */
   bool swap_paddles;
} controller_config_t;

/* What a kind of controller does. NULL is nothing, or the usual for the pins */
typedef struct controller_ops
{
   const char *name;
   size_t struct_size;
   bool is_analog;                   /* the mouse makes sense for it */

   /* False if there is no memory; 'free' is called even so */
   bool (*setup)(struct controller *controller, const controller_config_t *config);
   void (*free)(struct controller *controller);
   void (*reset)(struct controller *controller);

   uint8_t (*read_port)(struct controller *controller);  /* pins one to four */
   bool (*read)(struct controller *controller, unsigned pin);
   void (*write)(struct controller *controller, unsigned pin, bool value);
   /* After all pins have been written, by a write to SWCHA */
   void (*port_written)(struct controller *controller);
   /* Once per frame, for the events */
   void (*update)(struct controller *controller);

   /* What the axes of the mouse are for. False if there is no use for it. */
   bool (*set_mouse)(struct controller *controller, enum controller_type x_type, int x_id,
                     enum controller_type y_type, int y_id);

   bool (*save)(const struct controller *controller, serializer_t *out);
   bool (*load)(struct controller *controller, serializer_t *in);
   /* Where the player has moved it to. That decides what 'update' makes of the
      next events, but isn't part of what 'save' writes; who undoes frames has
      to undo it as well. */
   void (*save_motion)(const struct controller *controller, serializer_t *out);
   void (*load_motion)(struct controller *controller, serializer_t *in);
} controller_ops_t;

/* The first member of what each kind has */
typedef struct controller
{
   const controller_ops_t *ops;
   const char *name;
   const char *about;                /* more to say after the port, or NULL */
   const events_t *events;
   system_t *system;

   /* Called after an analog pin has changed, if it isn't NULL */
   void (*analog_changed)(void *data, unsigned pin);
   void *analog_data;

   controller_host_t host;

   analog_connection_t analog[CONTROLLER_NUM_ANALOG_PINS];
   bool digital[CONTROLLER_NUM_DIGITAL_PINS];

   int fire_delay[2];                /* the second is for paddles */
   enum controller_type type;
   enum controller_jack jack;
} controller_t;

/* What the player has set, for all controllers */
typedef struct controller_settings
{
   int digital_dead_zone;
   int analog_dead_zone;
   int mouse_sensitivity;
   int auto_fire_rate;
   int paddle_center[2];
   int paddle_dejitter_base;
   int paddle_dejitter_diff;
   int paddle_digital_sensitivity;
   int paddle_digital_distance;
   int paddle_range;                 /* of digital and mouse movement */
   float paddle_sensitivity;
   float paddle_linearity;
   float driving_sensitivity;
   float pointing_sensitivity;
   bool auto_fire;
} controller_settings_t;

extern controller_settings_t controller_settings;

#define CONTROLLER_MIN_DIGITAL_DEADZONE 0
#define CONTROLLER_MAX_DIGITAL_DEADZONE 29
#define CONTROLLER_MIN_ANALOG_DEADZONE  0
#define CONTROLLER_MAX_ANALOG_DEADZONE  29
#define CONTROLLER_MIN_MOUSE_SENSE      1
#define CONTROLLER_MAX_MOUSE_SENSE      20

#define PADDLES_ANALOG_MAX_VALUE        32767
#define PADDLES_ANALOG_RANGE            65536
#define PADDLES_MIN_ANALOG_SENSE        0
#define PADDLES_MAX_ANALOG_SENSE        30
#define PADDLES_MIN_ANALOG_LINEARITY    25
#define PADDLES_MAX_ANALOG_LINEARITY    100
#define PADDLES_MIN_ANALOG_CENTER       (-10)
#define PADDLES_MAX_ANALOG_CENTER       30
#define PADDLES_MIN_DIGITAL_SENSE       1
#define PADDLES_MAX_DIGITAL_SENSE       20
#define PADDLES_MIN_DEJITTER            0
#define PADDLES_MAX_DEJITTER            10
#define PADDLES_MIN_MOUSE_RANGE         1
#define PADDLES_MAX_MOUSE_RANGE         100
#define PADDLES_MAX_RESISTANCE          1000000  /* Ohm */

#define DRIVING_MIN_SENSE               1
#define DRIVING_MAX_SENSE               20
#define POINTING_MIN_SENSE              1
#define POINTING_MAX_SENSE              20

/* The dead zone for a setting of 0 to 29 */
int controller_digital_dead_zone(int setting);
int controller_analog_dead_zone(int setting);
/* The settings by the numbers that the player sees, which are clamped */
void controller_set_digital_dead_zone(int setting);
void controller_set_analog_dead_zone(int setting);
void controller_set_mouse_sensitivity(int sensitivity);
void controller_set_auto_fire(bool enable);
void controller_set_auto_fire_rate(int rate, bool is_ntsc);  /* in Hz, 0 for none */
void paddles_set_center(unsigned axis, int center);          /* steps of ~5 pixels */
void paddles_set_linearity(int linearity);
float paddles_set_sensitivity(int sensitivity);              /* returns the factor */
void paddles_set_dejitter_base(int strength);
void paddles_set_dejitter_diff(int strength);
void paddles_set_digital_sensitivity(int sensitivity);
void paddles_set_range(int percent);

/* What moves things up in a game that moves them up and down: 1 if it is what
   decreases a paddle, -1 if it is what increases it. 0 in the other games. */
int paddles_up(const controller_t *controller);
void driving_set_sensitivity(int sensitivity);
void pointing_set_sensitivity(int sensitivity);

/* NULL if there is no memory. A type that isn't one of a controller by itself
   makes a joystick. */
controller_t *controller_new(const controller_config_t *config);
/* Write what it keeps in a file, and let go of that. */
void controller_close(controller_t *controller);
void controller_delete(controller_t *controller);

/* CompuMate: 'left' and 'right' are the two halves of its keyboard, and
   '*column' is the one that the cartridge reads */
void controller_link_compumate(controller_t *left, controller_t *right,
                               const uint8_t *column);
/* QuadTari: one of the two that are plugged into it */
controller_t *controller_attached(controller_t *controller, unsigned which);

/* As the console does it. The port is pins one to four, in the lower bits. */
uint8_t controller_read_port(controller_t *controller);
#define controller_read(controller, pin) \
   ((controller)->ops->read ? (controller)->ops->read(controller, pin) \
                            : (controller)->digital[pin])
void controller_write_port(controller_t *controller, uint8_t value);
#define controller_port_written(controller) \
   ((void)((controller)->ops->port_written \
           && ((controller)->ops->port_written(controller), 1)))
#define controller_update(controller) \
   ((void)((controller)->ops->update && ((controller)->ops->update(controller), 1)))
#define controller_reset(controller) \
   ((void)((controller)->ops->reset && ((controller)->ops->reset(controller), 1)))

bool controller_save(const controller_t *controller, serializer_t *out);
bool controller_load(controller_t *controller, serializer_t *in);
void controller_save_motion(const controller_t *controller, serializer_t *out);
void controller_load_motion(controller_t *controller, serializer_t *in);

/* For the controllers themselves */
void controller_set_analog(controller_t *controller, unsigned pin, analog_connection_t value);
#define controller_event(controller, type) events_get((controller)->events, type)
/* What the fire button does while auto fire is on. 'which' is 0, or 1 for the
   second paddle. */
bool controller_auto_fire(controller_t *controller, unsigned which, bool pressed);
/* Either button of the mouse */
#define controller_mouse_button(controller) \
   (controller_event(controller, EVENT_MouseButtonLeftValue) \
    || controller_event(controller, EVENT_MouseButtonRightValue))
/* The state of the pins, that all states have */
bool controller_save_pins(const controller_t *controller, serializer_t *out);
bool controller_load_pins(controller_t *controller, serializer_t *in);

extern const controller_ops_t joystick_ops;
extern const controller_ops_t booster_grip_ops;
extern const controller_ops_t genesis_ops;
extern const controller_ops_t joy_2b_plus_ops;
extern const controller_ops_t paddles_ops;
extern const controller_ops_t driving_ops;
extern const controller_ops_t keyboard_ops;
extern const controller_ops_t compumate_ops;
extern const controller_ops_t amiga_mouse_ops;
extern const controller_ops_t atari_mouse_ops;
extern const controller_ops_t trak_ball_ops;
extern const controller_ops_t mindlink_ops;
extern const controller_ops_t lightgun_ops;
extern const controller_ops_t kidvid_ops;

/* What is on the tape of a Kid Vid: bytes of a file, and each is a sample that
   takes a scanline */
typedef struct kidvid_sound
{
   const char *file;
   uint32_t position;
   uint32_t length;     /* 0 if nothing plays */
} kidvid_sound_t;

/* Plays up to 'lines' more of it. Nothing for any other controller. The names
   of the files are always the same pointers. */
kidvid_sound_t kidvid_take_sound(controller_t *controller, uint32_t lines);
extern const controller_ops_t savekey_ops;
extern const controller_ops_t atarivox_ops;
extern const controller_ops_t quadtari_ops;

RETRO_END_DECLS

#endif
