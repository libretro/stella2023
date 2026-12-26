//============================================================================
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
//============================================================================

#ifndef EVENTHANDLER_CONSTANTS_HXX
#define EVENTHANDLER_CONSTANTS_HXX

#include "input_host.h"
#include "input_map.h"

// The same as those of the C code: the different states of operation
enum class EventHandlerState {
  EMULATION = EVENT_STATE_EMULATION,
  TIMEMACHINE = EVENT_STATE_TIME_MACHINE,
  PLAYBACK = EVENT_STATE_PLAYBACK,
  PAUSE = EVENT_STATE_PAUSE,
  LAUNCHER = EVENT_STATE_LAUNCHER,
  OPTIONSMENU = EVENT_STATE_OPTIONS_MENU,
  CMDMENU = EVENT_STATE_COMMAND_MENU,
  HIGHSCORESMENU = EVENT_STATE_HIGH_SCORES_MENU,
  MESSAGEMENU = EVENT_STATE_MESSAGE_MENU,
  PLUSROMSMENU = EVENT_STATE_PLUS_ROMS_MENU,
  DEBUGGER = EVENT_STATE_DEBUGGER,
  NONE = EVENT_STATE_NONE
};

enum class MouseButton {
  LEFT,
  RIGHT,
  MIDDLE,
  WHEELDOWN,
  WHEELUP,
  NONE
};

static constexpr int JOY_CTRL_NONE = JOY_NONE;

enum class JoyAxis {
  X = 0,    // make sure these are set correctly,
  Y = 1,    // since they'll be used as array indices
  Z = 2,
  A3 = 3,
  NONE = JOY_CTRL_NONE
};

enum class JoyDir {
  NEG = JOY_DIR_NEG,
  POS = JOY_DIR_POS,
  NONE = JOY_DIR_NONE,
  ANALOG = JOY_DIR_ANALOG
};

enum class JoyHatDir {
  UP     = JOY_HAT_UP,
  DOWN   = JOY_HAT_DOWN,
  LEFT   = JOY_HAT_LEFT,
  RIGHT  = JOY_HAT_RIGHT,
  CENTER = JOY_HAT_CENTER
};

enum JoyHatMask {
  EVENT_HATUP_M     = 1 << JOY_HAT_UP,
  EVENT_HATDOWN_M   = 1 << JOY_HAT_DOWN,
  EVENT_HATLEFT_M   = 1 << JOY_HAT_LEFT,
  EVENT_HATRIGHT_M  = 1 << JOY_HAT_RIGHT,
  EVENT_HATCENTER_M = 1 << JOY_HAT_CENTER
};

enum class EventMode {
  kEmulationMode = EVENT_MODE_EMULATION, // active mapping used for emulation
  kMenuMode = EVENT_MODE_MENU,      // mapping used for dialogs
  kJoystickMode = EVENT_MODE_JOYSTICK,  // 5 extra modes for mapping controller keys separately for emulation mode
  kPaddlesMode = EVENT_MODE_PADDLES,
  kKeyboardMode = EVENT_MODE_KEYBOARD,
  kDrivingMode = EVENT_MODE_DRIVING,
  kCompuMateMode = EVENT_MODE_COMPUMATE, // cannot be remapped
  kCommonMode = EVENT_MODE_COMMON,    // mapping common between controllers
  kEditMode = EVENT_MODE_EDIT,      // mapping used in editable widgets
  kPromptMode = EVENT_MODE_PROMPT,    // extra mappings used in debugger's prompt widget
  kNumModes = EVENT_MODE_COUNT
};

namespace GUI
{
#ifdef RETRON77
  static const string SELECT = "Mode";
  static const string LEFT_DIFFICULTY = "P1 skill";
  static const string RIGHT_DIFFICULTY = "P2 skill";
  static const string LEFT_DIFF = "P1 Skill";
  static const string RIGHT_DIFF = "P2 Skill";
#else
  static const string SELECT = "Select";
  static const string LEFT_DIFFICULTY = "Left difficulty";
  static const string RIGHT_DIFFICULTY = "Right difficulty";
  static const string LEFT_DIFF = "Left Diff";
  static const string RIGHT_DIFF = "Right Diff";
#endif
}

#endif // EVENTHANDLER_CONSTANTS_HXX
