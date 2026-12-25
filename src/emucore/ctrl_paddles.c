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
#include <stdlib.h>

#ifdef _MSC_VER
#include <compat/msvc.h>
#endif

#include "controller.h"

/*
  A pair of paddles. Their potentiometers have a range that is emulated from
  an analog stick or a Stelladaptor with absolute values, from a mouse with
  relative ones, or from buttons that move it for as long as they are held.
*/

#define CHARGE_MIN 1
#define CHARGE_MAX 4096     /* for the full resistance */

#define CLAMP(value, low, high) \
   ((value) < (low) ? (low) : (value) > (high) ? (high) : (value))

typedef struct paddle
{
   int charge;
   int last_charge;
   int last_axis;
   int repeat;               /* how far a button moves it */
   uint16_t analog_event;
   uint16_t decrease_event;
   uint16_t increase_event;
   uint16_t fire_event;
   bool moving;              /* a button is held */
} paddle_t;

typedef struct paddles
{
   controller_t base;
   paddle_t paddle[2];
   int mouse_direction;      /* -1 if it is swapped */
   unsigned mouse_event;     /* the axis that moves a single one */
   bool swap_axis;

   /* The one that the mouse is, or that each axis is, or -1 */
   int mouse_paddle;
   int mouse_paddle_x;
   int mouse_paddle_y;
} paddles_t;

/* A is on the pins four and nine, and B on three and five */
#define FIRE_PIN(i)   (CONTROLLER_PIN_FOUR - (i))
#define ANALOG_PIN(i) (CONTROLLER_PIN_NINE - (i))

static void set_events(paddle_t *paddle, unsigned decrease, unsigned increase,
                       unsigned analog, unsigned fire)
{
   paddle->decrease_event = (uint16_t)decrease;
   paddle->increase_event = (uint16_t)increase;
   paddle->analog_event   = (uint16_t)analog;
   paddle->fire_event     = (uint16_t)fire;
}

static bool setup(controller_t *controller, const controller_config_t *config)
{
   int i;
   paddles_t *paddles        = (paddles_t*)controller;
   const bool swap_direction = config->type == CONTROLLER_PADDLES_IAXDR;
   paddle_t *a               = &paddles->paddle[config->swap_paddles ? 1 : 0];
   paddle_t *b               = &paddles->paddle[config->swap_paddles ? 0 : 1];

   if (config->jack == CONTROLLER_JACK_LEFT)
   {
      if (config->second)  /* only the buttons */
      {
         set_events(a, EVENT_NoType, EVENT_NoType, EVENT_NoType, EVENT_QTPaddle3AFire);
         set_events(b, EVENT_NoType, EVENT_NoType, EVENT_NoType, EVENT_QTPaddle3BFire);
      }
      else
      {
         set_events(a, EVENT_LeftPaddleADecrease, EVENT_LeftPaddleAIncrease,
               EVENT_LeftPaddleAAnalog, EVENT_LeftPaddleAFire);
         set_events(b, EVENT_LeftPaddleBDecrease, EVENT_LeftPaddleBIncrease,
               EVENT_LeftPaddleBAnalog, EVENT_LeftPaddleBFire);
      }
   }
   else if (config->second)
   {
      set_events(a, EVENT_NoType, EVENT_NoType, EVENT_NoType, EVENT_QTPaddle4AFire);
      set_events(b, EVENT_NoType, EVENT_NoType, EVENT_NoType, EVENT_QTPaddle4BFire);
   }
   else
   {
      set_events(a, EVENT_RightPaddleADecrease, EVENT_RightPaddleAIncrease,
            EVENT_RightPaddleAAnalog, EVENT_RightPaddleAFire);
      set_events(b, EVENT_RightPaddleBDecrease, EVENT_RightPaddleBIncrease,
            EVENT_RightPaddleBAnalog, EVENT_RightPaddleBFire);
   }

   for (i = 0; i < 2; i++)
   {
      paddle_t *paddle = &paddles->paddle[i];

      if (swap_direction)
      {
         const uint16_t event   = paddle->decrease_event;

         paddle->decrease_event = paddle->increase_event;
         paddle->increase_event = event;
      }
      paddle->charge         = controller_settings.paddle_range / 2;
      /* Games rely on a resistance that a paddle can have */
      controller->analog[i]  = analog_connect_to_vcc(0);
   }

   /* Many games move things to the sides, but some up and down */
   paddles->swap_axis       = config->type != CONTROLLER_PADDLES;
   paddles->mouse_event     = paddles->swap_axis ? EVENT_MouseAxisYMove : EVENT_MouseAxisXMove;
   paddles->mouse_direction = swap_direction ? -1 : 1;
   paddles->mouse_paddle    = -1;
   paddles->mouse_paddle_x  = -1;
   paddles->mouse_paddle_y  = -1;

   return true;
}

