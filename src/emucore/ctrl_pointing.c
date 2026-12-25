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

#include <limits.h>
#include <stdlib.h>

#include "ctrl_pointing.h"
#include "rng.h"
#include "tia.h"

#define MOUSE_FACTOR      0.8f
#define TRAK_BALL_FACTOR  0.4f   /* half of a mouse */

#define OFFSET_BITS       12
#define OFFSET_MASK       ((1 << OFFSET_BITS) - 1)

static bool setup(controller_t *controller, const controller_config_t *config)
{
   pointing_t *pointing = (pointing_t*)controller;

   (void)config;
   pointing->h.lines = 1;
   pointing->v.lines = 1;
   return true;
}

/* Every change up to the current line; 'step' is the direction it counts in */
static void catch_up(pointing_axis_t *axis, int line, int step)
{
   while (axis->next_line < line)
   {
      axis->count     += step;
      axis->next_line += axis->lines;
   }
   axis->count &= 3;
}

static uint8_t read_port(controller_t *controller)
{
   static const uint8_t amiga_h[4]   = { 0x0, 0x8, 0xa, 0x2 };
   static const uint8_t amiga_v[4]   = { 0x0, 0x4, 0x5, 0x1 };
   static const uint8_t atari_h[4]   = { 0x0, 0x1, 0x3, 0x2 };
   static const uint8_t atari_v[4]   = { 0x0, 0x4, 0xc, 0x8 };
   uint8_t port;
   unsigned pin;
   pointing_t *pointing = (pointing_t*)controller;
   const int line       = tia_scanlines(controller->system->tia);

   catch_up(&pointing->h, line, pointing->h.forward ? -1 : 1);
   catch_up(&pointing->v, line, pointing->v.forward ? 1 : -1);

   if (controller->type == CONTROLLER_AMIGA_MOUSE)
      port = amiga_h[pointing->h.count] | amiga_v[pointing->v.count];
   else if (controller->type == CONTROLLER_ATARI_MOUSE)
      port = atari_h[pointing->h.count] | atari_v[pointing->v.count];
   else  /* one bit that changes, and one for the direction */
      port = (pointing->h.forward ? 0x1 : 0) | (pointing->h.count & 1 ? 0x2 : 0)
           | (pointing->v.forward ? 0 : 0x4) | (pointing->v.count & 1 ? 0x8 : 0);

   for (pin = CONTROLLER_PIN_ONE; pin <= CONTROLLER_PIN_FOUR; pin++)
      controller->digital[pin] = ((port >> pin) & 1) != 0;
   return port;
}

static void move(controller_t *controller, pointing_axis_t *axis, int distance, float factor)
{
   const float moved = distance * factor * controller_settings.pointing_sensitivity
                     + axis->remainder;
   int count         = (int)(moved < 0 ? moved - 0.5 : moved + 0.5);

   axis->remainder = moved - count;
   if (count)
   {
      axis->forward   = count > 0;
      count           = abs(count);
      axis->lines     = (int)(tia_scanlines_last_frame(controller->system->tia) / count);
      if (axis->lines == 0)  /* faster than anyone can move it */
         axis->lines  = 1;
      axis->next_line = (axis->lines * axis->first_offset) >> OFFSET_BITS;
   }
   else
   {
      /* Nothing changes, and the next change is up to 1/8 later */
      axis->next_line    = INT_MAX;
      axis->first_offset = (((axis->first_offset << 3)
            + rng_next(controller->system->rng) % (1 << OFFSET_BITS)) >> 3) & OFFSET_MASK;
   }
}

static void update(controller_t *controller)
{
   pointing_t *pointing = (pointing_t*)controller;
   const float factor   = controller->type == CONTROLLER_TRAK_BALL ? TRAK_BALL_FACTOR
                                                                   : MOUSE_FACTOR;
   if (!pointing->use_mouse)
      return;

   move(controller, &pointing->h, controller_event(controller, EVENT_MouseAxisXMove), factor);
   move(controller, &pointing->v, -controller_event(controller, EVENT_MouseAxisYMove), factor);
   controller->digital[CONTROLLER_PIN_SIX] = !controller_auto_fire(controller, 0,
         controller_event(controller, EVENT_LeftJoystickFire)
         || controller_mouse_button(controller));
}

/* It takes all of the mouse, whatever port that is for */
static bool set_mouse(controller_t *controller, enum controller_type x_type, int x_id,
                      enum controller_type y_type, int y_id)
{
   ((pointing_t*)controller)->use_mouse =
         (x_type == controller->type || y_type == controller->type)
      && (x_id != -1 || y_id != -1);
   return true;
}

static void save_motion(const controller_t *controller, serializer_t *out)
{
   const pointing_axis_t *h = &((const pointing_t*)controller)->h;
   const pointing_axis_t *v = &((const pointing_t*)controller)->v;

   serializer_put_int(out, h->lines);
   serializer_put_int(out, v->lines);
   serializer_put_int(out, h->next_line);
   serializer_put_int(out, v->next_line);
   serializer_put_int(out, h->first_offset);
   serializer_put_int(out, v->first_offset);
   serializer_put_bool(out, h->forward);
   serializer_put_bool(out, v->forward);
   serializer_put_byte(out, h->count);
   serializer_put_byte(out, v->count);
   serializer_put_double(out, h->remainder);
   serializer_put_double(out, v->remainder);
}

