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

#include "controller.h"

/*
  The keyboard controller: twelve keys in four rows, that the console pulls low
  one at a time, and three columns.
*/

#define PULL_UP 4700   /* Ohm */

typedef struct keyboard
{
   controller_t base;
   unsigned first_event;   /* 1, then the others row by row */
} keyboard_t;

enum column_state { COLUMN_OPEN, COLUMN_LOW, COLUMN_HIGH };

static bool setup_keyboard(controller_t *controller, const controller_config_t *config)
{
   ((keyboard_t*)controller)->first_event = config->jack == CONTROLLER_JACK_LEFT
                                          ? EVENT_LeftKeyboard1 : EVENT_RightKeyboard1;
   return true;
}

static enum column_state read_column(const keyboard_t *keyboard, unsigned column)
{
   unsigned row;
   enum column_state state = COLUMN_OPEN;

   for (row = 0; row < 4; row++)
      if (controller_event(&keyboard->base, keyboard->first_event + row * 3 + column))
      {
         if (!keyboard->base.digital[CONTROLLER_PIN_ONE + row])
            return COLUMN_LOW;
         state = COLUMN_HIGH;
      }
   return state;
}

static analog_connection_t column_signal(enum column_state state)
{
   return state == COLUMN_LOW ? analog_connect_to_ground(0)
        : state == COLUMN_HIGH ? analog_connect_to_vcc(0) : analog_connect_to_vcc(PULL_UP);
}

static void write_keyboard(controller_t *controller, unsigned pin, bool value)
{
   const keyboard_t *keyboard = (const keyboard_t*)controller;

   controller->digital[pin] = value;

   controller->digital[CONTROLLER_PIN_SIX] = read_column(keyboard, 2) != COLUMN_LOW;
   controller_set_analog(controller, CONTROLLER_PIN_FIVE, column_signal(read_column(keyboard, 1)));
   controller_set_analog(controller, CONTROLLER_PIN_NINE, column_signal(read_column(keyboard, 0)));
}

const controller_ops_t keyboard_ops = {
   "Keyboard", sizeof(keyboard_t), false, setup_keyboard, NULL, NULL, NULL, NULL,
   write_keyboard, NULL, NULL, NULL, NULL, NULL, NULL, NULL
};

/*
  The CompuMate has a keyboard on both ports, whose ten columns the cartridge
  goes through. This comes almost directly from z26.
*/

typedef struct compumate
{
   controller_t base;
   controller_t *left;       /* only known to the left one */
   controller_t *right;
   const uint8_t *column;
} compumate_t;

/* The keys of a column by the pin that they are on, and one that is another of
   them together with Shift, for a character that a PC has a key for */
typedef struct compumate_column
{
   uint16_t left_six;
   uint16_t left_six_shifted;
   uint16_t right_three;
   uint16_t right_six;
   uint16_t right_four;
} compumate_column_t;

static const compumate_column_t columns[10] = {
   { EVENT_CompuMate7, EVENT_NoType,
     EVENT_CompuMateU, EVENT_CompuMateJ, EVENT_CompuMateM },
   { EVENT_CompuMate6, EVENT_CompuMateQuestion,
     EVENT_CompuMateY, EVENT_CompuMateH, EVENT_CompuMateN },
   { EVENT_CompuMate8, EVENT_CompuMateLeftBracket,
     EVENT_CompuMateI, EVENT_CompuMateK, EVENT_CompuMateComma },
   { EVENT_CompuMate2, EVENT_CompuMateMinus,
     EVENT_CompuMateW, EVENT_CompuMateS, EVENT_CompuMateX },
   { EVENT_CompuMate3, EVENT_NoType,
     EVENT_CompuMateE, EVENT_CompuMateD, EVENT_CompuMateC },
   { EVENT_CompuMate0, EVENT_CompuMateQuote,
     EVENT_CompuMateP, EVENT_CompuMateEnter, EVENT_CompuMateSpace },
   { EVENT_CompuMate9, EVENT_CompuMateRightBracket,
     EVENT_CompuMateO, EVENT_CompuMateL, EVENT_CompuMatePeriod },
   { EVENT_CompuMate5, EVENT_CompuMateEquals,
     EVENT_CompuMateT, EVENT_CompuMateG, EVENT_CompuMateB },
   { EVENT_CompuMate1, EVENT_CompuMatePlus,
     EVENT_CompuMateQ, EVENT_CompuMateA, EVENT_CompuMateZ },
   { EVENT_CompuMate4, EVENT_CompuMateSlash,
     EVENT_CompuMateR, EVENT_CompuMateF, EVENT_CompuMateV }
};

