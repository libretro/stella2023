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

#include <stdlib.h>

#include "controller.h"

/*
  The driving controller of Indy 500, which turns without an end and sends a
  gray code of two bits.
*/

typedef struct driving
{
   controller_t base;
   int32_t counter;            /* of the mouse, four to a step */
   int32_t fine_counter;       /* of the others */
   int32_t last_ccw;
   int32_t last_cw;
   int last_y_axis;            /* of a Stelladaptor */
   uint32_t gray_index;
   unsigned ccw_event;
   unsigned cw_event;
   unsigned fire_event;
   unsigned analog_event;
   unsigned x_axis_event;      /* of a Stelladaptor, with a joystick */
   unsigned y_axis_event;      /* and with a driving controller */

   /* Whether the mouse is this one, or one of its axes and buttons */
   bool use_mouse;
   bool use_mouse_x;
   bool use_mouse_y;
} driving_t;

static bool setup(controller_t *controller, const controller_config_t *config)
{
   driving_t *driving = (driving_t*)controller;

   if (config->jack == CONTROLLER_JACK_LEFT)
   {
      driving->ccw_event    = config->second ? EVENT_QTJoystickThreeLeft : EVENT_LeftDrivingCCW;
      driving->cw_event     = config->second ? EVENT_QTJoystickThreeRight : EVENT_LeftDrivingCW;
      driving->fire_event   = config->second ? EVENT_QTJoystickThreeFire : EVENT_LeftDrivingFire;
      driving->analog_event = config->second ? EVENT_NoType : EVENT_LeftDrivingAnalog;
      driving->x_axis_event = EVENT_SALeftAxis0Value;
      driving->y_axis_event = EVENT_SALeftAxis1Value;
   }
   else
   {
      driving->ccw_event    = config->second ? EVENT_QTJoystickFourLeft : EVENT_RightDrivingCCW;
      driving->cw_event     = config->second ? EVENT_QTJoystickFourRight : EVENT_RightDrivingCW;
      driving->fire_event   = config->second ? EVENT_QTJoystickFourFire : EVENT_RightDrivingFire;
      driving->analog_event = config->second ? EVENT_NoType : EVENT_RightDrivingAnalog;
      driving->x_axis_event = EVENT_SARightAxis0Value;
      driving->y_axis_event = EVENT_SARightAxis1Value;
   }
   return true;
}

static void update_fire(driving_t *driving)
{
   controller_t *controller = &driving->base;
   bool fire                = controller_event(controller, driving->fire_event) != 0;

   if ((driving->use_mouse || driving->use_mouse_x)
         && controller_event(controller, EVENT_MouseButtonLeftValue))
      fire = true;
   if ((driving->use_mouse || driving->use_mouse_y)
         && controller_event(controller, EVENT_MouseButtonRightValue))
      fire = true;

   controller->digital[CONTROLLER_PIN_SIX] = !controller_auto_fire(controller, 0, fire);
}

/* Buttons and sticks */
static void update_axes(driving_t *driving)
{
   enum { STICK_THRESHOLD = 16384 };

   const controller_t *controller = &driving->base;
   const float sensitivity        = controller_settings.driving_sensitivity;
   const int32_t ccw              = controller_event(controller, driving->ccw_event);
   const int32_t cw               = controller_event(controller, driving->cw_event);
   const int stick                = controller_event(controller, driving->x_axis_event);
   const int analog               = controller_event(controller, driving->analog_event);
   const int32_t old              = driving->fine_counter;

   /* A press counts at once: to the end of the step before, or to the start of
      the next one */
   if (ccw && !driving->last_ccw)
      driving->fine_counter = (int32_t)(((driving->gray_index + 4) * 256.0f) / sensitivity - 1);
   else if (cw && !driving->last_cw)
      driving->fine_counter = (int32_t)(((driving->gray_index + 1) * 256.0f) / sensitivity);
   else if (ccw || stick < -STICK_THRESHOLD)
      driving->fine_counter -= 64;
   else if (cw || stick > STICK_THRESHOLD)
      driving->fine_counter += 64;

   driving->last_ccw = ccw;
   driving->last_cw  = cw;

   /* At most as fast as a button */
   if (abs(analog) > controller_settings.analog_dead_zone)
      driving->fine_counter += analog / 512 + (analog >= 0);

   if (driving->fine_counter != old)
      driving->gray_index = (int32_t)((driving->fine_counter / 256.0f) * sensitivity) & 3;
}

