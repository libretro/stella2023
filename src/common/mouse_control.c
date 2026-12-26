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
#include <string.h>

#include <string/stdstring.h>

#include "mouse_control.h"

static mouse_mode_t *add_mode(mouse_control_t *control, enum controller_type x_type, int x_id,
      enum controller_type y_type, int y_id)
{
   mouse_mode_t *mode = &control->modes[control->count++];

   mode->x_type = x_type;
   mode->x_id   = x_id;
   mode->y_type = y_type;
   mode->y_id   = y_id;
   return mode;
}

static bool set_mouse(controller_t *controller, const mouse_mode_t *mode)
{
   return controller->ops->set_mouse && controller->ops->set_mouse(controller,
         mode->x_type, mode->x_id, mode->y_type, mode->y_id);
}

/* Which axis is what, as two digits */
static bool add_axis_mode(mouse_control_t *control, const char *axes)
{
   static const struct
   {
      enum controller_type type;
      int id;
      const char *name;
   } uses[MOUSE_NUM_AXES] = {
      { CONTROLLER_PADDLES,  0,  "Left Paddle A"  },
      { CONTROLLER_PADDLES,  1,  "Left Paddle B"  },
      { CONTROLLER_PADDLES,  2,  "Right Paddle A" },
      { CONTROLLER_PADDLES,  3,  "Right Paddle B" },
      { CONTROLLER_DRIVING,  0,  "Left Driving"   },
      { CONTROLLER_DRIVING,  1,  "Right Driving"  },
      { CONTROLLER_MINDLINK, 0,  "Left MindLink"  },
      { CONTROLLER_MINDLINK, 1,  "Right MindLink" },
      { CONTROLLER_JOYSTICK, -1, "not used"       }
   };
   mouse_mode_t *mode;
   const int x = axes[0] - '0';
   const int y = axes[0] ? axes[1] - '0' : -1;

   if (x < 0 || x >= MOUSE_NUM_AXES || y < 0 || y >= MOUSE_NUM_AXES || (axes[2] && axes[2] != ' '))
      return false;

   mode = add_mode(control, uses[x].type, uses[x].id, uses[y].type, uses[y].id);
   sprintf(mode->message, "Mouse X-axis is %s, Y-axis is %s", uses[x].name, uses[y].name);
   return true;
}

static void add_controller_modes(mouse_control_t *control, controller_t *controller,
      bool is_right, bool swapped_ports, bool swapped_paddles)
{
   int i;
   static const mouse_mode_t none = { CONTROLLER_JOYSTICK, CONTROLLER_JOYSTICK, -1, -1, "" };
   const int id                   = is_right != swapped_ports;

   /* Does it use the mouse at all? */
   if (!set_mouse(controller, &none))
      return;

   if (controller->type == CONTROLLER_PADDLES)
      for (i = 0; i < 2; i++)
      {
         const int paddle = swapped_paddles ? 1 - i : i;
         mouse_mode_t *mode = add_mode(control, CONTROLLER_PADDLES, id * 2 + paddle,
               CONTROLLER_PADDLES, id * 2 + paddle);

         sprintf(mode->message, "Mouse is Paddle %d controller", is_right * 2 + paddle);
      }
   else
   {
      mouse_mode_t *mode = add_mode(control, controller->type, id, controller->type, id);

      sprintf(mode->message, "Mouse is %s %.40s controller", is_right ? "right" : "left",
            controller->name);
   }
}

static bool is_none(const char *axes)
{
   char word[5];

   strncpy(word, axes, 4);
   word[4] = '\0';
   return string_is_equal_noncase(word, "none") && (!axes[4] || axes[4] == ' ');
}

static bool is_analog(controller_t *controller)
{
   if (controller->type == CONTROLLER_QUAD_TARI)
      controller = controller_attached(controller, 0);
   return controller->ops->is_analog;
}

void mouse_control_init(mouse_control_t *control, controller_t *left, controller_t *right,
      const properties_t *properties, const char *use_mouse)
{
   const char *axes = properties_get(properties, PROP_CONTROLLER_MOUSE_AXIS);

   memset(control, 0, sizeof(*control));
   control->left  = left;
   control->right = right;

   if (string_is_equal_noncase(use_mouse, "never") || is_none(axes) ||
         (!string_is_equal_noncase(use_mouse, "always") && !is_analog(left) && !is_analog(right)))
      strcpy(add_mode(control, CONTROLLER_JOYSTICK, -1, CONTROLLER_JOYSTICK, -1)->message,
            "Mouse input is disabled");
   else
   {
      const char *range  = strchr(axes, ' ');
      const bool swapped = !string_is_equal_noncase(
            properties_get(properties, PROP_CONSOLE_SWAP_PORTS), "NO");
      const bool paddles = !string_is_equal_noncase(
            properties_get(properties, PROP_CONTROLLER_SWAP_PADDLES), "NO");
      char *end;
      long percent       = 100;

      add_axis_mode(control, axes);

      /* The one that a player with a single controller has comes first */
      add_controller_modes(control, swapped ? right : left, swapped, swapped, paddles);
      add_controller_modes(control, swapped ? left : right, !swapped, swapped, paddles);

      if (range)
      {
         percent = strtol(range, &end, 10);
         if (end == range)
            percent = 100;
      }
      paddles_set_range((int)percent);

      if (!control->count)
         strcpy(add_mode(control, CONTROLLER_JOYSTICK, -1, CONTROLLER_JOYSTICK, -1)->message,
               "Mouse not used for current controllers");
   }

   mouse_control_change(control, 0);
}

const char *mouse_control_change(mouse_control_t *control, int direction)
{
   bool left, right;
   const mouse_mode_t *mode;

   control->current += direction;
   if (control->current < 0)
      control->current = control->count - 1;
   else if (control->current >= control->count)
      control->current = 0;

   mode             = &control->modes[control->current];
   left             = set_mouse(control->left, mode);
   right            = set_mouse(control->right, mode);
   control->is_used = left || right;
   return mode->message;
}