/* The column with Space, where Backspace is Ctrl and Space */
#define SPACE_COLUMN 5

static bool setup_compumate(controller_t *controller, const controller_config_t *config)
{
   const bool left = config->jack == CONTROLLER_JACK_LEFT;

   controller->analog[CONTROLLER_PIN_NINE] = left ? analog_connect_to_ground(0)
                                                  : analog_connect_to_vcc(0);
   controller->analog[CONTROLLER_PIN_FIVE] = left ? analog_connect_to_vcc(0)
                                                  : analog_connect_to_ground(0);
   return true;
}

void controller_link_compumate(controller_t *left, controller_t *right,
                               const uint8_t *column)
{
   compumate_t *compumate = (compumate_t*)left;

   compumate->left   = left;
   compumate->right  = right;
   compumate->column = column;
}

/* Both ports are written at once, so that one of them does it for both */
static void compumate_port_written(controller_t *controller)
{
   const compumate_t *compumate = (const compumate_t*)controller;
   controller_t *left           = compumate->left;
   controller_t *right          = compumate->right;
   const compumate_column_t *keys;
   bool shift, ctrl;

   if (!left || !right)
      return;

   shift = controller_event(left, EVENT_CompuMateShift) != 0;
   ctrl  = controller_event(left, EVENT_CompuMateFunc) != 0;
   left->digital[CONTROLLER_PIN_SIX]    = true;
   right->digital[CONTROLLER_PIN_SIX]   = true;
   right->digital[CONTROLLER_PIN_THREE] = true;
   right->digital[CONTROLLER_PIN_FOUR]  = true;

   if (*compumate->column < sizeof(columns) / sizeof(columns[0]))
   {
      keys = &columns[*compumate->column];
      if (controller_event(left, keys->left_six))
         left->digital[CONTROLLER_PIN_SIX] = false;
      if (keys->left_six_shifted != EVENT_NoType
            && controller_event(left, keys->left_six_shifted))
      {
         left->digital[CONTROLLER_PIN_SIX] = false;
         shift = true;
      }
      if (controller_event(left, keys->right_three))
         right->digital[CONTROLLER_PIN_THREE] = false;
      if (controller_event(left, keys->right_six))
         right->digital[CONTROLLER_PIN_SIX]   = false;
      if (controller_event(left, keys->right_four))
         right->digital[CONTROLLER_PIN_FOUR]  = false;
      if (*compumate->column == SPACE_COLUMN
            && controller_event(left, EVENT_CompuMateBackspace))
      {
         right->digital[CONTROLLER_PIN_FOUR]  = false;
         ctrl = true;
      }
   }

   controller_set_analog(left, CONTROLLER_PIN_NINE,
         ctrl ? analog_connect_to_vcc(0) : analog_connect_to_ground(0));
   controller_set_analog(left, CONTROLLER_PIN_FIVE, analog_connect_to_vcc(0));
   controller_set_analog(right, CONTROLLER_PIN_NINE, analog_connect_to_vcc(0));
   controller_set_analog(right, CONTROLLER_PIN_FIVE,
         shift ? analog_connect_to_vcc(0) : analog_connect_to_ground(0));
}

const controller_ops_t compumate_ops = {
   "CompuMate", sizeof(compumate_t), false, setup_compumate, NULL, NULL, NULL, NULL, NULL,
   compumate_port_written, NULL, NULL, NULL, NULL, NULL, NULL
};
