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

#ifndef MOUSE_CONTROL_H
#define MOUSE_CONTROL_H

#include <boolean.h>
#include <retro_common_api.h>

#include "controller.h"
#include "properties.h"

RETRO_BEGIN_DECLS

/* What an axis can be, as the properties say it */
enum mouse_axis
{
   MOUSE_LEFT_PADDLE_A = 0,
   MOUSE_LEFT_PADDLE_B,
   MOUSE_RIGHT_PADDLE_A,
   MOUSE_RIGHT_PADDLE_B,
   MOUSE_LEFT_DRIVING,
   MOUSE_RIGHT_DRIVING,
   MOUSE_LEFT_MINDLINK,
   MOUSE_RIGHT_MINDLINK,
   MOUSE_NOT_USED,
   MOUSE_NUM_AXES
};

/* The one from the properties, and up to two for each controller */
#define MOUSE_MAX_MODES 5

typedef struct mouse_mode
{
   enum controller_type x_type;
   enum controller_type y_type;
   int x_id;
   int y_id;
   char message[80];
} mouse_mode_t;

/**
  What the mouse stands for: either all of it for one controller, or each axis
  for another one if the properties of a ROM say so. The player can switch
  between everything that makes sense for the controllers.
*/
typedef struct mouse_control
{
   mouse_mode_t modes[MOUSE_MAX_MODES];
   int count;
   int current;
   controller_t *left;
   controller_t *right;
   bool is_used;              /* by one of the controllers */
} mouse_control_t;

/* Begins with the first mode. 'use_mouse' is "always", "never", or else it is
   used if there is an analog controller. The controllers are lent. */
void mouse_control_init(mouse_control_t *control, controller_t *left, controller_t *right,
      const properties_t *properties, const char *use_mouse);
/* What the mode is, 'direction' modes further */
const char *mouse_control_change(mouse_control_t *control, int direction);

RETRO_END_DECLS

#endif /* MOUSE_CONTROL_H */