/* Reading the port has to come to an end */
static void check_axis(pointing_axis_t *axis)
{
   if (axis->lines < 1)
      axis->lines = 1;
   if (axis->next_line < 0)
      axis->next_line = 0;
   if (!(axis->remainder > -1.0f && axis->remainder < 1.0f))
      axis->remainder = 0.0f;
   axis->first_offset &= OFFSET_MASK;
   axis->count        &= 3;
}

static void load_motion(controller_t *controller, serializer_t *in)
{
   pointing_axis_t *h = &((pointing_t*)controller)->h;
   pointing_axis_t *v = &((pointing_t*)controller)->v;

   h->lines        = serializer_get_int(in);
   v->lines        = serializer_get_int(in);
   h->next_line    = serializer_get_int(in);
   v->next_line    = serializer_get_int(in);
   h->first_offset = serializer_get_int(in);
   v->first_offset = serializer_get_int(in);
   h->forward      = serializer_get_bool(in);
   v->forward      = serializer_get_bool(in);
   h->count        = serializer_get_byte(in);
   v->count        = serializer_get_byte(in);
   h->remainder    = (float)serializer_get_double(in);
   v->remainder    = (float)serializer_get_double(in);
   check_axis(h);
   check_axis(v);
}

#define POINTING_OPS(name) { \
   name, sizeof(pointing_t), true, setup, NULL, NULL, read_port, NULL, NULL, NULL, update, \
   set_mouse, NULL, NULL, save_motion, load_motion }

const controller_ops_t amiga_mouse_ops = POINTING_OPS("Amiga mouse");
const controller_ops_t atari_mouse_ops = POINTING_OPS("Atari mouse");
const controller_ops_t trak_ball_ops   = POINTING_OPS("Trak-Ball");

/* 10 is the original */
void pointing_set_sensitivity(int sensitivity)
{
   if (sensitivity < POINTING_MIN_SENSE || sensitivity > POINTING_MAX_SENSE)
      sensitivity = (POINTING_MIN_SENSE + POINTING_MAX_SENSE) / 2;
   controller_settings.pointing_sensitivity = sensitivity / 10.0f;
}

/*
  The Mindlink, which was read with the muscles of the forehead and never came
  out. It sends its position bit by bit, when pin one is written. This was also
  heavily borrowed from z26.
*/

/* What the games know:
   Telepathy:           >= 0x6500 is a trigger
   Bionic Breakthrough: >= 0x4e00 calibrates, or >= 0x6100 on 06-22-84, where
                        it has to stay below 0x0c00 for the other end */
#define MINDLINK_MIN     0x0b00
#define MINDLINK_MAX     0x6500
#define MINDLINK_TRIGGER 0x8000   /* a button, that the original doesn't have */

typedef struct mindlink
{
   controller_t base;
   uint32_t position;
   uint32_t bit;                  /* that is sent next */
   bool use_mouse;
} mindlink_t;

static bool setup_mindlink(controller_t *controller, const controller_config_t *config)
{
   mindlink_t *mindlink = (mindlink_t*)controller;

   (void)config;
   mindlink->position = 0x2a00;
   mindlink->bit      = 1;
   return true;
}

static void next_bit(controller_t *controller)
{
   mindlink_t *mindlink = (mindlink_t*)controller;

   if (controller->digital[CONTROLLER_PIN_ONE])
   {
      controller->digital[CONTROLLER_PIN_THREE] = false;
      controller->digital[CONTROLLER_PIN_FOUR]  = (mindlink->position & mindlink->bit) != 0;
      mindlink->bit <<= 1;
   }
}

static void write_mindlink(controller_t *controller, unsigned pin, bool value)
{
   controller->digital[pin] = value;
}

static void update_mindlink(controller_t *controller)
{
   int position;
   unsigned pin;
   mindlink_t *mindlink = (mindlink_t*)controller;

   for (pin = CONTROLLER_PIN_ONE; pin <= CONTROLLER_PIN_FOUR; pin++)
      controller->digital[pin] = true;
   if (!mindlink->use_mouse)
      return;

   position = (int)(mindlink->position & ~(uint32_t)MINDLINK_TRIGGER)
            + controller_event(controller, EVENT_MouseAxisXMove)
            * controller_settings.mouse_sensitivity;
   mindlink->position = position < MINDLINK_MIN ? MINDLINK_MIN
                      : position > MINDLINK_MAX ? MINDLINK_MAX : position;
   if (controller_mouse_button(controller))
      mindlink->position |= MINDLINK_TRIGGER;

   mindlink->bit = 1;
   next_bit(controller);
}

static bool set_mouse_mindlink(controller_t *controller, enum controller_type x_type,
                               int x_id, enum controller_type y_type, int y_id)
{
   ((mindlink_t*)controller)->use_mouse =
         (x_type == CONTROLLER_MINDLINK || y_type == CONTROLLER_MINDLINK)
      && (x_id != -1 || y_id != -1);
   return true;
}

static void save_motion_mindlink(const controller_t *controller, serializer_t *out)
{
   serializer_put_int(out, ((const mindlink_t*)controller)->position);
   serializer_put_int(out, ((const mindlink_t*)controller)->bit);
}

static void load_motion_mindlink(controller_t *controller, serializer_t *in)
{
   ((mindlink_t*)controller)->position = serializer_get_int(in) & 0xffff;
   ((mindlink_t*)controller)->bit      = serializer_get_int(in);
}

const controller_ops_t mindlink_ops = {
   "MindLink", sizeof(mindlink_t), true, setup_mindlink, NULL, NULL, NULL, NULL,
   write_mindlink, next_bit, update_mindlink, set_mouse_mindlink, NULL, NULL,
   save_motion_mindlink, load_motion_mindlink
};
