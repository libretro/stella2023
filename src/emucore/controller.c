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

#include <compat/msvc.h>

#include "controller.h"
#include "ctrl_savekey.h"

#define CLAMP(value, low, high) \
   ((value) < (low) ? (low) : (value) > (high) ? (high) : (value))

controller_settings_t controller_settings = {
   3200,      /* digital_dead_zone */
   0,         /* analog_dead_zone */
   1,         /* mouse_sensitivity */
   0,         /* auto_fire_rate */
   { 0, 0 },  /* paddle_center */
   0,         /* paddle_dejitter_base */
   0,         /* paddle_dejitter_diff */
   -1,        /* paddle_digital_sensitivity */
   -1,        /* paddle_digital_distance */
   4096,      /* paddle_range */
   1.0f,      /* paddle_sensitivity */
   1.0f,      /* paddle_linearity */
   1.0f,      /* driving_sensitivity */
   1.0f,      /* pointing_sensitivity */
   false      /* auto_fire */
};

int controller_digital_dead_zone(int setting)
{
   return 3200 + CLAMP(setting, CONTROLLER_MIN_DIGITAL_DEADZONE,
                       CONTROLLER_MAX_DIGITAL_DEADZONE) * 1000;
}

int controller_analog_dead_zone(int setting)
{
   /* Up to half of the way */
   return CLAMP(setting, CONTROLLER_MIN_ANALOG_DEADZONE, CONTROLLER_MAX_ANALOG_DEADZONE) * 565;
}

void controller_set_digital_dead_zone(int setting)
{
   controller_settings.digital_dead_zone = controller_digital_dead_zone(setting);
}

void controller_set_analog_dead_zone(int setting)
{
   controller_settings.analog_dead_zone = controller_analog_dead_zone(setting);
}

void controller_set_mouse_sensitivity(int sensitivity)
{
   controller_settings.mouse_sensitivity = CLAMP(sensitivity, CONTROLLER_MIN_MOUSE_SENSE,
                                                 CONTROLLER_MAX_MOUSE_SENSE);
}

void controller_set_auto_fire(bool enable)
{
   controller_settings.auto_fire = enable;
}

void controller_set_auto_fire_rate(int rate, bool is_ntsc)
{
   const int most = is_ntsc ? 30 : 25;

   controller_settings.auto_fire_rate = 32 * 1024 * CLAMP(rate, 0, most) / (most * 2);
}

static const controller_ops_t *ops_for(enum controller_type type)
{
   switch (type)
   {
      case CONTROLLER_AMIGA_MOUSE:   return &amiga_mouse_ops;
      case CONTROLLER_ATARI_MOUSE:   return &atari_mouse_ops;
      case CONTROLLER_ATARIVOX:      return &atarivox_ops;
      case CONTROLLER_BOOSTER_GRIP:  return &booster_grip_ops;
      case CONTROLLER_COMPUMATE:     return &compumate_ops;
      case CONTROLLER_DRIVING:       return &driving_ops;
      case CONTROLLER_GENESIS:       return &genesis_ops;
      case CONTROLLER_KEYBOARD:      return &keyboard_ops;
      case CONTROLLER_KID_VID:       return &kidvid_ops;
      case CONTROLLER_MINDLINK:      return &mindlink_ops;
      case CONTROLLER_PADDLES:
      case CONTROLLER_PADDLES_IAXIS:
      case CONTROLLER_PADDLES_IAXDR: return &paddles_ops;
      case CONTROLLER_SAVE_KEY:      return &savekey_ops;
      case CONTROLLER_TRAK_BALL:     return &trak_ball_ops;
      case CONTROLLER_LIGHTGUN:      return &lightgun_ops;
      case CONTROLLER_QUAD_TARI:     return &quadtari_ops;
      case CONTROLLER_JOY_2B_PLUS:   return &joy_2b_plus_ops;
      default:                       return &joystick_ops;
   }
}

controller_t *controller_new(const controller_config_t *config)
{
   int i;
   const controller_ops_t *ops = ops_for(config->type);
   controller_t *controller    = (controller_t*)calloc(1, ops->struct_size);

   if (!controller)
      return NULL;

   controller->ops    = ops;
   controller->name   = ops->name;
   controller->events = config->events;
   controller->system = config->system;
   controller->host   = config->host;
   controller->jack   = config->jack;
   controller->type   = ops == &joystick_ops ? CONTROLLER_JOYSTICK
                      : ops == &paddles_ops  ? CONTROLLER_PADDLES : config->type;
   for (i = 0; i < CONTROLLER_NUM_DIGITAL_PINS; i++)
      controller->digital[i] = true;
   for (i = 0; i < CONTROLLER_NUM_ANALOG_PINS; i++)
      controller->analog[i]  = analog_disconnect();

   if (ops->setup && !ops->setup(controller, config))
   {
      controller_delete(controller);
      return NULL;
   }
   return controller;
}

