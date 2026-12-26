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

#ifndef JOYSTICK_INPUT_H
#define JOYSTICK_INPUT_H

#include <stddef.h>
#include <stdint.h>

#include <boolean.h>
#include <retro_common_api.h>

#include "events.h"
#include "input_host.h"
#include "input_map.h"
#include "settings.h"

RETRO_BEGIN_DECLS

enum joystick_type
{
   JOYSTICK_REGULAR,
   JOYSTICK_LEFT_ADAPTOR,     /* a Stelladaptor or 2600-daptor, for a real controller */
   JOYSTICK_RIGHT_ADAPTOR
};

enum joystick_port
{
   JOYSTICK_PORT_AUTO,
   JOYSTICK_PORT_LEFT,
   JOYSTICK_PORT_RIGHT
};

/* What is plugged in */
typedef struct joystick_device
{
   int id;                    /* -1 if it isn't there */
   int num_axes;
   int num_buttons;
   int num_hats;
   void *handle;              /* closed with the function below when it is gone */
   void (*close)(void *handle);
} joystick_device_t;

/* A joystick that is known, whether it is there or not */
typedef struct joystick
{
   char *name;
   joystick_device_t device;
   uint8_t type;              /* enum joystick_type */
   uint8_t port;              /* enum joystick_port */
   int last_button;           /* that is held */
   int *last_values;          /* of the axes */
   input_map_t map;
} joystick_t;

/**
  All joysticks, sorted by their names, and which events their buttons, axes and
  hats are for.
*/
typedef struct joystick_input
{
   const input_host_t *host;  /* lent */
   settings_t *settings;      /* lent */
   events_t *events;          /* lent, for the axes of adaptors */
   joystick_t **list;
   int count;
   input_controllers_t controllers;
} joystick_input_t;

/* With what the settings have */
void joysticks_init(joystick_input_t *joysticks, const input_host_t *host, settings_t *settings,
      events_t *events);
void joysticks_free(joystick_input_t *joysticks);
void joysticks_save(const joystick_input_t *joysticks);

/* One has been plugged in; false if it can't be used, and it is closed then. The
   same one again gets another name. */
bool joysticks_add(joystick_input_t *joysticks, const char *name, const joystick_device_t *device);
/* It is gone, but still known. */
void joysticks_remove(joystick_input_t *joysticks, int id);
/* Forget one that isn't there */
void joysticks_forget(joystick_input_t *joysticks, const char *name);
void joysticks_set_port(joystick_input_t *joysticks, const char *name, enum joystick_port port);
/* The first adaptor is for the left port with "lr", and the right one with "rl" */
void joysticks_order_adaptors(joystick_input_t *joysticks, const char *order);
int joysticks_count_adaptors(const joystick_input_t *joysticks);

/* They come from the devices; 'stick' is their id. */
void joysticks_axis_event(joystick_input_t *joysticks, int stick, int axis, int value);
void joysticks_button_event(joystick_input_t *joysticks, int stick, int button, bool is_pressed);
/* With a bit for each direction: 1 << JOY_HAT_UP... and just that of
   JOY_HAT_CENTER for none */
void joysticks_hat_event(joystick_input_t *joysticks, int stick, int hat, int value);

/* Those without a button, axis or hat have JOY_NONE there, and JOY_DIR_NONE or
   JOY_HAT_CENTER. */
int joysticks_find_event(const joystick_input_t *joysticks, int mode, int stick, int button,
      int axis, int dir, int hat, int hat_dir);
bool joysticks_map(joystick_input_t *joysticks, int event, int mode, int stick, int button,
      int axis, int dir, int hat, int hat_dir);
/* EVENT_NoType is for all of the mode. */
void joysticks_erase(joystick_input_t *joysticks, int event, int mode);
void joysticks_set_default(joystick_input_t *joysticks, int event, int mode);

/* The controls of an event, as "C0/B1, C0/AX+"; empty if there are none */
void joysticks_describe(const joystick_input_t *joysticks, int event, int mode, char *text,
      size_t size);

void joysticks_enable_controllers(joystick_input_t *joysticks);

RETRO_END_DECLS

#endif /* JOYSTICK_INPUT_H */