static int mouse_step(const driving_t *driving, unsigned event)
{
   enum { THRESHOLD = 2 };
   const int move = controller_event(&driving->base, event);

   return move < -THRESHOLD ? -1 : move > THRESHOLD ? 1 : 0;
}

static void update_mouse(driving_t *driving)
{
   const int32_t old = driving->counter;

   if (driving->use_mouse || driving->use_mouse_x)
      driving->counter += mouse_step(driving, EVENT_MouseAxisXMove);
   if (driving->use_mouse_y)
      driving->counter += mouse_step(driving, EVENT_MouseAxisYMove);

   if (driving->counter != old)
      driving->gray_index = (driving->counter >> 2) & 3;
}

/* That sends the code itself, as one of four values of an axis */
static void update_stelladaptor(driving_t *driving)
{
   enum { THRESHOLD = 4096 };
   const int y = controller_event(&driving->base, driving->y_axis_event);

   /* Not for what is only jitter */
   if (y >= driving->last_y_axis - 1024 && y <= driving->last_y_axis + 1024)
      return;

   driving->last_y_axis = y;
   if (y <= -16384 - THRESHOLD)
      driving->gray_index = 3;   /* up */
   else if (y > 16384 + THRESHOLD)
      driving->gray_index = 1;   /* down */
   else if (y >= 16384 - THRESHOLD)
      driving->gray_index = 2;   /* up and down */
   else
      driving->gray_index = 0;

   /* The others go on from the middle of that step */
   driving->counter      = (int32_t)((driving->gray_index + 0.5f) * 4.0f
                         / controller_settings.driving_sensitivity);
   driving->fine_counter = (int32_t)(driving->counter * 256.0f / 4.0f);
}

static void update(controller_t *controller)
{
   static const uint8_t gray_codes[4] = { 3, 1, 0, 2 };
   driving_t *driving = (driving_t*)controller;
   uint8_t gray;

   update_fire(driving);
   update_axes(driving);
   update_mouse(driving);
   update_stelladaptor(driving);

   gray = gray_codes[driving->gray_index];
   controller->digital[CONTROLLER_PIN_ONE] = (gray & 1) != 0;
   controller->digital[CONTROLLER_PIN_TWO] = (gray & 2) != 0;
}

static bool set_mouse(controller_t *controller, enum controller_type x_type, int x_id,
                      enum controller_type y_type, int y_id)
{
   driving_t *driving = (driving_t*)controller;
   const int id       = controller->jack == CONTROLLER_JACK_LEFT ? 0 : 1;
   const bool x       = x_type == CONTROLLER_DRIVING && x_id == id;
   const bool y       = y_type == CONTROLLER_DRIVING && y_id == id;

   /* If it has both axes, only the first one turns it */
   driving->use_mouse   = x && y;
   driving->use_mouse_x = x && !y;
   driving->use_mouse_y = y && !x;
   return true;
}

static void save_motion(const controller_t *controller, serializer_t *out)
{
   const driving_t *driving = (const driving_t*)controller;

   serializer_put_int(out, driving->counter);
   serializer_put_int(out, driving->fine_counter);
   serializer_put_int(out, driving->last_ccw);
   serializer_put_int(out, driving->last_cw);
   serializer_put_int(out, driving->gray_index);
   serializer_put_int(out, driving->last_y_axis);
}

/* Far more than it can have been turned */
static int32_t load_int(serializer_t *in)
{
   const int32_t limit = 1 << 28;
   const int32_t value = serializer_get_int(in);
   return value < -limit ? -limit : value > limit ? limit : value;
}

static void load_motion(controller_t *controller, serializer_t *in)
{
   driving_t *driving = (driving_t*)controller;

   driving->counter      = load_int(in);
   driving->fine_counter = load_int(in);
   driving->last_ccw     = serializer_get_int(in);
   driving->last_cw      = serializer_get_int(in);
   driving->gray_index   = serializer_get_int(in) & 3;
   driving->last_y_axis  = load_int(in);
}

const controller_ops_t driving_ops = {
   "Driving", sizeof(driving_t), true, setup, NULL, NULL, NULL, NULL, NULL, NULL, update,
   set_mouse, NULL, NULL, save_motion, load_motion
};

/* 10 is the original */
void driving_set_sensitivity(int sensitivity)
{
   if (sensitivity < DRIVING_MIN_SENSE || sensitivity > DRIVING_MAX_SENSE)
      sensitivity = (DRIVING_MIN_SENSE + DRIVING_MAX_SENSE) / 2;
   controller_settings.driving_sensitivity = sensitivity / 10.0f;
}
