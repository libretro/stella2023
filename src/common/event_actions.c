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

#include <stddef.h>

#include "event_actions.h"
#include "events.h"

#define MENU      EVENT_GROUP_MENU
#define MISC      EVENT_GROUP_MISC
#define PICTURE   EVENT_GROUP_PICTURE
#define STATES    EVENT_GROUP_STATES
#define CONSOLE   EVENT_GROUP_CONSOLE
#define JOYSTICK  EVENT_GROUP_JOYSTICK
#define PADDLES   EVENT_GROUP_PADDLES
#define DRIVING   EVENT_GROUP_DRIVING
#define KEYBOARD  EVENT_GROUP_KEYBOARD
#define DEVICES   EVENT_GROUP_DEVICES
#define DEBUG     EVENT_GROUP_DEBUG
#define COMBO     EVENT_GROUP_COMBO

static const event_action_t emulation_actions[] = {
   { EVENT_Quit,                      MISC,     "Quit" },
   { EVENT_ReloadConsole,             MISC,     "Reload current ROM/load next game" },
   { EVENT_PreviousMultiCartRom,      MISC,     "Load previous multicart game" },
   { EVENT_ExitMode,                  MISC,     "Exit current Stella menu/mode" },
   { EVENT_OptionsMenuMode,           MISC,     "Enter Options menu UI" },
   { EVENT_CmdMenuMode,               MISC,     "Toggle Commands menu UI" },
#ifdef IMAGE_SUPPORT
   { EVENT_ToggleBezel,               MISC,     "Toggle bezel display" },
#endif
   { EVENT_HighScoresMenuMode,        MISC,     "Toggle High Scores UI" },
   { EVENT_PlusRomsSetupMode,         MISC,     "Toggle PlusROMs setup UI" },
   { EVENT_TogglePauseMode,           MISC,     "Toggle Pause mode" },
   { EVENT_StartPauseMode,            MISC,     "Start Pause mode" },
   { EVENT_Fry,                       MISC,     "Fry cartridge" },
   { EVENT_DecreaseSpeed,             MISC,     "Decrease emulation speed" },
   { EVENT_IncreaseSpeed,             MISC,     "Increase emulation speed" },
   { EVENT_ToggleTurbo,               MISC,     "Toggle 'Turbo' mode" },
   { EVENT_DebuggerMode,              DEBUG,    "Toggle Debugger mode" },

   { EVENT_ConsoleSelect,             CONSOLE,  "Select" },
   { EVENT_ConsoleReset,              CONSOLE,  "Reset" },
   { EVENT_ConsoleColor,              CONSOLE,  "Color TV" },
   { EVENT_ConsoleBlackWhite,         CONSOLE,  "Black & White TV" },
   { EVENT_ConsoleColorToggle,        CONSOLE,  "Toggle Color / B&W TV" },
   { EVENT_Console7800Pause,          CONSOLE,  "7800 Pause Key" },
   { EVENT_ConsoleLeftDiffA,          CONSOLE,  "Left Difficulty A" },
   { EVENT_ConsoleLeftDiffB,          CONSOLE,  "Left Difficulty B" },
   { EVENT_ConsoleLeftDiffToggle,     CONSOLE,  "Toggle Left Difficulty" },
   { EVENT_ConsoleRightDiffA,         CONSOLE,  "Right Difficulty A" },
   { EVENT_ConsoleRightDiffB,         CONSOLE,  "Right Difficulty B" },
   { EVENT_ConsoleRightDiffToggle,    CONSOLE,  "Toggle Right Difficulty" },
   { EVENT_SaveState,                 STATES,   "Save state" },
   { EVENT_SaveAllStates,             STATES,   "Save all TM states of current game" },
   { EVENT_PreviousState,             STATES,   "Change to previous state slot" },
   { EVENT_NextState,                 STATES,   "Change to next state slot" },
   { EVENT_ToggleAutoSlot,            STATES,   "Toggle automatic state slot change" },
   { EVENT_LoadState,                 STATES,   "Load state" },
   { EVENT_LoadAllStates,             STATES,   "Load saved TM states for current game" },

#ifdef IMAGE_SUPPORT
   { EVENT_TakeSnapshot,              MISC,     "Snapshot" },
   { EVENT_ToggleContSnapshots,       MISC,     "Save continuous snapsh. (as defined)" },
   { EVENT_ToggleContSnapshotsFrame,  MISC,     "Save continuous snapsh. (every frame)" },
#endif
   /* Global keys */
   { EVENT_PreviousSettingGroup,      MISC,     "Select previous setting group" },
   { EVENT_NextSettingGroup,          MISC,     "Select next setting group" },
   { EVENT_PreviousSetting,           MISC,     "Select previous setting" },
   { EVENT_NextSetting,               MISC,     "Select next setting" },
   { EVENT_SettingDecrease,           MISC,     "Decrease current setting" },
   { EVENT_SettingIncrease,           MISC,     "Increase current setting" },

   /* Controllers */
   { EVENT_LeftJoystickUp,            JOYSTICK, "Left Joystick Up" },
   { EVENT_LeftJoystickDown,          JOYSTICK, "Left Joystick Down" },
   { EVENT_LeftJoystickLeft,          JOYSTICK, "Left Joystick Left" },
   { EVENT_LeftJoystickRight,         JOYSTICK, "Left Joystick Right" },
   { EVENT_LeftJoystickFire,          JOYSTICK, "Left Joystick Fire" },
   { EVENT_LeftJoystickFire5,         JOYSTICK, "Left Top Booster Button, Button 'C'" },
   { EVENT_LeftJoystickFire9,         JOYSTICK, "Left Handle Grip Trigger, Button '3'" },

   { EVENT_RightJoystickUp,           JOYSTICK, "Right Joystick Up" },
   { EVENT_RightJoystickDown,         JOYSTICK, "Right Joystick Down" },
   { EVENT_RightJoystickLeft,         JOYSTICK, "Right Joystick Left" },
   { EVENT_RightJoystickRight,        JOYSTICK, "Right Joystick Right" },
   { EVENT_RightJoystickFire,         JOYSTICK, "Right Joystick Fire" },
   { EVENT_RightJoystickFire5,        JOYSTICK, "Right Top Booster Button, Button 'C'" },
   { EVENT_RightJoystickFire9,        JOYSTICK, "Right Handle Grip Trigger, Button '3'" },

   { EVENT_QTJoystickThreeUp,         JOYSTICK, "QuadTari Joystick 3 Up" },
   { EVENT_QTJoystickThreeDown,       JOYSTICK, "QuadTari Joystick 3 Down" },
   { EVENT_QTJoystickThreeLeft,       JOYSTICK, "QuadTari Joystick 3 Left" },
   { EVENT_QTJoystickThreeRight,      JOYSTICK, "QuadTari Joystick 3 Right" },
   { EVENT_QTJoystickThreeFire,       JOYSTICK, "QuadTari Joystick 3 Fire" },

   { EVENT_QTJoystickFourUp,          JOYSTICK, "QuadTari Joystick 4 Up" },
   { EVENT_QTJoystickFourDown,        JOYSTICK, "QuadTari Joystick 4 Down" },
   { EVENT_QTJoystickFourLeft,        JOYSTICK, "QuadTari Joystick 4 Left" },
   { EVENT_QTJoystickFourRight,       JOYSTICK, "QuadTari Joystick 4 Right" },
   { EVENT_QTJoystickFourFire,        JOYSTICK, "QuadTari Joystick 4 Fire" },

   { EVENT_LeftPaddleAAnalog,         PADDLES,  "Left Paddle A Analog" },
   { EVENT_LeftPaddleAIncrease,       PADDLES,  "Left Paddle A Turn Left" },
   { EVENT_LeftPaddleADecrease,       PADDLES,  "Left Paddle A Turn Right" },
   { EVENT_LeftPaddleAFire,           PADDLES,  "Left Paddle A Fire" },

   { EVENT_LeftPaddleBAnalog,         PADDLES,  "Left Paddle B Analog" },
   { EVENT_LeftPaddleBIncrease,       PADDLES,  "Left Paddle B Turn Left" },
   { EVENT_LeftPaddleBDecrease,       PADDLES,  "Left Paddle B Turn Right" },
   { EVENT_LeftPaddleBFire,           PADDLES,  "Left Paddle B Fire" },

   { EVENT_RightPaddleAAnalog,        PADDLES,  "Right Paddle A Analog" },
   { EVENT_RightPaddleAIncrease,      PADDLES,  "Right Paddle A Turn Left" },
   { EVENT_RightPaddleADecrease,      PADDLES,  "Right Paddle A Turn Right" },
   { EVENT_RightPaddleAFire,          PADDLES,  "Right Paddle A Fire" },

   { EVENT_RightPaddleBAnalog,        PADDLES,  "Right Paddle B Analog" },
   { EVENT_RightPaddleBIncrease,      PADDLES,  "Right Paddle B Turn Left" },
   { EVENT_RightPaddleBDecrease,      PADDLES,  "Right Paddle B Turn Right" },
   { EVENT_RightPaddleBFire,          PADDLES,  "Right Paddle B Fire" },

   { EVENT_QTPaddle3AFire,            PADDLES,  "QuadTari Paddle 3A Fire" },
   { EVENT_QTPaddle3BFire,            PADDLES,  "QuadTari Paddle 3B Fire" },
   { EVENT_QTPaddle4AFire,            PADDLES,  "QuadTari Paddle 4A Fire" },
   { EVENT_QTPaddle4BFire,            PADDLES,  "QuadTari Paddle 4B Fire" },

   { EVENT_LeftKeyboard1,             KEYBOARD, "Left Keyboard 1" },
   { EVENT_LeftKeyboard2,             KEYBOARD, "Left Keyboard 2" },
   { EVENT_LeftKeyboard3,             KEYBOARD, "Left Keyboard 3" },
   { EVENT_LeftKeyboard4,             KEYBOARD, "Left Keyboard 4" },
   { EVENT_LeftKeyboard5,             KEYBOARD, "Left Keyboard 5" },
   { EVENT_LeftKeyboard6,             KEYBOARD, "Left Keyboard 6" },
   { EVENT_LeftKeyboard7,             KEYBOARD, "Left Keyboard 7" },
   { EVENT_LeftKeyboard8,             KEYBOARD, "Left Keyboard 8" },
   { EVENT_LeftKeyboard9,             KEYBOARD, "Left Keyboard 9" },
   { EVENT_LeftKeyboardStar,          KEYBOARD, "Left Keyboard *" },
   { EVENT_LeftKeyboard0,             KEYBOARD, "Left Keyboard 0" },
   { EVENT_LeftKeyboardPound,         KEYBOARD, "Left Keyboard #" },

   { EVENT_RightKeyboard1,            KEYBOARD, "Right Keyboard 1" },
   { EVENT_RightKeyboard2,            KEYBOARD, "Right Keyboard 2" },
   { EVENT_RightKeyboard3,            KEYBOARD, "Right Keyboard 3" },
   { EVENT_RightKeyboard4,            KEYBOARD, "Right Keyboard 4" },
   { EVENT_RightKeyboard5,            KEYBOARD, "Right Keyboard 5" },
   { EVENT_RightKeyboard6,            KEYBOARD, "Right Keyboard 6" },
   { EVENT_RightKeyboard7,            KEYBOARD, "Right Keyboard 7" },
   { EVENT_RightKeyboard8,            KEYBOARD, "Right Keyboard 8" },
   { EVENT_RightKeyboard9,            KEYBOARD, "Right Keyboard 9" },
   { EVENT_RightKeyboardStar,         KEYBOARD, "Right Keyboard *" },
   { EVENT_RightKeyboard0,            KEYBOARD, "Right Keyboard 0" },
   { EVENT_RightKeyboardPound,        KEYBOARD, "Right Keyboard #" },

   { EVENT_LeftDrivingAnalog,         DRIVING,  "Left Driving Analog" },
   { EVENT_LeftDrivingCCW,            DRIVING,  "Left Driving Turn Left" },
   { EVENT_LeftDrivingCW,             DRIVING,  "Left Driving Turn Right" },
   { EVENT_LeftDrivingFire,           DRIVING,  "Left Driving Fire" },

   { EVENT_RightDrivingAnalog,        DRIVING,  "Right Driving Analog" },
   { EVENT_RightDrivingCCW,           DRIVING,  "Right Driving Turn Left" },
   { EVENT_RightDrivingCW,            DRIVING,  "Right Driving Turn Right" },
   { EVENT_RightDrivingFire,          DRIVING,  "Right Driving Fire" },

   /* Video */
   { EVENT_ToggleInter,               PICTURE,  "Toggle display interpolation" },
   { EVENT_VidmodeDecrease,           PICTURE,  "Previous zoom level" },
   { EVENT_VidmodeIncrease,           PICTURE,  "Next zoom level" },
   { EVENT_ToggleFullScreen,          PICTURE,  "Toggle fullscreen" },
#ifndef BSPF_MACOS
   { EVENT_ToggleAdaptRefresh,        PICTURE,  "Toggle fullscreen refresh rate adapt" },
#endif
   { EVENT_OverscanDecrease,          PICTURE,  "Decrease overscan in fullscreen mode" },
   { EVENT_OverscanIncrease,          PICTURE,  "Increase overscan in fullscreen mode" },
   { EVENT_ToggleCorrectAspectRatio,  PICTURE,  "Toggle aspect ratio correct scaling" },
   { EVENT_VSizeAdjustDecrease,       PICTURE,  "Decrease vertical display size" },
   { EVENT_VSizeAdjustIncrease,       PICTURE,  "Increase vertical display size" },
   { EVENT_VCenterDecrease,           PICTURE,  "Move display up" },
   { EVENT_VCenterIncrease,           PICTURE,  "Move display down" },
   { EVENT_FormatDecrease,            PICTURE,  "Decrease TV format" },
   { EVENT_FormatIncrease,            PICTURE,  "Increase TV format" },
   /* Palette settings */
   { EVENT_PaletteDecrease,           PICTURE,  "Switch to previous palette" },
   { EVENT_PaletteIncrease,           PICTURE,  "Switch to next palette" },
   { EVENT_PreviousPaletteAttribute,  PICTURE,  "Select previous palette attribute" },
   { EVENT_NextPaletteAttribute,      PICTURE,  "Select next palette attribute" },
   { EVENT_PaletteAttributeDecrease,  PICTURE,  "Decrease selected palette attribute" },
   { EVENT_PaletteAttributeIncrease,  PICTURE,  "Increase selected palette attribute" },
   /* Blargg TV effects */
   { EVENT_VidmodeStd,                PICTURE,  "Disable TV effects" },
   { EVENT_VidmodeRGB,                PICTURE,  "Select 'RGB' preset" },
   { EVENT_VidmodeSVideo,             PICTURE,  "Select 'S-Video' preset" },
   { EVENT_VidModeComposite,          PICTURE,  "Select 'Composite' preset" },
   { EVENT_VidModeBad,                PICTURE,  "Select 'Badly adjusted' preset" },
   { EVENT_VidModeCustom,             PICTURE,  "Select 'Custom' preset" },
   { EVENT_PreviousVideoMode,         PICTURE,  "Select previous TV effect mode preset" },
   { EVENT_NextVideoMode,             PICTURE,  "Select next TV effect mode preset" },
   { EVENT_PreviousAttribute,         PICTURE,  "Select previous 'Custom' attribute" },
   { EVENT_NextAttribute,             PICTURE,  "Select next 'Custom' attribute" },
   { EVENT_DecreaseAttribute,         PICTURE,  "Decrease selected 'Custom' attribute" },
   { EVENT_IncreaseAttribute,         PICTURE,  "Increase selected 'Custom' attribute" },
   /* Other TV effects */
   { EVENT_TogglePhosphor,            PICTURE,  "Toggle 'phosphor' effect" },
   { EVENT_PhosphorModeDecrease,      PICTURE,  "Decrease 'phosphor' enabling mode" },
   { EVENT_PhosphorModeIncrease,      PICTURE,  "Increase 'phosphor' enabling mode" },
   { EVENT_PhosphorDecrease,          PICTURE,  "Decrease 'phosphor' blend" },
   { EVENT_PhosphorIncrease,          PICTURE,  "Increase 'phosphor' blend" },
   { EVENT_ScanlinesDecrease,         PICTURE,  "Decrease scanlines" },
   { EVENT_ScanlinesIncrease,         PICTURE,  "Increase scanlines" },
   { EVENT_PreviousScanlineMask,      PICTURE,  "Switch to previous scanline mask" },
   { EVENT_NextScanlineMask,          PICTURE,  "Switch to next scanline mask" },
   /* Audio */
   { EVENT_SoundToggle,               PICTURE,  "Toggle sound" },
   { EVENT_VolumeDecrease,            PICTURE,  "Decrease volume" },
   { EVENT_VolumeIncrease,            PICTURE,  "Increase volume" },

   /* Devices & Ports */
   { EVENT_DecreaseDeadzone,          DEVICES,  "Decrease digital dead zone" },
   { EVENT_IncreaseDeadzone,          DEVICES,  "Increase digital dead zone" },
   { EVENT_DecAnalogDeadzone,         DEVICES,  "Decrease analog dead zone" },
   { EVENT_IncAnalogDeadzone,         DEVICES,  "Increase analog dead zone" },
   { EVENT_DecAnalogSense,            DEVICES,  "Decrease analog paddle sensitivity" },
   { EVENT_IncAnalogSense,            DEVICES,  "Increase analog paddle sensitivity" },
   { EVENT_DecAnalogLinear,           DEVICES,  "Decrease analog paddle linearity" },
   { EVENT_IncAnalogLinear,           DEVICES,  "Increase analog paddle linearity" },
   { EVENT_DecDejtterAveraging,       DEVICES,  "Decrease paddle dejitter averaging" },
   { EVENT_IncDejtterAveraging,       DEVICES,  "Increase paddle dejitter averaging" },
   { EVENT_DecDejtterReaction,        DEVICES,  "Decrease paddle dejitter reaction" },
   { EVENT_IncDejtterReaction,        DEVICES,  "Increase paddle dejitter reaction" },
   { EVENT_DecDigitalSense,           DEVICES,  "Decrease digital paddle sensitivity" },
   { EVENT_IncDigitalSense,           DEVICES,  "Increase digital paddle sensitivity" },
   { EVENT_ToggleAutoFire,            DEVICES,  "Toggle auto fire" },
   { EVENT_DecreaseAutoFire,          DEVICES,  "Decrease auto fire speed" },
   { EVENT_IncreaseAutoFire,          DEVICES,  "Increase auto fire speed" },
   { EVENT_ToggleFourDirections,      DEVICES,  "Toggle allow four joystick directions" },
   { EVENT_ToggleKeyCombos,           DEVICES,  "Toggle use of modifier key combos" },
   { EVENT_ToggleSAPortOrder,         DEVICES,  "Swap Stelladaptor port ordering" },
   /* Devices & Ports related properties */
   { EVENT_PreviousLeftPort,          DEVICES,  "Select previous left controller" },
   { EVENT_NextLeftPort,              DEVICES,  "Select next left controller" },
   { EVENT_PreviousRightPort,         DEVICES,  "Select previous right controller" },
   { EVENT_NextRightPort,             DEVICES,  "Select next right controller" },
   { EVENT_ToggleSwapPorts,           DEVICES,  "Toggle swap ports" },
   { EVENT_ToggleSwapPaddles,         DEVICES,  "Toggle swap paddles" },
   { EVENT_DecreasePaddleCenterX,     DEVICES,  "Decrease paddle x-center" },
   { EVENT_IncreasePaddleCenterX,     DEVICES,  "Increase paddle x-center" },
   { EVENT_DecreasePaddleCenterY,     DEVICES,  "Decrease paddle y-center" },
   { EVENT_IncreasePaddleCenterY,     DEVICES,  "Increase paddle y-center" },

   /* Mouse */
   { EVENT_PrevMouseAsController,     DEVICES,  "Select previous mouse controls" },
   { EVENT_NextMouseAsController,     DEVICES,  "Select next mouse controls" },
   { EVENT_DecMousePaddleSense,       DEVICES,  "Decrease mouse paddle sensitivity" },
   { EVENT_IncMousePaddleSense,       DEVICES,  "Increase mouse paddle sensitivity" },
   { EVENT_DecMouseTrackballSense,    DEVICES,  "Decrease mouse trackball sensitivity" },
   { EVENT_IncMouseTrackballSense,    DEVICES,  "Increase mouse trackball sensitivity" },
   { EVENT_DecreaseDrivingSense,      DEVICES,  "Decrease driving sensitivity" },
   { EVENT_IncreaseDrivingSense,      DEVICES,  "Increase driving sensitivity" },
   { EVENT_PreviousCursorVisbility,   DEVICES,  "Select prev. cursor visibility mode" },
   { EVENT_NextCursorVisbility,       DEVICES,  "Select next cursor visibility mode" },
   { EVENT_ToggleGrabMouse,           DEVICES,  "Toggle grab mouse" },
   /* Mouse related properties */
   { EVENT_PreviousMouseControl,      DEVICES,  "Select previous mouse emulation mode" },
   { EVENT_NextMouseControl,          DEVICES,  "Select next mouse emulation mode" },
   { EVENT_DecreaseMouseAxesRange,    DEVICES,  "Decrease mouse axes range" },
   { EVENT_IncreaseMouseAxesRange,    DEVICES,  "Increase mouse axes range" },

   /* Time Machine */
   { EVENT_ToggleTimeMachine,         STATES,   "Toggle 'Time Machine' mode" },
   { EVENT_TimeMachineMode,           STATES,   "Toggle 'Time Machine' UI" },
   { EVENT_RewindPause,               STATES,   "Rewind one state & enter Pause mode" },
   { EVENT_Rewind1Menu,               STATES,   "Rewind one state & enter TM UI" },
   { EVENT_Rewind10Menu,              STATES,   "Rewind 10 states & enter TM UI" },
   { EVENT_RewindAllMenu,             STATES,   "Rewind all states & enter TM UI" },
   { EVENT_UnwindPause,               STATES,   "Unwind one state & enter Pause mode" },
   { EVENT_Unwind1Menu,               STATES,   "Unwind one state & enter TM UI" },
   { EVENT_Unwind10Menu,              STATES,   "Unwind 10 states & enter TM UI" },
   { EVENT_UnwindAllMenu,             STATES,   "Unwind all states & enter TM UI" },
   { EVENT_TogglePlayBackMode,        STATES,   "Toggle 'Time Machine' playback mode" },

   /* Developer */
   { EVENT_ToggleDeveloperSet,        DEBUG,    "Toggle developer settings sets" },
   { EVENT_ToggleFrameStats,          DEBUG,    "Toggle frame stats" },
   { EVENT_ToggleP0Bit,               DEBUG,    "Toggle TIA Player0 object" },
   { EVENT_ToggleP0Collision,         DEBUG,    "Toggle TIA Player0 collisions" },
   { EVENT_ToggleP1Bit,               DEBUG,    "Toggle TIA Player1 object" },
   { EVENT_ToggleP1Collision,         DEBUG,    "Toggle TIA Player1 collisions" },
   { EVENT_ToggleM0Bit,               DEBUG,    "Toggle TIA Missile0 object" },
   { EVENT_ToggleM0Collision,         DEBUG,    "Toggle TIA Missile0 collisions" },
   { EVENT_ToggleM1Bit,               DEBUG,    "Toggle TIA Missile1 object" },
   { EVENT_ToggleM1Collision,         DEBUG,    "Toggle TIA Missile1 collisions" },
   { EVENT_ToggleBLBit,               DEBUG,    "Toggle TIA Ball object" },
   { EVENT_ToggleBLCollision,         DEBUG,    "Toggle TIA Ball collisions" },
   { EVENT_TogglePFBit,               DEBUG,    "Toggle TIA Playfield object" },
   { EVENT_TogglePFCollision,         DEBUG,    "Toggle TIA Playfield collisions" },
   { EVENT_ToggleBits,                DEBUG,    "Toggle all TIA objects" },
   { EVENT_ToggleCollisions,          DEBUG,    "Toggle all TIA collisions" },
   { EVENT_ToggleFixedColors,         DEBUG,    "Toggle TIA 'Fixed Debug Colors' mode" },
   { EVENT_ToggleColorLoss,           DEBUG,    "Toggle PAL color-loss effect" },
   { EVENT_ToggleJitter,              DEBUG,    "Toggle TV scanline 'Jitter' effect" },
   { EVENT_JitterSenseDecrease,       DEBUG,    "Decrease TV 'Jitter' sensitivity" },
   { EVENT_JitterSenseIncrease,       DEBUG,    "Increase TV 'Jitter' sensitivity" },
   { EVENT_JitterRecDecrease,         DEBUG,    "Decrease TV 'Jitter' roll" },
   { EVENT_JitterRecIncrease,         DEBUG,    "Increase TV 'Jitter' roll" },

   /* Combo */
   { EVENT_Combo1,                    COMBO,    "Combo 1" },
   { EVENT_Combo2,                    COMBO,    "Combo 2" },
   { EVENT_Combo3,                    COMBO,    "Combo 3" },
   { EVENT_Combo4,                    COMBO,    "Combo 4" },
   { EVENT_Combo5,                    COMBO,    "Combo 5" },
   { EVENT_Combo6,                    COMBO,    "Combo 6" },
   { EVENT_Combo7,                    COMBO,    "Combo 7" },
   { EVENT_Combo8,                    COMBO,    "Combo 8" },
   { EVENT_Combo9,                    COMBO,    "Combo 9" },
   { EVENT_Combo10,                   COMBO,    "Combo 10" },
   { EVENT_Combo11,                   COMBO,    "Combo 11" },
   { EVENT_Combo12,                   COMBO,    "Combo 12" },
   { EVENT_Combo13,                   COMBO,    "Combo 13" },
   { EVENT_Combo14,                   COMBO,    "Combo 14" },
   { EVENT_Combo15,                   COMBO,    "Combo 15" },
   { EVENT_Combo16,                   COMBO,    "Combo 16" },
};

