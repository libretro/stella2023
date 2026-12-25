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

#include "controller.h"
#include "rng.h"
#include "tia.h"

/*
  The QuadTari, which has two controllers on a port. The game switches between
  them with bit 7 of VBLANK. Those are joysticks, driving controllers, the
  buttons of paddles, or a SaveKey or AtariVox.
*/

/* Comes before the pins in a state that has those of the controllers as well.
   The pins start with a boolean, which is never like this. */
#define ATTACHED_STATE 0x51

/* After a switch the inputs take some time, in CPU cycles */
#define SETTLE_CYCLES  76

typedef struct quadtari
{
   controller_t base;
   controller_t *attached[2];
   char name[48];
} quadtari_t;

static bool setup(controller_t *controller, const controller_config_t *config)
{
   int i;
   quadtari_t *quadtari = (quadtari_t*)controller;

   for (i = 0; i < 2; i++)
   {
      controller_config_t attached = *config;

      attached.type   = config->attached[i];
      attached.second = i == 1;
      switch (attached.type)
      {
         case CONTROLLER_PADDLES:
         case CONTROLLER_DRIVING:
         case CONTROLLER_ATARIVOX:
         case CONTROLLER_SAVE_KEY:
            break;
         default:
            attached.type = CONTROLLER_JOYSTICK;
            break;
      }
      quadtari->attached[i] = controller_new(&attached);
      if (!quadtari->attached[i])
         return false;
   }

   sprintf(quadtari->name, "QT(%s/%s)", quadtari->attached[0]->name, quadtari->attached[1]->name);
   controller->name = quadtari->name;

   /* That is how a game knows that it is there */
   controller->analog[CONTROLLER_PIN_FIVE] = analog_connect_to_vcc(0);
   controller->analog[CONTROLLER_PIN_NINE] = analog_connect_to_ground(0);
   return true;
}

static void free_attached(controller_t *controller)
{
   controller_delete(((quadtari_t*)controller)->attached[0]);
   controller_delete(((quadtari_t*)controller)->attached[1]);
}

controller_t *controller_attached(controller_t *controller, unsigned which)
{
   return controller->ops == &quadtari_ops ? ((quadtari_t*)controller)->attached[which] : NULL;
}

/* The one that the console sees now. That can change many times per frame. */
static controller_t *current(controller_t *controller)
{
   quadtari_t *quadtari = (quadtari_t*)controller;
   const tia_t *tia     = controller->system->tia;
   unsigned second;

   if (tia_dump_ports_cycles(tia) < SETTLE_CYCLES)
      second = rng_next(controller->system->rng) % 2 ? 0 : 1;
   else
      second = tia_register_value(tia, VBLANK) & 0x80 ? 1 : 0;
   return quadtari->attached[second];
}

static bool read(controller_t *controller, unsigned pin)
{
   controller_t *attached = current(controller);

   return controller_read(attached, pin);
}

static void write(controller_t *controller, unsigned pin, bool value)
{
   controller_t *attached = current(controller);

   if (attached->ops->write)
      attached->ops->write(attached, pin, value);
}

static void reset(controller_t *controller)
{
   controller_reset(((quadtari_t*)controller)->attached[0]);
   controller_reset(((quadtari_t*)controller)->attached[1]);
}

static void update(controller_t *controller)
{
   controller_update(((quadtari_t*)controller)->attached[0]);
   controller_update(((quadtari_t*)controller)->attached[1]);
}

/* The mouse is for the first one */
static bool set_mouse(controller_t *controller, enum controller_type x_type, int x_id,
                      enum controller_type y_type, int y_id)
{
   controller_t *first = ((quadtari_t*)controller)->attached[0];

   if (!first->ops->set_mouse)
      return false;
   if (x_type == CONTROLLER_QUAD_TARI && y_type == CONTROLLER_QUAD_TARI)
      x_type = y_type = first->type;
   return first->ops->set_mouse(first, x_type, x_id, y_type, y_id);
}

static bool save(const controller_t *controller, serializer_t *out)
{
   const quadtari_t *quadtari = (const quadtari_t*)controller;

   serializer_put_byte(out, ATTACHED_STATE);
   return controller_save_pins(controller, out)
       && controller_save(quadtari->attached[0], out)
       && controller_save(quadtari->attached[1], out);
}

static bool load(controller_t *controller, serializer_t *in)
{
   quadtari_t *quadtari = (quadtari_t*)controller;

   /* Older states only have the pins */
   if (serializer_peek_byte(in) != ATTACHED_STATE)
      return controller_load_pins(controller, in);

   serializer_get_byte(in);
   return controller_load_pins(controller, in)
       && controller_load(quadtari->attached[0], in)
       && controller_load(quadtari->attached[1], in);
}

static void save_motion(const controller_t *controller, serializer_t *out)
{
   controller_save_motion(((const quadtari_t*)controller)->attached[0], out);
   controller_save_motion(((const quadtari_t*)controller)->attached[1], out);
}

static void load_motion(controller_t *controller, serializer_t *in)
{
   controller_load_motion(((quadtari_t*)controller)->attached[0], in);
   controller_load_motion(((quadtari_t*)controller)->attached[1], in);
}

const controller_ops_t quadtari_ops = {
   "QuadTari", sizeof(quadtari_t), false, setup, free_attached, reset, NULL, read, write,
   NULL, update, set_mouse, save, load, save_motion, load_motion
};
