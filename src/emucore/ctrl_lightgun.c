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

#include <string.h>

#include "controller.h"
#include "tia.h"

/*
  The light gun of the Atari XG:

                  | Left port   | Right port
     Fire button  | SWCHA bit 4 | SWCHA bit 0   pin one
     Light        | INPT4 bit 7 | INPT5 bit 7   pin six
*/

typedef struct lightgun
{
   controller_t base;
   int offset_x;   /* from the beam to what a game takes it for */
   int offset_y;
} lightgun_t;

static bool setup(controller_t *controller, const controller_config_t *config)
{
   static const struct
   {
      const char *md5;
      int x;
      int y;
   } games[] = {
      /* Sentinel */
      { "8da51e0c4b6b46f7619425119c7d018e", -24, -5 },
      { "7e5ee26bc31ae8e4aa61388c935b9332", -24, -5 },
      /* Shooting Arcade */
      { "10c47acca2ecd212b900ad3cf6942dbb", -21, 5 },
      { "15c11ab6e4502b2010b18366133fc322", -21, 5 },
      { "557e893616648c37a27aab5a47acbf10", -21, 5 },
      { "5d7293f1892b66c014e8d222e06f6165", -21, 5 },
      { "b2ab209976354ad4a0e1676fc1fe5a82", -21, 5 },
      { "b5a1a189601a785bdb2f02a424080412", -21, 5 },
      { "c5bf03028b2e8f4950ec8835c6811d47", -21, 5 },
      { "f0ef9a1e5d4027a157636d7f19952bb5", -21, 5 },
      /* Bobby is Hungry */
      { "2559948f39b91682934ea99d90ede631", -21, 5 },
      { "e75ab446017448045b152eea78bf7910", -21, 5 },
      /* Guntest */
      { "d65900fefa7dc18ac3ad99c213e2fa4e", -25, 1 }
   };
   unsigned i;
   lightgun_t *gun = (lightgun_t*)controller;

   /* In between, for others */
   gun->offset_x = -23;
   gun->offset_y = 1;
   for (i = 0; i < sizeof(games) / sizeof(games[0]); i++)
      if (config->rom_md5 && !strcmp(config->rom_md5, games[i].md5))
      {
         gun->offset_x = games[i].x;
         gun->offset_y = games[i].y;
         break;
      }
   return true;
}

/* Whether the beam has yet to come to where the gun points. That is read many
   times per frame. */
static bool read(controller_t *controller, unsigned pin)
{
   int rect[4] = { 0, 0, 0, 0 };
   int mouse_x, mouse_y, x, y;
   const lightgun_t *gun = (const lightgun_t*)controller;
   const tia_t *tia      = controller->system->tia;

   if (pin != CONTROLLER_PIN_SIX)
      return controller->digital[pin];

   if (controller->host.picture)
      controller->host.picture(controller->host.data, rect);
   if (rect[2] == 0 || rect[3] == 0)
      return false;

   mouse_x = (controller_event(controller, EVENT_MouseAxisXValue) - rect[0])
           * (int)tia_width(tia) / rect[2];
   mouse_y = (controller_event(controller, EVENT_MouseAxisYValue) - rect[1])
           * (int)tia_height(tia) / rect[3];

   x = (int)tia_clocks_this_line(tia) - TIA_H_BLANK_CLOCKS + gun->offset_x;
   y = (int)tia_scanlines(tia) - (int)tia_start_line(tia) + gun->offset_y;
   if (x < 0)
      x += TIA_H_CLOCKS;

   return x - mouse_x < 0 || x - mouse_x >= 15 || y - mouse_y < 0;
}

static void update(controller_t *controller)
{
   controller->digital[CONTROLLER_PIN_ONE] = !controller_auto_fire(controller, 0,
         controller_event(controller, EVENT_LeftJoystickFire)
         || controller_mouse_button(controller));
}

const controller_ops_t lightgun_ops = {
   "Light Gun", sizeof(lightgun_t), false, setup, NULL, NULL, NULL, read, NULL, NULL,
   update, NULL, NULL, NULL, NULL, NULL
};