static const event_action_t menu_actions[] = {
   { EVENT_UIHelp,                    MENU,     "Open context-sensitive help" },

   { EVENT_UIUp,                      MENU,     "Move Up" },
   { EVENT_UIDown,                    MENU,     "Move Down" },
   { EVENT_UILeft,                    MENU,     "Move Left" },
   { EVENT_UIRight,                   MENU,     "Move Right" },

   { EVENT_UIHome,                    MENU,     "Home" },
   { EVENT_UIEnd,                     MENU,     "End" },
   { EVENT_UIPgUp,                    MENU,     "Page Up" },
   { EVENT_UIPgDown,                  MENU,     "Page Down" },

   { EVENT_UIOK,                      MENU,     "OK" },
   { EVENT_UICancel,                  MENU,     "Cancel" },
   { EVENT_UISelect,                  MENU,     "Select item" },

   { EVENT_UINavPrev,                 MENU,     "Previous object" },
   { EVENT_UINavNext,                 MENU,     "Next object" },
   { EVENT_UITabPrev,                 MENU,     "Previous tab" },
   { EVENT_UITabNext,                 MENU,     "Next tab" },

   { EVENT_UIPrevDir,                 MENU,     "Parent directory" },
   { EVENT_ToggleFullScreen,          MENU,     "Toggle fullscreen" },
   { EVENT_ToggleUIPalette,           MENU,     "Toggle UI theme" },
   { EVENT_Quit,                      MENU,     "Quit" },
};

#define NUM_EMULATION_ACTIONS (int)(sizeof(emulation_actions) / sizeof(emulation_actions[0]))
#define NUM_MENU_ACTIONS      (int)(sizeof(menu_actions) / sizeof(menu_actions[0]))

const event_action_t *event_action_get(enum event_group group, int index)
{
   int i;

   if (index < 0)
      return NULL;
   if (group == EVENT_GROUP_MENU)
      return index < NUM_MENU_ACTIONS ? menu_actions + index : NULL;
   if (group == EVENT_GROUP_EMULATION)
      return index < NUM_EMULATION_ACTIONS ? emulation_actions + index : NULL;

   for (i = 0; i < NUM_EMULATION_ACTIONS; i++)
      if (emulation_actions[i].group == group && index-- == 0)
         return emulation_actions + i;
   return NULL;
}