/* The resistance for a position, which 'axis' is changed to after filtering */
static analog_connection_t resistance_of(int last_axis, int *axis, int center)
{
   /* Higher for more dejittering, 0 for none */
   static const float base_factors[PADDLES_MAX_DEJITTER + 1] = {
      0.0f,
      0.50f, 0.59f, 0.67f, 0.74f, 0.80f,
      0.85f, 0.89f, 0.92f, 0.94f, 0.95f
   };
   /* Lower for more, 1 for none */
   static const float diff_factors[PADDLES_MAX_DEJITTER + 1] = {
      1.0f,
      1.0f / 181, 1.0f / 256, 1.0f / 362, 1.0f / 512, 1.0f / 724,
      1.0f / 1024, 1.0f / 1448, 1.0f / 2048, 1.0f / 2896, 1.0f / 4096
   };
   const int dead_zone = controller_settings.analog_dead_zone;
   const float range   = (float)(PADDLES_ANALOG_RANGE - dead_zone * 2);
   int now             = *axis;
   int dejittered, scaled;
   float dejitter, linear, position;

   if (now > dead_zone)
      now -= dead_zone;
   else if (now < -dead_zone)
      now += dead_zone;
   else
      now = 0;

   /* Only small changes are suppressed */
   dejitter   = powf(base_factors[controller_settings.paddle_dejitter_base],
         abs(now - last_axis) * diff_factors[controller_settings.paddle_dejitter_diff]);
   dejittered = (int)(now * (1 - dejitter) + last_axis * dejitter);
   if (abs(dejittered - now) > 10)
      now = dejittered;

   linear = now / (range / 2);
   if (now >= 0)
      linear = powf((float)fabs(linear), controller_settings.paddle_linearity);
   else
      linear = -powf((float)fabs(linear), controller_settings.paddle_linearity);
   now   = (int)(linear * (range / 2));
   *axis = now;

   /* Back to the whole range */
   scaled   = (int)(now * PADDLES_ANALOG_RANGE / range);
   position = (PADDLES_ANALOG_MAX_VALUE
         - (scaled * controller_settings.paddle_sensitivity + center)) / (float)PADDLES_ANALOG_RANGE;
   position = CLAMP(position, 0.0f, 1.0f);

   return analog_connect_to_vcc((uint32_t)(PADDLES_MAX_RESISTANCE * position));
}

/* The value of a stick stays, so that only a change can be from it, and not
   from something else that moves the paddle */
static bool update_analog(controller_t *controller, paddle_t *paddle, int i)
{
   int axis           = controller_event(controller, paddle->analog_event);
   const bool changed = abs(paddle->last_axis - axis) > 10;

   if (changed)
      controller_set_analog(controller, ANALOG_PIN(i),
            resistance_of(paddle->last_axis, &axis, controller_settings.paddle_center[i]));
   paddle->last_axis = axis;
   return changed;
}

