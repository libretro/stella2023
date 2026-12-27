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

#ifndef EVENTS_H
#define EVENTS_H

#include <retro_atomic.h>
#include <retro_common_api.h>

RETRO_BEGIN_DECLS

/* Those of the console and of the controllers. The directions of a joystick
   follow each other, and so do the keys of a keyboard controller and those of
   the CompuMate. */
enum event_type
{
   EVENT_NoType,
   EVENT_ConsoleColor,
   EVENT_ConsoleBlackWhite,
   EVENT_Console7800Pause,
   EVENT_ConsoleLeftDiffA,
   EVENT_ConsoleLeftDiffB,
   EVENT_ConsoleRightDiffA,
   EVENT_ConsoleRightDiffB,
   EVENT_ConsoleSelect,
   EVENT_ConsoleReset,

   EVENT_LeftJoystickUp,
   EVENT_LeftJoystickDown,
   EVENT_LeftJoystickLeft,
   EVENT_LeftJoystickRight,
   EVENT_LeftJoystickFire,
   EVENT_LeftJoystickFire5,
   EVENT_LeftJoystickFire9,
   EVENT_RightJoystickUp,
   EVENT_RightJoystickDown,
   EVENT_RightJoystickLeft,
   EVENT_RightJoystickRight,
   EVENT_RightJoystickFire,
   EVENT_RightJoystickFire5,
   EVENT_RightJoystickFire9,

   EVENT_LeftPaddleADecrease,
   EVENT_LeftPaddleAIncrease,
   EVENT_LeftPaddleAAnalog,
   EVENT_LeftPaddleAFire,
   EVENT_LeftPaddleBDecrease,
   EVENT_LeftPaddleBIncrease,
   EVENT_LeftPaddleBAnalog,
   EVENT_LeftPaddleBFire,
   EVENT_RightPaddleADecrease,
   EVENT_RightPaddleAIncrease,
   EVENT_RightPaddleAAnalog,
   EVENT_RightPaddleAFire,
   EVENT_RightPaddleBDecrease,
   EVENT_RightPaddleBIncrease,
   EVENT_RightPaddleBAnalog,
   EVENT_RightPaddleBFire,

   EVENT_LeftKeyboard1,
   EVENT_LeftKeyboard2,
   EVENT_LeftKeyboard3,
   EVENT_LeftKeyboard4,
   EVENT_LeftKeyboard5,
   EVENT_LeftKeyboard6,
   EVENT_LeftKeyboard7,
   EVENT_LeftKeyboard8,
   EVENT_LeftKeyboard9,
   EVENT_LeftKeyboardStar,
   EVENT_LeftKeyboard0,
   EVENT_LeftKeyboardPound,

   EVENT_RightKeyboard1,
   EVENT_RightKeyboard2,
   EVENT_RightKeyboard3,
   EVENT_RightKeyboard4,
   EVENT_RightKeyboard5,
   EVENT_RightKeyboard6,
   EVENT_RightKeyboard7,
   EVENT_RightKeyboard8,
   EVENT_RightKeyboard9,
   EVENT_RightKeyboardStar,
   EVENT_RightKeyboard0,
   EVENT_RightKeyboardPound,

   EVENT_LeftDrivingCCW,
   EVENT_LeftDrivingCW,
   EVENT_LeftDrivingFire,
   EVENT_LeftDrivingAnalog,
   EVENT_RightDrivingCCW,
   EVENT_RightDrivingCW,
   EVENT_RightDrivingFire,
   EVENT_RightDrivingAnalog,

   EVENT_CompuMateFunc,
   EVENT_CompuMateShift,
   EVENT_CompuMate0,
   EVENT_CompuMate1,
   EVENT_CompuMate2,
   EVENT_CompuMate3,
   EVENT_CompuMate4,
   EVENT_CompuMate5,
   EVENT_CompuMate6,
   EVENT_CompuMate7,
   EVENT_CompuMate8,
   EVENT_CompuMate9,
   EVENT_CompuMateA,
   EVENT_CompuMateB,
   EVENT_CompuMateC,
   EVENT_CompuMateD,
   EVENT_CompuMateE,
   EVENT_CompuMateF,
   EVENT_CompuMateG,
   EVENT_CompuMateH,
   EVENT_CompuMateI,
   EVENT_CompuMateJ,
   EVENT_CompuMateK,
   EVENT_CompuMateL,
   EVENT_CompuMateM,
   EVENT_CompuMateN,
   EVENT_CompuMateO,
   EVENT_CompuMateP,
   EVENT_CompuMateQ,
   EVENT_CompuMateR,
   EVENT_CompuMateS,
   EVENT_CompuMateT,
   EVENT_CompuMateU,
   EVENT_CompuMateV,
   EVENT_CompuMateW,
   EVENT_CompuMateX,
   EVENT_CompuMateY,
   EVENT_CompuMateZ,
   EVENT_CompuMateComma,
   EVENT_CompuMatePeriod,
   EVENT_CompuMateEnter,
   EVENT_CompuMateSpace,
   EVENT_CompuMateQuestion,
   EVENT_CompuMateLeftBracket,
   EVENT_CompuMateRightBracket,
   EVENT_CompuMateMinus,
   EVENT_CompuMateQuote,
   EVENT_CompuMateBackspace,
   EVENT_CompuMateEquals,
   EVENT_CompuMatePlus,
   EVENT_CompuMateSlash,

   EVENT_MouseAxisXMove,
   EVENT_MouseAxisYMove,
   EVENT_MouseAxisXValue,
   EVENT_MouseAxisYValue,
   EVENT_MouseButtonLeftValue,
   EVENT_MouseButtonRightValue,

   EVENT_QTJoystickThreeUp,
   EVENT_QTJoystickThreeDown,
   EVENT_QTJoystickThreeLeft,
   EVENT_QTJoystickThreeRight,
   EVENT_QTJoystickThreeFire,
   EVENT_QTJoystickFourUp,
   EVENT_QTJoystickFourDown,
   EVENT_QTJoystickFourLeft,
   EVENT_QTJoystickFourRight,
   EVENT_QTJoystickFourFire,

   EVENT_SALeftAxis0Value,
   EVENT_SALeftAxis1Value,
   EVENT_SARightAxis0Value,
   EVENT_SARightAxis1Value,
   EVENT_QTPaddle3AFire,
   EVENT_QTPaddle3BFire,
   EVENT_QTPaddle4AFire,
   EVENT_QTPaddle4BFire,

   EVENT_LAST_TYPE
};

/* The value of each event, 0 for what isn't happening. Each stands on its own */
typedef struct events
{
   retro_atomic_int_t values[EVENT_LAST_TYPE];
} events_t;

#define events_get(events, type) retro_atomic_load_relaxed_int(&(events)->values[type])
#define events_set(events, type, value) \
   retro_atomic_store_relaxed_int(&(events)->values[type], value)

RETRO_END_DECLS

#endif