void controller_close(controller_t *controller)
{
   if (!controller)
      return;
   if (controller->type == CONTROLLER_SAVE_KEY || controller->type == CONTROLLER_ATARIVOX)
      savekey_close(controller);
   controller_close(controller_attached(controller, 0));
   controller_close(controller_attached(controller, 1));
}

void controller_delete(controller_t *controller)
{
   if (controller && controller->ops->free)
      controller->ops->free(controller);
   free(controller);
}

uint8_t controller_read_port(controller_t *controller)
{
   uint8_t port;
   const controller_ops_t *ops = controller->ops;

   if (ops->read_port)
      return ops->read_port(controller);
   if (!ops->read)
      return (uint8_t)(controller->digital[CONTROLLER_PIN_ONE]
                    | (controller->digital[CONTROLLER_PIN_TWO]   << 1)
                    | (controller->digital[CONTROLLER_PIN_THREE] << 2)
                    | (controller->digital[CONTROLLER_PIN_FOUR]  << 3));

   /* One after the other, a read can do something */
   port  = ops->read(controller, CONTROLLER_PIN_ONE);
   port |= ops->read(controller, CONTROLLER_PIN_TWO)   << 1;
   port |= ops->read(controller, CONTROLLER_PIN_THREE) << 2;
   port |= ops->read(controller, CONTROLLER_PIN_FOUR)  << 3;
   return port;
}

void controller_write_port(controller_t *controller, uint8_t value)
{
   void (*write)(struct controller *controller, unsigned pin, bool value) = controller->ops->write;

   if (!write)
      return;
   write(controller, CONTROLLER_PIN_ONE,   (value & 1) != 0);
   write(controller, CONTROLLER_PIN_TWO,   (value & 2) != 0);
   write(controller, CONTROLLER_PIN_THREE, (value & 4) != 0);
   write(controller, CONTROLLER_PIN_FOUR,  (value & 8) != 0);
}

void controller_set_analog(controller_t *controller, unsigned pin, analog_connection_t value)
{
   controller->analog[pin] = value;
   if (controller->analog_changed)
      controller->analog_changed(controller->analog_data, pin);
}

bool controller_auto_fire(controller_t *controller, unsigned which, bool pressed)
{
   int *delay = &controller->fire_delay[which];

   if (controller_settings.auto_fire && controller_settings.auto_fire_rate && pressed)
   {
      *delay -= controller_settings.auto_fire_rate;
      if (*delay <= 0)
         *delay += 32 * 1024;
      return *delay > 16 * 1024;
   }
   *delay = 0;
   return pressed;
}

bool controller_save_pins(const controller_t *controller, serializer_t *out)
{
   int i;

   for (i = 0; i < CONTROLLER_NUM_DIGITAL_PINS; i++)
      serializer_put_bool(out, controller->digital[i]);
   for (i = 0; i < CONTROLLER_NUM_ANALOG_PINS; i++)
      analog_connection_save(controller->analog[i], out);

   return serializer_ok(out);
}

bool controller_load_pins(controller_t *controller, serializer_t *in)
{
   int i;

   for (i = 0; i < CONTROLLER_NUM_DIGITAL_PINS; i++)
      controller->digital[i] = serializer_get_bool(in);
   /* The TIA has its own state of what it has seen on these, and isn't told */
   for (i = 0; i < CONTROLLER_NUM_ANALOG_PINS; i++)
      controller->analog[i]  = analog_connection_load(in);

   return serializer_ok(in);
}

bool controller_save(const controller_t *controller, serializer_t *out)
{
   return controller->ops->save ? controller->ops->save(controller, out)
                                : controller_save_pins(controller, out);
}

bool controller_load(controller_t *controller, serializer_t *in)
{
   return controller->ops->load ? controller->ops->load(controller, in)
                                : controller_load_pins(controller, in);
}

void controller_save_motion(const controller_t *controller, serializer_t *out)
{
   if (controller->ops->save_motion)
      controller->ops->save_motion(controller, out);
}

void controller_load_motion(controller_t *controller, serializer_t *in)
{
   if (controller->ops->load_motion)
      controller->ops->load_motion(controller, in);
}

void controller_describe(const controller_t *controller, bool is_swapped, char *text, size_t size)
{
   bool is_left = (controller->jack == CONTROLLER_JACK_LEFT) != is_swapped;

   snprintf(text, size, "%s in %s port%s", controller->name, is_left ? "left" : "right",
         controller->about ? controller->about : "");
}