static void move_by_mouse(const paddles_t *paddles, paddle_t *paddle, unsigned event)
{
   const int charge = paddle->charge - controller_event(&paddles->base, event)
                    * controller_settings.mouse_sensitivity * paddles->mouse_direction;

   paddle->charge = CLAMP(charge, CHARGE_MIN, controller_settings.paddle_range);
}

/* Whether a button of the mouse is pressed for it */
static bool update_mouse(paddles_t *paddles, paddle_t *paddle, int i)
{
   bool fire = false;
   const controller_t *controller = &paddles->base;

   if (paddles->mouse_paddle == i)
   {
      move_by_mouse(paddles, paddle, paddles->mouse_event);
      return controller_mouse_button(controller);
   }

   if (paddles->mouse_paddle_x == i)
   {
      move_by_mouse(paddles, paddle, EVENT_MouseAxisXMove);
      fire = controller_event(controller, EVENT_MouseButtonLeftValue) != 0;
   }
   if (paddles->mouse_paddle_y == i)
   {
      move_by_mouse(paddles, paddle, EVENT_MouseAxisYMove);
      if (controller_event(controller, EVENT_MouseButtonRightValue))
         fire = true;
   }
   return fire;
}

static void update_digital(paddles_t *paddles, paddle_t *paddle, int i)
{
   /* With the axes swapped the buttons of one move the other */
   int *charge = &paddles->paddle[paddles->swap_axis ? i ^ 1 : i].charge;

   if (paddle->moving && ++paddle->repeat > controller_settings.paddle_digital_sensitivity)
      paddle->repeat = controller_settings.paddle_digital_distance;

   paddle->moving = false;
   if (controller_event(&paddles->base, paddle->decrease_event))
   {
      paddle->moving = true;
      if (*charge > paddle->repeat)
         *charge -= paddle->repeat;
   }
   if (controller_event(&paddles->base, paddle->increase_event))
   {
      paddle->moving = true;
      if (*charge + paddle->repeat < controller_settings.paddle_range)
         *charge += paddle->repeat;
   }
}

static void update(controller_t *controller)
{
   int i;
   paddles_t *paddles = (paddles_t*)controller;

   for (i = 0; i < 2; i++)
   {
      paddle_t *paddle = &paddles->paddle[i];
      bool fire        = controller_event(controller, paddle->fire_event) != 0;

      if (!update_analog(controller, paddle, i))
      {
         if (update_mouse(paddles, paddle, i))
            fire = true;
         update_digital(paddles, paddle, i);

         if (paddle->charge != paddle->last_charge)
         {
            controller_set_analog(controller, ANALOG_PIN(i), analog_connect_to_vcc(
                  (uint32_t)(PADDLES_MAX_RESISTANCE * (paddle->charge / (double)CHARGE_MAX))));
            paddle->last_charge = paddle->charge;
         }
      }
      controller->digital[FIRE_PIN(i)] = !controller_auto_fire(controller, i, fire);
   }
}

static bool set_mouse(controller_t *controller, enum controller_type x_type, int x_id,
                      enum controller_type y_type, int y_id)
{
   paddles_t *paddles = (paddles_t*)controller;
   const int first    = controller->jack == CONTROLLER_JACK_LEFT ? 0 : 2;

#define PADDLE_OF(id) ((id) == first || (id) == first + 1 ? (id) - first : -1)

   if (x_type == CONTROLLER_PADDLES && y_type == CONTROLLER_PADDLES && x_id == y_id)
   {
      /* One of them, with the axis that the game wants */
      paddles->mouse_paddle   = PADDLE_OF(x_id);
      paddles->mouse_paddle_x = -1;
      paddles->mouse_paddle_y = -1;
   }
   else
   {
      /* Each axis can be another one */
      paddles->mouse_paddle = -1;
      if (x_type == CONTROLLER_PADDLES)
         paddles->mouse_paddle_x = PADDLE_OF(x_id);
      if (y_type == CONTROLLER_PADDLES)
         paddles->mouse_paddle_y = PADDLE_OF(y_id);
   }
#undef PADDLE_OF
   return true;
}

