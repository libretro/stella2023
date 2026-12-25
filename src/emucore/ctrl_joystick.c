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
  The joystick, and what is one with more buttons:

  - the CBS Booster Grip, with a booster and a trigger
  - the gamepad of the Sega Genesis, whose button C works as well as B
  - the Joy 2B+, with buttons C and 3

  Those buttons are where paddles have their potentiometers.
*/

typedef struct joystick
{
   controller_t base;
   unsigned first_event;   /* up, then down, left, right and the fire buttons */
   bool use_mouse;
} joystick_t;

#define FIRE(joystick)   controller_event(&(joystick)->base, (joystick)->first_event + 4)
#define FIRE_5(joystick) controller_event(&(joystick)->base, (joystick)->first_event + 5)
#define FIRE_9(joystick) controller_event(&(joystick)->base, (joystick)->first_event + 6)

static bool setup(controller_t *controller, const controller_config_t *config)
{
   joystick_t *joystick = (joystick_t*)controller;

   if (config->jack == CONTROLLER_JACK_LEFT)
      joystick->first_event = config->second ? EVENT_QTJoystickThreeUp : EVENT_LeftJoystickUp;
   else
      joystick->first_event = config->second ? EVENT_QTJoystickFourUp : EVENT_RightJoystickUp;

   return true;
}

static bool setup_released(controller_t *controller, const controller_config_t *config)
{
   controller->analog[CONTROLLER_PIN_FIVE] = analog_connect_to_vcc(0);
   controller->analog[CONTROLLER_PIN_NINE] = analog_connect_to_vcc(0);
   return setup(controller, config);
}

/* The code for the mouse was taken from z26 */
static void update_axes(joystick_t *joystick)
{
   enum { THRESHOLD = 2 };

   int x, y;
   unsigned i;
   controller_t *controller = &joystick->base;

   for (i = 0; i < 4; i++)
      controller->digital[CONTROLLER_PIN_ONE + i] =
         controller_event(controller, joystick->first_event + i) == 0;

   if (!joystick->use_mouse)
      return;

   x = controller_event(controller, EVENT_MouseAxisXMove);
   y = controller_event(controller, EVENT_MouseAxisYMove);
   if (abs(y) <= abs(x) << 1 && abs(x) >= THRESHOLD)
      controller->digital[x < 0 ? CONTROLLER_PIN_THREE : CONTROLLER_PIN_FOUR] = false;
   if (abs(x) <= abs(y) << 1 && abs(y) >= THRESHOLD)
      controller->digital[y < 0 ? CONTROLLER_PIN_ONE : CONTROLLER_PIN_TWO] = false;
}

static void set_fire(controller_t *controller, bool pressed)
{
   controller->digital[CONTROLLER_PIN_SIX] = !controller_auto_fire(controller, 0, pressed);
}

/* The fire button and another one, for which there is the right mouse button */
static bool update_fire(joystick_t *joystick)
{
   bool fire   = FIRE(joystick) != 0;
   bool second = FIRE_5(joystick) != 0;

   if (joystick->use_mouse)
   {
      if (controller_event(&joystick->base, EVENT_MouseButtonLeftValue))
         fire = true;
      if (controller_event(&joystick->base, EVENT_MouseButtonRightValue))
         second = true;
   }
   set_fire(&joystick->base, fire);
   return second;
}

static void update(controller_t *controller)
{
   joystick_t *joystick = (joystick_t*)controller;

   set_fire(controller, FIRE(joystick)
         || (joystick->use_mouse && controller_mouse_button(controller)));
   update_axes(joystick);
}

static void update_booster_grip(controller_t *controller)
{
   joystick_t *joystick = (joystick_t*)controller;
   const bool booster   = update_fire(joystick);
   const bool trigger   = FIRE_9(joystick) != 0;

   controller_set_analog(controller, CONTROLLER_PIN_FIVE,
         booster ? analog_connect_to_vcc(0) : analog_disconnect());
   controller_set_analog(controller, CONTROLLER_PIN_NINE,
         trigger ? analog_connect_to_vcc(0) : analog_disconnect());
   update_axes(joystick);
}

static void update_genesis(controller_t *controller)
{
   joystick_t *joystick = (joystick_t*)controller;
   const bool c         = update_fire(joystick);

   controller_set_analog(controller, CONTROLLER_PIN_FIVE,
         c ? analog_connect_to_ground(0) : analog_connect_to_vcc(0));
   update_axes(joystick);
}

static void update_joy_2b_plus(controller_t *controller)
{
   joystick_t *joystick = (joystick_t*)controller;
   const bool c         = update_fire(joystick);
   const bool three     = FIRE_9(joystick) != 0;

   controller_set_analog(controller, CONTROLLER_PIN_FIVE,
         c ? analog_connect_to_ground(0) : analog_connect_to_vcc(0));
   controller_set_analog(controller, CONTROLLER_PIN_NINE,
         three ? analog_connect_to_ground(0) : analog_connect_to_vcc(0));
   update_axes(joystick);
}

/* It takes all of the mouse, or nothing */
static bool set_mouse(controller_t *controller, enum controller_type x_type, int x_id,
                      enum controller_type y_type, int y_id)
{
   ((joystick_t*)controller)->use_mouse =
         x_type == controller->type && y_type == controller->type && x_id == y_id
      && x_id == (controller->jack == CONTROLLER_JACK_LEFT ? 0 : 1);
   return true;
}

const controller_ops_t joystick_ops = {
   "Joystick", sizeof(joystick_t), false, setup, NULL, NULL, NULL, NULL, NULL, NULL,
   update, set_mouse, NULL, NULL, NULL, NULL
};
const controller_ops_t booster_grip_ops = {
   "Booster Grip", sizeof(joystick_t), false, setup, NULL, NULL, NULL, NULL, NULL, NULL,
   update_booster_grip, set_mouse, NULL, NULL, NULL, NULL
};
const controller_ops_t genesis_ops = {
   "Sega Genesis", sizeof(joystick_t), false, setup_released, NULL, NULL, NULL, NULL, NULL,
   NULL, update_genesis, set_mouse, NULL, NULL, NULL, NULL
};
const controller_ops_t joy_2b_plus_ops = {
   "Joy 2B+", sizeof(joystick_t), false, setup_released, NULL, NULL, NULL, NULL, NULL,
   NULL, update_joy_2b_plus, set_mouse, NULL, NULL, NULL, NULL
};