static void save_motion(const controller_t *controller, serializer_t *out)
{
   const paddle_t *a = &((const paddles_t*)controller)->paddle[0];
   const paddle_t *b = &((const paddles_t*)controller)->paddle[1];

   serializer_put_int(out, a->charge);
   serializer_put_int(out, b->charge);
   serializer_put_int(out, a->last_charge);
   serializer_put_int(out, b->last_charge);
   serializer_put_int(out, a->last_axis);
   serializer_put_int(out, b->last_axis);
   serializer_put_int(out, a->repeat);
   serializer_put_int(out, b->repeat);
   serializer_put_bool(out, a->moving);
   serializer_put_bool(out, b->moving);
}

/* Anything that a paddle can have is far inside of these */
static int load_int(serializer_t *in, int least)
{
   const int value = serializer_get_int(in);
   return CLAMP(value, least, 1 << 20);
}

static void load_motion(controller_t *controller, serializer_t *in)
{
   paddle_t *a = &((paddles_t*)controller)->paddle[0];
   paddle_t *b = &((paddles_t*)controller)->paddle[1];

   a->charge      = load_int(in, 0);
   b->charge      = load_int(in, 0);
   a->last_charge = load_int(in, -(1 << 20));
   b->last_charge = load_int(in, -(1 << 20));
   a->last_axis   = load_int(in, -(1 << 20));
   b->last_axis   = load_int(in, -(1 << 20));
   a->repeat      = load_int(in, 0);
   b->repeat      = load_int(in, 0);
   a->moving      = serializer_get_bool(in);
   b->moving      = serializer_get_bool(in);
}

const controller_ops_t paddles_ops = {
   "Paddles", sizeof(paddles_t), true, setup, NULL, NULL, NULL, NULL, NULL, NULL, update,
   set_mouse, NULL, NULL, save_motion, load_motion
};

void paddles_set_center(unsigned axis, int center)
{
   controller_settings.paddle_center[axis] =
      CLAMP(center, PADDLES_MIN_ANALOG_CENTER, PADDLES_MAX_ANALOG_CENTER) * 860;
}

float paddles_set_sensitivity(int sensitivity)
{
   /* 1 for a setting of 20 */
   return controller_settings.paddle_sensitivity = 0.148643628f * powf(1.1f,
      (float)CLAMP(sensitivity, PADDLES_MIN_ANALOG_SENSE, PADDLES_MAX_ANALOG_SENSE));
}

void paddles_set_linearity(int linearity)
{
   controller_settings.paddle_linearity =
      100.0f / CLAMP(linearity, PADDLES_MIN_ANALOG_LINEARITY, PADDLES_MAX_ANALOG_LINEARITY);
}

void paddles_set_dejitter_base(int strength)
{
   controller_settings.paddle_dejitter_base =
      CLAMP(strength, PADDLES_MIN_DEJITTER, PADDLES_MAX_DEJITTER);
}

void paddles_set_dejitter_diff(int strength)
{
   controller_settings.paddle_dejitter_diff =
      CLAMP(strength, PADDLES_MIN_DEJITTER, PADDLES_MAX_DEJITTER);
}

void paddles_set_digital_sensitivity(int sensitivity)
{
   sensitivity = CLAMP(sensitivity, PADDLES_MIN_DIGITAL_SENSE, PADDLES_MAX_DIGITAL_SENSE);
   controller_settings.paddle_digital_sensitivity = sensitivity;
   controller_settings.paddle_digital_distance    = 20 + (sensitivity << 3);
}

void paddles_set_range(int percent)
{
   controller_settings.paddle_range = (int)(CHARGE_MAX
      * (CLAMP(percent, PADDLES_MIN_MOUSE_RANGE, PADDLES_MAX_MOUSE_RANGE) / 100.0));
}
