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

#include <stdlib.h>
#include <string.h>

#include <compat/strl.h>

#include "events.h"
#include "input_names.h"
#include "json_text.h"
#include "keyboard_input.h"
#include "logger.h"
#include "stella_keys.h"

#define ARRAY_LENGTH(a) ((int)(sizeof(a) / sizeof((a)[0])))

/* A Mac has the Command key where others have Alt. */
#if defined(BSPF_MACOS) || defined(MACOS_KEYS)
#define MOD3   KBDM_GUI
#define CMD    KBDM_GUI
#define OPTION KBDM_ALT
#else
#define MOD3   KBDM_ALT
#endif

typedef struct key_default
{
   uint16_t event;
   uint16_t key;
   uint16_t modifiers;
} key_default_t;

/* ---------------------------------------------------------------------- */
/* The defaults, in which no key may be used twice in a mode              */
/* ---------------------------------------------------------------------- */

static const key_default_t common_keys[] = {
   { EVENT_ConsoleSelect,             KBDK_F1, KBDM_NONE },
   { EVENT_ConsoleReset,              KBDK_F2, KBDM_NONE },
   { EVENT_ConsoleColor,              KBDK_F3, KBDM_NONE },
   { EVENT_Console7800Pause,          KBDK_F3, MOD3 },
   { EVENT_ConsoleLeftDiffA,          KBDK_F5, KBDM_NONE },
   { EVENT_ConsoleRightDiffA,         KBDK_F7, KBDM_NONE },
   { EVENT_SaveState,                 KBDK_F9, KBDM_NONE },
   { EVENT_SaveAllStates,             KBDK_F9, MOD3 },
   { EVENT_PreviousState,             KBDK_F10, KBDM_SHIFT },
   { EVENT_NextState,                 KBDK_F10, KBDM_NONE },
   { EVENT_ToggleAutoSlot,            KBDK_F10, MOD3 },
   { EVENT_LoadState,                 KBDK_F11, KBDM_NONE },
   { EVENT_LoadAllStates,             KBDK_F11, MOD3 },
   { EVENT_TakeSnapshot,              KBDK_F12, KBDM_NONE },
#ifdef BSPF_MACOS
   { EVENT_TogglePauseMode,           KBDK_P, KBDM_SHIFT | MOD3 },
#else
   { EVENT_TogglePauseMode,           KBDK_PAUSE, KBDM_NONE },
#endif
   { EVENT_OptionsMenuMode,           KBDK_TAB, KBDM_NONE },
   { EVENT_CmdMenuMode,               KBDK_BACKSLASH, KBDM_NONE },
   { EVENT_ToggleBezel,               KBDK_B, KBDM_CTRL },
   { EVENT_TimeMachineMode,           KBDK_T, KBDM_SHIFT },
   { EVENT_DebuggerMode,              KBDK_GRAVE, KBDM_NONE },
   { EVENT_PlusRomsSetupMode,         KBDK_P, KBDM_SHIFT | KBDM_CTRL | MOD3 },
   { EVENT_ExitMode,                  KBDK_ESCAPE, KBDM_NONE },
#ifdef BSPF_MACOS
   { EVENT_Quit,                      KBDK_Q, MOD3 },
#else
   { EVENT_Quit,                      KBDK_Q, KBDM_CTRL },
#endif
   { EVENT_ReloadConsole,             KBDK_R, KBDM_CTRL },
   { EVENT_PreviousMultiCartRom,      KBDK_R, KBDM_SHIFT | KBDM_CTRL },

   { EVENT_VidmodeDecrease,           KBDK_MINUS, MOD3 },
   { EVENT_VidmodeIncrease,           KBDK_EQUALS, MOD3 },
   { EVENT_VCenterDecrease,           KBDK_PAGEUP, MOD3 },
   { EVENT_VCenterIncrease,           KBDK_PAGEDOWN, MOD3 },
   { EVENT_VSizeAdjustDecrease,       KBDK_PAGEDOWN, KBDM_SHIFT | MOD3 },
   { EVENT_VSizeAdjustIncrease,       KBDK_PAGEUP, KBDM_SHIFT | MOD3 },
   { EVENT_ToggleCorrectAspectRatio,  KBDK_C, KBDM_SHIFT | KBDM_CTRL },
   { EVENT_VolumeDecrease,            KBDK_LEFTBRACKET, MOD3 },
   { EVENT_VolumeIncrease,            KBDK_RIGHTBRACKET, MOD3 },
   { EVENT_SoundToggle,               KBDK_RIGHTBRACKET, KBDM_CTRL },

   { EVENT_ToggleFullScreen,          KBDK_RETURN, MOD3 },
   { EVENT_ToggleAdaptRefresh,        KBDK_R, MOD3 },
   { EVENT_OverscanDecrease,          KBDK_PAGEDOWN, KBDM_SHIFT },
   { EVENT_OverscanIncrease,          KBDK_PAGEUP, KBDM_SHIFT },
   { EVENT_PreviousVideoMode,         KBDK_1, KBDM_SHIFT | MOD3 },
   { EVENT_NextVideoMode,             KBDK_1, MOD3 },
   { EVENT_PreviousAttribute,         KBDK_2, KBDM_SHIFT | MOD3 },
   { EVENT_NextAttribute,             KBDK_2, MOD3 },
   { EVENT_DecreaseAttribute,         KBDK_3, KBDM_SHIFT | MOD3 },
   { EVENT_IncreaseAttribute,         KBDK_3, MOD3 },
   { EVENT_PhosphorDecrease,          KBDK_4, KBDM_SHIFT | MOD3 },
   { EVENT_PhosphorIncrease,          KBDK_4, MOD3 },
   { EVENT_TogglePhosphor,            KBDK_P, MOD3 },
   { EVENT_PhosphorModeIncrease,      KBDK_P, KBDM_CTRL | MOD3 },
   { EVENT_ScanlinesDecrease,         KBDK_5, KBDM_SHIFT | MOD3 },
   { EVENT_ScanlinesIncrease,         KBDK_5, MOD3 },
   { EVENT_PreviousScanlineMask,      KBDK_6, KBDM_SHIFT | MOD3 },
   { EVENT_NextScanlineMask,          KBDK_6, MOD3 },
   { EVENT_PreviousPaletteAttribute,  KBDK_9, KBDM_SHIFT | MOD3 },
   { EVENT_NextPaletteAttribute,      KBDK_9, MOD3 },
   { EVENT_PaletteAttributeDecrease,  KBDK_0, KBDM_SHIFT | MOD3 },
   { EVENT_PaletteAttributeIncrease,  KBDK_0, MOD3 },
   { EVENT_ToggleColorLoss,           KBDK_L, KBDM_CTRL },
   { EVENT_PaletteDecrease,           KBDK_P, KBDM_SHIFT | KBDM_CTRL },
   { EVENT_PaletteIncrease,           KBDK_P, KBDM_CTRL },
   { EVENT_FormatDecrease,            KBDK_F, KBDM_SHIFT | KBDM_CTRL },
   { EVENT_FormatIncrease,            KBDK_F, KBDM_CTRL },
#ifndef BSPF_MACOS
   { EVENT_PreviousSetting,           KBDK_END, KBDM_NONE },
   { EVENT_NextSetting,               KBDK_HOME, KBDM_NONE },
   { EVENT_PreviousSettingGroup,      KBDK_END, KBDM_CTRL },
   { EVENT_NextSettingGroup,          KBDK_HOME, KBDM_CTRL },
#else
   /* HOME & END keys are swapped on Mac keyboards */
   { EVENT_PreviousSetting,           KBDK_HOME, KBDM_NONE },
   { EVENT_NextSetting,               KBDK_END, KBDM_NONE },
   { EVENT_PreviousSettingGroup,      KBDK_HOME, KBDM_CTRL },
   { EVENT_NextSettingGroup,          KBDK_END, KBDM_CTRL },
#endif
   { EVENT_PreviousSetting,           KBDK_KP_1, KBDM_NONE },
   { EVENT_NextSetting,               KBDK_KP_7, KBDM_NONE },
   { EVENT_PreviousSettingGroup,      KBDK_KP_1, KBDM_CTRL },
   { EVENT_NextSettingGroup,          KBDK_KP_7, KBDM_CTRL },
   { EVENT_SettingDecrease,           KBDK_PAGEDOWN, KBDM_NONE },
   { EVENT_SettingDecrease,           KBDK_KP_3, KBDM_CTRL },
   { EVENT_SettingIncrease,           KBDK_PAGEUP, KBDM_NONE },
   { EVENT_SettingIncrease,           KBDK_KP_9, KBDM_CTRL },

   { EVENT_ToggleInter,               KBDK_I, KBDM_CTRL },
   { EVENT_DecreaseSpeed,             KBDK_S, KBDM_SHIFT | KBDM_CTRL },
   { EVENT_IncreaseSpeed,             KBDK_S, KBDM_CTRL },
   { EVENT_ToggleTurbo,               KBDK_T, KBDM_CTRL },
   { EVENT_JitterSenseDecrease,       KBDK_J, KBDM_SHIFT | MOD3 | KBDM_CTRL },
   { EVENT_JitterSenseIncrease,       KBDK_J, MOD3 | KBDM_CTRL },
   { EVENT_JitterRecDecrease,         KBDK_J, KBDM_SHIFT | KBDM_CTRL },
   { EVENT_JitterRecIncrease,         KBDK_J, KBDM_CTRL },
   { EVENT_ToggleDeveloperSet,        KBDK_D, MOD3 },
   { EVENT_ToggleJitter,              KBDK_J, MOD3 },
   { EVENT_ToggleFrameStats,          KBDK_L, MOD3 },
   { EVENT_ToggleTimeMachine,         KBDK_T, MOD3 },

#ifdef IMAGE_SUPPORT
   { EVENT_ToggleContSnapshots,       KBDK_S, MOD3 | KBDM_CTRL },
   { EVENT_ToggleContSnapshotsFrame,  KBDK_S, KBDM_SHIFT | MOD3 | KBDM_CTRL },
#endif

   { EVENT_DecreaseDeadzone,          KBDK_F1, KBDM_CTRL | KBDM_SHIFT },
   { EVENT_IncreaseDeadzone,          KBDK_F1, KBDM_CTRL },
   { EVENT_DecAnalogDeadzone,         KBDK_F1, KBDM_CTRL | MOD3 | KBDM_SHIFT },
   { EVENT_IncAnalogDeadzone,         KBDK_F1, KBDM_CTRL | MOD3 },
   { EVENT_DecAnalogSense,            KBDK_F2, KBDM_CTRL | KBDM_SHIFT },
   { EVENT_IncAnalogSense,            KBDK_F2, KBDM_CTRL },
   { EVENT_DecAnalogLinear,           KBDK_F2, KBDM_CTRL | MOD3 | KBDM_SHIFT },
   { EVENT_IncAnalogLinear,           KBDK_F2, KBDM_CTRL | MOD3 },
   { EVENT_DecDejtterAveraging,       KBDK_F3, KBDM_CTRL | KBDM_SHIFT },
   { EVENT_IncDejtterAveraging,       KBDK_F3, KBDM_CTRL },
   { EVENT_DecDejtterReaction,        KBDK_F4, KBDM_CTRL | KBDM_SHIFT },
   { EVENT_IncDejtterReaction,        KBDK_F4, KBDM_CTRL },
   { EVENT_DecDigitalSense,           KBDK_F5, KBDM_CTRL | KBDM_SHIFT },
   { EVENT_IncDigitalSense,           KBDK_F5, KBDM_CTRL },
   { EVENT_ToggleAutoFire,            KBDK_A, MOD3 },
   { EVENT_DecreaseAutoFire,          KBDK_A, KBDM_CTRL | KBDM_SHIFT },
   { EVENT_IncreaseAutoFire,          KBDK_A, KBDM_CTRL },
   { EVENT_ToggleFourDirections,      KBDK_F6, KBDM_CTRL },
   { EVENT_ToggleKeyCombos,           KBDK_F7, KBDM_CTRL },
   { EVENT_ToggleSAPortOrder,         KBDK_1, KBDM_CTRL },

   { EVENT_PrevMouseAsController,     KBDK_F8, KBDM_CTRL | KBDM_SHIFT },
   { EVENT_NextMouseAsController,     KBDK_F8, KBDM_CTRL },
   { EVENT_DecMousePaddleSense,       KBDK_F9, KBDM_CTRL | KBDM_SHIFT },
   { EVENT_IncMousePaddleSense,       KBDK_F9, KBDM_CTRL },
   { EVENT_DecMouseTrackballSense,    KBDK_F10, KBDM_CTRL | KBDM_SHIFT },
   { EVENT_IncMouseTrackballSense,    KBDK_F10, KBDM_CTRL },
   { EVENT_DecreaseDrivingSense,      KBDK_F11, KBDM_CTRL | KBDM_SHIFT },
   { EVENT_IncreaseDrivingSense,      KBDK_F11, KBDM_CTRL },
   { EVENT_PreviousCursorVisbility,   KBDK_F12, KBDM_CTRL | KBDM_SHIFT },
   { EVENT_NextCursorVisbility,       KBDK_F12, KBDM_CTRL },
   { EVENT_ToggleGrabMouse,           KBDK_G, KBDM_CTRL },

   { EVENT_PreviousLeftPort,          KBDK_2, KBDM_CTRL | KBDM_SHIFT },
   { EVENT_NextLeftPort,              KBDK_2, KBDM_CTRL },
   { EVENT_PreviousRightPort,         KBDK_3, KBDM_CTRL | KBDM_SHIFT },
   { EVENT_NextRightPort,             KBDK_3, KBDM_CTRL },
   { EVENT_ToggleSwapPorts,           KBDK_4, KBDM_CTRL },
   { EVENT_ToggleSwapPaddles,         KBDK_5, KBDM_CTRL },
   { EVENT_DecreasePaddleCenterX,     KBDK_6, KBDM_CTRL | KBDM_SHIFT },
   { EVENT_IncreasePaddleCenterX,     KBDK_6, KBDM_CTRL },
   { EVENT_DecreasePaddleCenterY,     KBDK_7, KBDM_CTRL | KBDM_SHIFT },
   { EVENT_IncreasePaddleCenterY,     KBDK_7, KBDM_CTRL },
   { EVENT_PreviousMouseControl,      KBDK_0, KBDM_CTRL | KBDM_SHIFT },
   { EVENT_NextMouseControl,          KBDK_0, KBDM_CTRL },
   { EVENT_DecreaseMouseAxesRange,    KBDK_8, KBDM_CTRL | KBDM_SHIFT },
   { EVENT_IncreaseMouseAxesRange,    KBDK_8, KBDM_CTRL },

   { EVENT_ToggleP0Collision,         KBDK_Z, KBDM_SHIFT | MOD3 },
   { EVENT_ToggleP0Bit,               KBDK_Z, MOD3 },
   { EVENT_ToggleP1Collision,         KBDK_X, KBDM_SHIFT | MOD3 },
   { EVENT_ToggleP1Bit,               KBDK_X, MOD3 },
   { EVENT_ToggleM0Collision,         KBDK_C, KBDM_SHIFT | MOD3 },
   { EVENT_ToggleM0Bit,               KBDK_C, MOD3 },
   { EVENT_ToggleM1Collision,         KBDK_V, KBDM_SHIFT | MOD3 },
   { EVENT_ToggleM1Bit,               KBDK_V, MOD3 },
   { EVENT_ToggleBLCollision,         KBDK_B, KBDM_SHIFT | MOD3 },
   { EVENT_ToggleBLBit,               KBDK_B, MOD3 },
   { EVENT_TogglePFCollision,         KBDK_N, KBDM_SHIFT | MOD3 },
   { EVENT_TogglePFBit,               KBDK_N, MOD3 },
   { EVENT_ToggleCollisions,          KBDK_COMMA, KBDM_SHIFT | MOD3 },
   { EVENT_ToggleBits,                KBDK_COMMA, MOD3 },
   { EVENT_ToggleFixedColors,         KBDK_PERIOD, MOD3 },

   { EVENT_RewindPause,               KBDK_LEFT, KBDM_CTRL | MOD3 },
   { EVENT_Rewind1Menu,               KBDK_LEFT, MOD3 },
   { EVENT_Rewind10Menu,              KBDK_LEFT, KBDM_SHIFT | MOD3 },
   { EVENT_RewindAllMenu,             KBDK_DOWN, MOD3 },
   { EVENT_UnwindPause,               KBDK_RIGHT, KBDM_CTRL | MOD3 },
   { EVENT_Unwind1Menu,               KBDK_RIGHT, MOD3 },
   { EVENT_Unwind10Menu,              KBDK_RIGHT, KBDM_SHIFT | MOD3 },
   { EVENT_UnwindAllMenu,             KBDK_UP, MOD3 },
   { EVENT_HighScoresMenuMode,        KBDK_INSERT, KBDM_NONE },
   { EVENT_TogglePlayBackMode,        KBDK_SPACE, KBDM_SHIFT },

#if defined(RETRON77)
   { EVENT_ConsoleColorToggle,        KBDK_F4, KBDM_NONE },   /* back ("COLOR","B/W") */
   { EVENT_ConsoleLeftDiffToggle,     KBDK_F6, KBDM_NONE },   /* front ("SKILL P1") */
   { EVENT_ConsoleRightDiffToggle,    KBDK_F8, KBDM_NONE },   /* front ("SKILL P2") */
   { EVENT_CmdMenuMode,               KBDK_F13, KBDM_NONE },   /* back ("4:3","16:9") */
   { EVENT_ExitMode,                  KBDK_BACKSPACE, KBDM_NONE },   /* back ("FRY") */
#else   /* defining duplicate keys must be avoided! */
   { EVENT_ConsoleBlackWhite,         KBDK_F4, KBDM_NONE },
   { EVENT_ConsoleLeftDiffB,          KBDK_F6, KBDM_NONE },
   { EVENT_ConsoleRightDiffB,         KBDK_F8, KBDM_NONE },
   { EVENT_Fry,                       KBDK_BACKSPACE, KBDM_SHIFT },
#endif
};

static const key_default_t menu_keys[] = {
   { EVENT_UIUp,                      KBDK_UP, KBDM_NONE },
   { EVENT_UIDown,                    KBDK_DOWN, KBDM_NONE },
   { EVENT_UILeft,                    KBDK_LEFT, KBDM_NONE },
   { EVENT_UIRight,                   KBDK_RIGHT, KBDM_NONE },
   { EVENT_UISelect,                  KBDK_RETURN, KBDM_NONE },
   { EVENT_UISelect,                  KBDK_SPACE, KBDM_NONE },

   { EVENT_UIHome,                    KBDK_HOME, KBDM_NONE },
   { EVENT_UIEnd,                     KBDK_END, KBDM_NONE },
   { EVENT_UIPgUp,                    KBDK_PAGEUP, KBDM_NONE },
   { EVENT_UIPgDown,                  KBDK_PAGEDOWN, KBDM_NONE },
   /* same with keypad */
   { EVENT_UIUp,                      KBDK_KP_8, KBDM_NONE },
   { EVENT_UIDown,                    KBDK_KP_2, KBDM_NONE },
   { EVENT_UILeft,                    KBDK_KP_4, KBDM_NONE },
   { EVENT_UIRight,                   KBDK_KP_6, KBDM_NONE },
   { EVENT_UISelect,                  KBDK_KP_ENTER, KBDM_NONE },

   { EVENT_UIHome,                    KBDK_KP_7, KBDM_NONE },
   { EVENT_UIEnd,                     KBDK_KP_1, KBDM_NONE },
   { EVENT_UIPgUp,                    KBDK_KP_9, KBDM_NONE },
   { EVENT_UIPgDown,                  KBDK_KP_3, KBDM_NONE },

   { EVENT_UICancel,                  KBDK_ESCAPE, KBDM_NONE },

   { EVENT_UINavPrev,                 KBDK_TAB, KBDM_SHIFT },
   { EVENT_UINavNext,                 KBDK_TAB, KBDM_NONE },
   { EVENT_UITabPrev,                 KBDK_TAB, KBDM_SHIFT | KBDM_CTRL },
   { EVENT_UITabNext,                 KBDK_TAB, KBDM_CTRL },

   { EVENT_ToggleUIPalette,           KBDK_T, MOD3 },
   { EVENT_ToggleFullScreen,          KBDK_RETURN, MOD3 },

#ifdef BSPF_MACOS
   { EVENT_Quit,                      KBDK_Q, MOD3 },
#else
   { EVENT_Quit,                      KBDK_Q, KBDM_CTRL },
#endif

#if defined(RETRON77)
   { EVENT_UIUp,                      KBDK_F9, KBDM_NONE },   /* front ("SAVE") */
   { EVENT_UIDown,                    KBDK_F2, KBDM_NONE },   /* front ("RESET") */
   { EVENT_UINavPrev,                 KBDK_F11, KBDM_NONE },   /* front ("LOAD") */
   { EVENT_UINavNext,                 KBDK_F1, KBDM_NONE },   /* front ("MODE") */
   { EVENT_UISelect,                  KBDK_F6, KBDM_NONE },   /* front ("SKILL P1") */
   { EVENT_UICancel,                  KBDK_F8, KBDM_NONE },   /* front ("SKILL P2") */
   { EVENT_UITabPrev,                 KBDK_F13, KBDM_NONE },   /* back ("4:3","16:9") */
   { EVENT_UITabNext,                 KBDK_BACKSPACE, KBDM_NONE },   /* back (FRY) */
#else   /* defining duplicate keys must be avoided! */
   { EVENT_UIPrevDir,                 KBDK_BACKSPACE, KBDM_NONE },
#ifdef BSPF_MACOS
   { EVENT_UIHelp,                    KBDK_SLASH, KBDM_SHIFT | CMD },
#else
   { EVENT_UIHelp,                    KBDK_F1, KBDM_NONE },
#endif
#endif
};

#ifdef GUI_SUPPORT
static const key_default_t edit_keys[] = {
   { EVENT_MoveLeftChar,              KBDK_LEFT, KBDM_NONE },
   { EVENT_MoveRightChar,             KBDK_RIGHT, KBDM_NONE },
   { EVENT_SelectLeftChar,            KBDK_LEFT, KBDM_SHIFT },
   { EVENT_SelectRightChar,           KBDK_RIGHT, KBDM_SHIFT },
#if defined(BSPF_MACOS) || defined(MACOS_KEYS)
   { EVENT_MoveLeftWord,              KBDK_LEFT, OPTION },
   { EVENT_MoveRightWord,             KBDK_RIGHT, OPTION },
   { EVENT_MoveHome,                  KBDK_HOME, KBDM_NONE },
   { EVENT_MoveHome,                  KBDK_A, KBDM_CTRL },
   { EVENT_MoveHome,                  KBDK_LEFT, CMD },
   { EVENT_MoveEnd,                   KBDK_END, KBDM_NONE },
   { EVENT_MoveEnd,                   KBDK_E, KBDM_CTRL },
   { EVENT_MoveEnd,                   KBDK_RIGHT, CMD },
   { EVENT_SelectLeftWord,            KBDK_LEFT, KBDM_SHIFT | OPTION },
   { EVENT_SelectRightWord,           KBDK_RIGHT, KBDM_SHIFT | OPTION },
   { EVENT_SelectHome,                KBDK_HOME, KBDM_SHIFT },
   { EVENT_SelectHome,                KBDK_LEFT, KBDM_SHIFT | CMD },
   { EVENT_SelectHome,                KBDK_A, KBDM_CTRL | KBDM_SHIFT },
   { EVENT_SelectEnd,                 KBDK_E, KBDM_SHIFT | KBDM_CTRL },
   { EVENT_SelectEnd,                 KBDK_RIGHT, KBDM_SHIFT | CMD },
   { EVENT_SelectEnd,                 KBDK_END, KBDM_SHIFT },
   { EVENT_SelectAll,                 KBDK_A, CMD },
   { EVENT_Delete,                    KBDK_DELETE, KBDM_NONE },
   { EVENT_Delete,                    KBDK_D, KBDM_CTRL },
   { EVENT_DeleteLeftWord,            KBDK_W, KBDM_CTRL },
   { EVENT_DeleteLeftWord,            KBDK_BACKSPACE, OPTION },
   { EVENT_DeleteRightWord,           KBDK_DELETE, OPTION },
   { EVENT_DeleteHome,                KBDK_U, KBDM_CTRL },
   { EVENT_DeleteHome,                KBDK_BACKSPACE, CMD },
   { EVENT_DeleteEnd,                 KBDK_K, KBDM_CTRL },
   { EVENT_Backspace,                 KBDK_BACKSPACE, KBDM_NONE },
   { EVENT_Undo,                      KBDK_Z, CMD },
   { EVENT_Redo,                      KBDK_Y, CMD },
   { EVENT_Redo,                      KBDK_Z, KBDM_SHIFT | CMD },
   { EVENT_Cut,                       KBDK_X, CMD },
   { EVENT_Copy,                      KBDK_C, CMD },
   { EVENT_Paste,                     KBDK_V, CMD },
#else
   { EVENT_MoveLeftWord,              KBDK_LEFT, KBDM_CTRL },
   { EVENT_MoveRightWord,             KBDK_RIGHT, KBDM_CTRL },
   { EVENT_MoveHome,                  KBDK_HOME, KBDM_NONE },
   { EVENT_MoveEnd,                   KBDK_END, KBDM_NONE },
   { EVENT_SelectLeftWord,            KBDK_LEFT, KBDM_SHIFT | KBDM_CTRL },
   { EVENT_SelectRightWord,           KBDK_RIGHT, KBDM_SHIFT | KBDM_CTRL },
   { EVENT_SelectHome,                KBDK_HOME, KBDM_SHIFT },
   { EVENT_SelectEnd,                 KBDK_END, KBDM_SHIFT },
   { EVENT_SelectAll,                 KBDK_A, KBDM_CTRL },
   { EVENT_Delete,                    KBDK_DELETE, KBDM_NONE },
   { EVENT_Delete,                    KBDK_KP_PERIOD, KBDM_NONE },
   { EVENT_Delete,                    KBDK_D, KBDM_CTRL },
   { EVENT_DeleteLeftWord,            KBDK_BACKSPACE, KBDM_CTRL },
   { EVENT_DeleteLeftWord,            KBDK_W, KBDM_CTRL },
   { EVENT_DeleteRightWord,           KBDK_DELETE, KBDM_CTRL },
   { EVENT_DeleteRightWord,           KBDK_D, KBDM_ALT },
   { EVENT_DeleteHome,                KBDK_HOME, KBDM_CTRL },
   { EVENT_DeleteHome,                KBDK_U, KBDM_CTRL },
   { EVENT_DeleteEnd,                 KBDK_END, KBDM_CTRL },
   { EVENT_DeleteEnd,                 KBDK_K, KBDM_CTRL },
   { EVENT_Backspace,                 KBDK_BACKSPACE, KBDM_NONE },
   { EVENT_Undo,                      KBDK_Z, KBDM_CTRL },
   { EVENT_Undo,                      KBDK_BACKSPACE, KBDM_ALT },
   { EVENT_Redo,                      KBDK_Y, KBDM_CTRL },
   { EVENT_Redo,                      KBDK_Z, KBDM_SHIFT | KBDM_CTRL },
   { EVENT_Redo,                      KBDK_BACKSPACE, KBDM_SHIFT | KBDM_ALT },
   { EVENT_Cut,                       KBDK_X, KBDM_CTRL },
   { EVENT_Cut,                       KBDK_DELETE, KBDM_SHIFT },
   { EVENT_Cut,                       KBDK_KP_PERIOD, KBDM_SHIFT },
   { EVENT_Copy,                      KBDK_C, KBDM_CTRL },
   { EVENT_Copy,                      KBDK_INSERT, KBDM_CTRL },
   { EVENT_Paste,                     KBDK_V, KBDM_CTRL },
   { EVENT_Paste,                     KBDK_INSERT, KBDM_SHIFT },
#endif
   { EVENT_EndEdit,                   KBDK_RETURN, KBDM_NONE },
   { EVENT_EndEdit,                   KBDK_KP_ENTER, KBDM_NONE },
   { EVENT_AbortEdit,                 KBDK_ESCAPE, KBDM_NONE },
};
#endif

#ifdef DEBUGGER_SUPPORT
static const key_default_t prompt_keys[] = {
   { EVENT_UINavNext,                 KBDK_TAB, KBDM_NONE },
   { EVENT_UINavPrev,                 KBDK_TAB, KBDM_SHIFT },
   { EVENT_UIPgUp,                    KBDK_PAGEUP, KBDM_NONE },
   { EVENT_UIPgUp,                    KBDK_PAGEUP, KBDM_SHIFT },
   { EVENT_UIPgDown,                  KBDK_PAGEDOWN, KBDM_NONE },
   { EVENT_UIPgDown,                  KBDK_PAGEDOWN, KBDM_SHIFT },
   { EVENT_UIHome,                    KBDK_HOME, KBDM_SHIFT },
   { EVENT_UIEnd,                     KBDK_END, KBDM_SHIFT },
   { EVENT_UIUp,                      KBDK_UP, KBDM_SHIFT },
   { EVENT_UIDown,                    KBDK_DOWN, KBDM_SHIFT },
   { EVENT_UILeft,                    KBDK_DOWN, KBDM_NONE },
   { EVENT_UIRight,                   KBDK_UP, KBDM_NONE },
};
#endif

static const key_default_t joystick_keys[] = {
   { EVENT_LeftJoystickUp,            KBDK_UP, KBDM_NONE },
   { EVENT_LeftJoystickDown,          KBDK_DOWN, KBDM_NONE },
   { EVENT_LeftJoystickLeft,          KBDK_LEFT, KBDM_NONE },
   { EVENT_LeftJoystickRight,         KBDK_RIGHT, KBDM_NONE },
   { EVENT_LeftJoystickUp,            KBDK_KP_8, KBDM_NONE },
   { EVENT_LeftJoystickDown,          KBDK_KP_2, KBDM_NONE },
   { EVENT_LeftJoystickLeft,          KBDK_KP_4, KBDM_NONE },
   { EVENT_LeftJoystickRight,         KBDK_KP_6, KBDM_NONE },
   { EVENT_LeftJoystickFire,          KBDK_SPACE, KBDM_NONE },
   { EVENT_LeftJoystickFire,          KBDK_LCTRL, KBDM_NONE },
   { EVENT_LeftJoystickFire,          KBDK_KP_5, KBDM_NONE },
   { EVENT_LeftJoystickFire5,         KBDK_4, KBDM_NONE },
   { EVENT_LeftJoystickFire5,         KBDK_RSHIFT, KBDM_NONE },
   { EVENT_LeftJoystickFire5,         KBDK_KP_9, KBDM_NONE },
   { EVENT_LeftJoystickFire9,         KBDK_5, KBDM_NONE },
   { EVENT_LeftJoystickFire9,         KBDK_RCTRL, KBDM_NONE },
   { EVENT_LeftJoystickFire9,         KBDK_KP_3, KBDM_NONE },

   { EVENT_RightJoystickUp,           KBDK_Y, KBDM_NONE },
   { EVENT_RightJoystickDown,         KBDK_H, KBDM_NONE },
   { EVENT_RightJoystickLeft,         KBDK_G, KBDM_NONE },
   { EVENT_RightJoystickRight,        KBDK_J, KBDM_NONE },
   { EVENT_RightJoystickFire,         KBDK_F, KBDM_NONE },
   { EVENT_RightJoystickFire5,        KBDK_6, KBDM_NONE },
   { EVENT_RightJoystickFire9,        KBDK_7, KBDM_NONE },

   /* Same as Joysticks Zero & One + SHIFT */
   { EVENT_QTJoystickThreeUp,         KBDK_UP, KBDM_SHIFT },
   { EVENT_QTJoystickThreeDown,       KBDK_DOWN, KBDM_SHIFT },
   { EVENT_QTJoystickThreeLeft,       KBDK_LEFT, KBDM_SHIFT },
   { EVENT_QTJoystickThreeRight,      KBDK_RIGHT, KBDM_SHIFT },
   { EVENT_QTJoystickThreeUp,         KBDK_KP_8, KBDM_SHIFT },
   { EVENT_QTJoystickThreeDown,       KBDK_KP_2, KBDM_SHIFT },
   { EVENT_QTJoystickThreeLeft,       KBDK_KP_4, KBDM_SHIFT },
   { EVENT_QTJoystickThreeRight,      KBDK_KP_6, KBDM_SHIFT },
   { EVENT_QTJoystickThreeFire,       KBDK_SPACE, KBDM_SHIFT },

   { EVENT_QTJoystickFourUp,          KBDK_Y, KBDM_SHIFT },
   { EVENT_QTJoystickFourDown,        KBDK_H, KBDM_SHIFT },
   { EVENT_QTJoystickFourLeft,        KBDK_G, KBDM_SHIFT },
   { EVENT_QTJoystickFourRight,       KBDK_J, KBDM_SHIFT },
   { EVENT_QTJoystickFourFire,        KBDK_F, KBDM_SHIFT },
};

static const key_default_t paddle_keys[] = {
   { EVENT_LeftPaddleADecrease,       KBDK_RIGHT, KBDM_NONE },
   { EVENT_LeftPaddleAIncrease,       KBDK_LEFT, KBDM_NONE },
   { EVENT_LeftPaddleAFire,           KBDK_SPACE, KBDM_NONE },
   { EVENT_LeftPaddleAFire,           KBDK_LCTRL, KBDM_NONE },
   { EVENT_LeftPaddleAFire,           KBDK_KP_5, KBDM_NONE },

   { EVENT_LeftPaddleBDecrease,       KBDK_DOWN, KBDM_NONE },
   { EVENT_LeftPaddleBIncrease,       KBDK_UP, KBDM_NONE },
   { EVENT_LeftPaddleBFire,           KBDK_4, KBDM_NONE },
   { EVENT_LeftPaddleBFire,           KBDK_RCTRL, KBDM_NONE },

   { EVENT_RightPaddleADecrease,      KBDK_J, KBDM_NONE },
   { EVENT_RightPaddleAIncrease,      KBDK_G, KBDM_NONE },
   { EVENT_RightPaddleAFire,          KBDK_F, KBDM_NONE },

   { EVENT_RightPaddleBDecrease,      KBDK_H, KBDM_NONE },
   { EVENT_RightPaddleBIncrease,      KBDK_Y, KBDM_NONE },
   { EVENT_RightPaddleBFire,          KBDK_6, KBDM_NONE },

   /* Same as Paddles Zero..Three Fire + SHIFT */
   { EVENT_QTPaddle3AFire,            KBDK_SPACE, KBDM_SHIFT },
   { EVENT_QTPaddle3BFire,            KBDK_4, KBDM_SHIFT },
   { EVENT_QTPaddle4AFire,            KBDK_F, KBDM_SHIFT },
   { EVENT_QTPaddle4BFire,            KBDK_6, KBDM_SHIFT },
};

static const key_default_t keyboard_keys[] = {
   { EVENT_LeftKeyboard1,             KBDK_1, KBDM_NONE },
   { EVENT_LeftKeyboard2,             KBDK_2, KBDM_NONE },
   { EVENT_LeftKeyboard3,             KBDK_3, KBDM_NONE },
   { EVENT_LeftKeyboard4,             KBDK_Q, KBDM_NONE },
   { EVENT_LeftKeyboard5,             KBDK_W, KBDM_NONE },
   { EVENT_LeftKeyboard6,             KBDK_E, KBDM_NONE },
   { EVENT_LeftKeyboard7,             KBDK_A, KBDM_NONE },
   { EVENT_LeftKeyboard8,             KBDK_S, KBDM_NONE },
   { EVENT_LeftKeyboard9,             KBDK_D, KBDM_NONE },
   { EVENT_LeftKeyboardStar,          KBDK_Z, KBDM_NONE },
   { EVENT_LeftKeyboard0,             KBDK_X, KBDM_NONE },
   { EVENT_LeftKeyboardPound,         KBDK_C, KBDM_NONE },

   { EVENT_RightKeyboard1,            KBDK_8, KBDM_NONE },
   { EVENT_RightKeyboard2,            KBDK_9, KBDM_NONE },
   { EVENT_RightKeyboard3,            KBDK_0, KBDM_NONE },
   { EVENT_RightKeyboard4,            KBDK_I, KBDM_NONE },
   { EVENT_RightKeyboard5,            KBDK_O, KBDM_NONE },
   { EVENT_RightKeyboard6,            KBDK_P, KBDM_NONE },
   { EVENT_RightKeyboard7,            KBDK_K, KBDM_NONE },
   { EVENT_RightKeyboard8,            KBDK_L, KBDM_NONE },
   { EVENT_RightKeyboard9,            KBDK_SEMICOLON, KBDM_NONE },
   { EVENT_RightKeyboardStar,         KBDK_COMMA, KBDM_NONE },
   { EVENT_RightKeyboard0,            KBDK_PERIOD, KBDM_NONE },
   { EVENT_RightKeyboardPound,        KBDK_SLASH, KBDM_NONE },
};

static const key_default_t driving_keys[] = {
   { EVENT_LeftDrivingCCW,            KBDK_LEFT, KBDM_NONE },
   { EVENT_LeftDrivingCW,             KBDK_RIGHT, KBDM_NONE },
   { EVENT_LeftDrivingCCW,            KBDK_KP_4, KBDM_NONE },
   { EVENT_LeftDrivingCW,             KBDK_KP_6, KBDM_NONE },
   { EVENT_LeftDrivingFire,           KBDK_SPACE, KBDM_NONE },
   { EVENT_LeftDrivingFire,           KBDK_LCTRL, KBDM_NONE },
   { EVENT_LeftDrivingFire,           KBDK_KP_5, KBDM_NONE },

   { EVENT_RightDrivingCCW,           KBDK_G, KBDM_NONE },
   { EVENT_RightDrivingCW,            KBDK_J, KBDM_NONE },
   { EVENT_RightDrivingFire,          KBDK_F, KBDM_NONE },
};

static const key_default_t compumate_keys[] = {
   { EVENT_CompuMateShift,            KBDK_LSHIFT, KBDM_NONE },
   { EVENT_CompuMateShift,            KBDK_RSHIFT, KBDM_NONE },
   { EVENT_CompuMateFunc,             KBDK_LCTRL, KBDM_NONE },
   { EVENT_CompuMateFunc,             KBDK_RCTRL, KBDM_NONE },
   { EVENT_CompuMate0,                KBDK_0, KBDM_NONE },
   { EVENT_CompuMate1,                KBDK_1, KBDM_NONE },
   { EVENT_CompuMate2,                KBDK_2, KBDM_NONE },
   { EVENT_CompuMate3,                KBDK_3, KBDM_NONE },
   { EVENT_CompuMate4,                KBDK_4, KBDM_NONE },
   { EVENT_CompuMate5,                KBDK_5, KBDM_NONE },
   { EVENT_CompuMate6,                KBDK_6, KBDM_NONE },
   { EVENT_CompuMate7,                KBDK_7, KBDM_NONE },
   { EVENT_CompuMate8,                KBDK_8, KBDM_NONE },
   { EVENT_CompuMate9,                KBDK_9, KBDM_NONE },
   { EVENT_CompuMateA,                KBDK_A, KBDM_NONE },
   { EVENT_CompuMateB,                KBDK_B, KBDM_NONE },
   { EVENT_CompuMateC,                KBDK_C, KBDM_NONE },
   { EVENT_CompuMateD,                KBDK_D, KBDM_NONE },
   { EVENT_CompuMateE,                KBDK_E, KBDM_NONE },
   { EVENT_CompuMateF,                KBDK_F, KBDM_NONE },
   { EVENT_CompuMateG,                KBDK_G, KBDM_NONE },
   { EVENT_CompuMateH,                KBDK_H, KBDM_NONE },
   { EVENT_CompuMateI,                KBDK_I, KBDM_NONE },
   { EVENT_CompuMateJ,                KBDK_J, KBDM_NONE },
   { EVENT_CompuMateK,                KBDK_K, KBDM_NONE },
   { EVENT_CompuMateL,                KBDK_L, KBDM_NONE },
   { EVENT_CompuMateM,                KBDK_M, KBDM_NONE },
   { EVENT_CompuMateN,                KBDK_N, KBDM_NONE },
   { EVENT_CompuMateO,                KBDK_O, KBDM_NONE },
   { EVENT_CompuMateP,                KBDK_P, KBDM_NONE },
   { EVENT_CompuMateQ,                KBDK_Q, KBDM_NONE },
   { EVENT_CompuMateR,                KBDK_R, KBDM_NONE },
   { EVENT_CompuMateS,                KBDK_S, KBDM_NONE },
   { EVENT_CompuMateT,                KBDK_T, KBDM_NONE },
   { EVENT_CompuMateU,                KBDK_U, KBDM_NONE },
   { EVENT_CompuMateV,                KBDK_V, KBDM_NONE },
   { EVENT_CompuMateW,                KBDK_W, KBDM_NONE },
   { EVENT_CompuMateX,                KBDK_X, KBDM_NONE },
   { EVENT_CompuMateY,                KBDK_Y, KBDM_NONE },
   { EVENT_CompuMateZ,                KBDK_Z, KBDM_NONE },
   { EVENT_CompuMateComma,            KBDK_COMMA, KBDM_NONE },
   { EVENT_CompuMatePeriod,           KBDK_PERIOD, KBDM_NONE },
   { EVENT_CompuMateEnter,            KBDK_RETURN, KBDM_NONE },
   { EVENT_CompuMateEnter,            KBDK_KP_ENTER, KBDM_NONE },
   { EVENT_CompuMateSpace,            KBDK_SPACE, KBDM_NONE },
   /* extra emulated keys */
   { EVENT_CompuMateQuestion,         KBDK_SLASH, KBDM_SHIFT },
   { EVENT_CompuMateLeftBracket,      KBDK_LEFTBRACKET, KBDM_NONE },
   { EVENT_CompuMateRightBracket,     KBDK_RIGHTBRACKET, KBDM_NONE },
   { EVENT_CompuMateMinus,            KBDK_MINUS, KBDM_NONE },
   { EVENT_CompuMateQuote,            KBDK_APOSTROPHE, KBDM_SHIFT },
#ifndef RETRON77
   { EVENT_CompuMateBackspace,        KBDK_BACKSPACE, KBDM_NONE },
#endif
   { EVENT_CompuMateEquals,           KBDK_EQUALS, KBDM_NONE },
   { EVENT_CompuMatePlus,             KBDK_EQUALS, KBDM_SHIFT },
   { EVENT_CompuMateSlash,            KBDK_SLASH, KBDM_NONE },
};

static const struct
{
   const key_default_t *list;
   int count;
   uint8_t mode;
   uint8_t set;      /* what is reset at once */
} defaults[] = {
   { common_keys,    ARRAY_LENGTH(common_keys),    EVENT_MODE_COMMON,    EVENT_MODE_EMULATION },
   { joystick_keys,  ARRAY_LENGTH(joystick_keys),  EVENT_MODE_JOYSTICK,  EVENT_MODE_EMULATION },
   { paddle_keys,    ARRAY_LENGTH(paddle_keys),    EVENT_MODE_PADDLES,   EVENT_MODE_EMULATION },
   { keyboard_keys,  ARRAY_LENGTH(keyboard_keys),  EVENT_MODE_KEYBOARD,  EVENT_MODE_EMULATION },
   { driving_keys,   ARRAY_LENGTH(driving_keys),   EVENT_MODE_DRIVING,   EVENT_MODE_EMULATION },
   { compumate_keys, ARRAY_LENGTH(compumate_keys), EVENT_MODE_COMPUMATE, EVENT_MODE_EMULATION },
#ifdef GUI_SUPPORT
   { edit_keys,      ARRAY_LENGTH(edit_keys),      EVENT_MODE_EDIT,      EVENT_MODE_EDIT },
#endif
#ifdef DEBUGGER_SUPPORT
   { prompt_keys,    ARRAY_LENGTH(prompt_keys),    EVENT_MODE_PROMPT,    EVENT_MODE_PROMPT },
#endif
   { menu_keys,      ARRAY_LENGTH(menu_keys),      EVENT_MODE_MENU,      EVENT_MODE_MENU }
};

/* What is kept in the settings */
static const struct
{
   const char *setting;
   uint8_t mode;
} saved[] = {
   { "keymap_emu", EVENT_MODE_COMMON },
   { "keymap_joy", EVENT_MODE_JOYSTICK },
   { "keymap_pad", EVENT_MODE_PADDLES },
   { "keymap_drv", EVENT_MODE_DRIVING },
   { "keymap_key", EVENT_MODE_KEYBOARD },
   { "keymap_ui",  EVENT_MODE_MENU }
};

/* ---------------------------------------------------------------------- */
/* The map                                                                */
/* ---------------------------------------------------------------------- */

/* Those that count for a key. One that is a modifier itself has none. */
static int get_modifiers(int key, int modifiers)
{
   if (key >= KBDK_LCTRL && key <= KBDK_RGUI)
      return KBDM_NONE;
   return modifiers & (KBDM_SHIFT | KBDM_CTRL | KBDM_ALT | KBDM_GUI);
}

static void add(keyboard_input_t *keyboard, int event, int mode, int key, int modifiers)
{
   input_map_add(&keyboard->map, input_key_id(mode, key), get_modifiers(key, modifiers), event);
}

static void erase(keyboard_input_t *keyboard, int mode, int key, int modifiers)
{
   input_map_erase(&keyboard->map, input_key_id(mode, key), get_modifiers(key, modifiers));
}

bool keyboard_is_mapped(const keyboard_input_t *keyboard, int mode, int key, int modifiers)
{
   return input_map_find(&keyboard->map, input_key_id(mode, key),
         get_modifiers(key, modifiers)) != NULL;
}

int keyboard_find_event(const keyboard_input_t *keyboard, int mode, int key, int modifiers)
{
   const input_mapping_t *found = input_map_find_best(&keyboard->map, input_key_id(mode, key),
         keyboard->use_modifiers ? get_modifiers(key, modifiers) : KBDM_NONE);

   return found ? found->event : EVENT_NoType;
}

bool keyboard_map(keyboard_input_t *keyboard, int event, int mode, int key, int modifiers)
{
   const input_controllers_t *controllers = &keyboard->controllers;
   const int event_mode                   = event_get_mode(event, mode);

   if (event_is_analog(event))
      return false;

   /* A key is either for all controllers or for some */
   if (event_mode == EVENT_MODE_COMMON)
   {
      erase(keyboard, EVENT_MODE_JOYSTICK, key, modifiers);
      erase(keyboard, EVENT_MODE_PADDLES, key, modifiers);
      erase(keyboard, EVENT_MODE_KEYBOARD, key, modifiers);
      erase(keyboard, EVENT_MODE_COMPUMATE, key, modifiers);
   }
   else if (event_mode != EVENT_MODE_MENU && event_mode != EVENT_MODE_EDIT &&
         event_mode != EVENT_MODE_PROMPT)
      erase(keyboard, EVENT_MODE_COMMON, key, modifiers);

   add(keyboard, event, event_mode, key, modifiers);
   if (event_mode == controllers->modes[0] || event_mode == controllers->modes[1] ||
         event_mode == controllers->second_modes[0] || event_mode == controllers->second_modes[1])
      add(keyboard, event, mode, key, modifiers);
   return true;
}

void keyboard_erase(keyboard_input_t *keyboard, int event, int mode)
{
   input_map_erase_event(&keyboard->map, event, mode);
   input_map_erase_event(&keyboard->map, event, event_get_mode(event, mode));
}

/* Those of dialogs can only be in the way of each other, and those of a
   controller in that of the common ones, too. */
static bool is_used(const keyboard_input_t *keyboard, int mode, int key, int modifiers)
{
   if (mode == EVENT_MODE_COMMON &&
         (keyboard_is_mapped(keyboard, EVENT_MODE_JOYSTICK, key, modifiers) ||
          keyboard_is_mapped(keyboard, EVENT_MODE_PADDLES, key, modifiers) ||
          keyboard_is_mapped(keyboard, EVENT_MODE_KEYBOARD, key, modifiers) ||
          keyboard_is_mapped(keyboard, EVENT_MODE_DRIVING, key, modifiers) ||
          keyboard_is_mapped(keyboard, EVENT_MODE_COMPUMATE, key, modifiers)))
      return true;
   return keyboard_is_mapped(keyboard, mode, key, modifiers) ||
      (mode != EVENT_MODE_MENU && keyboard_is_mapped(keyboard, EVENT_MODE_COMMON, key, modifiers));
}

/* With 'only_missing' just for the events that have no key yet, and only keys
   that aren't in use */
static void set_defaults(keyboard_input_t *keyboard, int event, int set, bool only_missing)
{
   int i, j;

   for (i = 0; i < ARRAY_LENGTH(defaults); i++)
   {
      const int mode = defaults[i].mode;

      if (defaults[i].set != set)
         continue;
      for (j = 0; j < defaults[i].count; j++)
      {
         const key_default_t *item = defaults[i].list + j;
         int key                   = item->key;

         if (mode == EVENT_MODE_EDIT && keyboard->is_qwertz)
            key = key == KBDK_Z ? KBDK_Y : key == KBDK_Y ? KBDK_Z : key;

         if (only_missing ? !input_map_has_event(&keyboard->map, item->event, mode) &&
               !is_used(keyboard, mode, key, item->modifiers) :
               event == EVENT_NoType || event == item->event)
            keyboard_map(keyboard, item->event, mode, key, item->modifiers);
      }
   }
}

void keyboard_set_default(keyboard_input_t *keyboard, int event, int mode)
{
   keyboard_erase(keyboard, event, mode);
   set_defaults(keyboard, event, mode, false);
}

/* ---------------------------------------------------------------------- */
/* Settings                                                               */
/* ---------------------------------------------------------------------- */

/* "<event>:<key>,<modifiers>|..." in numbers */
static void load_old(keyboard_input_t *keyboard, int mode, const char *text)
{
   int event, key, modifiers;
   const char *end = text + strlen(text);

   while (input_read_number(&text, end, " |:,", &event) &&
         input_read_number(&text, end, " |:,", &key) &&
         input_read_number(&text, end, " |:,", &modifiers))
      if (event > EVENT_NoType && event < EVENT_LAST_TYPE)
         add(keyboard, event, mode, key_has_name(key) ? key : KBDK_UNKNOWN, modifiers);
}

static void load(keyboard_input_t *keyboard, int mode, const char *text)
{
   struct json_walk list;
   rjson_span_t mappings, entry, value;

   if (!json_read(text, strlen(text), &mappings))
   {
      logger_info("converting legacy keyboard mappings");
      load_old(keyboard, mode, text);
      return;
   }

   json_walk_start(&list, &mappings);
   while (json_walk_next(&list, NULL, &entry))
   {
      int event = EVENT_NoType;

      if (json_find(&entry, "event", &value))
      {
         int key;

         /* NoType would only block the key */
         if ((event = event_from_name(&value)) == EVENT_NoType)
            continue;
         if (json_find(&entry, "key", &value))
         {
            key = key_from_name(&value);
            add(keyboard, event, mode, key, json_find(&entry, "mod", &value) ?
                  modifiers_read(&value) : KBDM_NONE);
            continue;
         }
      }
      logger_error("ignoring bad keyboard mapping");
   }
}

static void save(keyboard_input_t *keyboard, int mode, const char *setting)
{
   int i;
   struct json_writer out;
   json_buffer_t buffer;
   const input_map_t *map = &keyboard->map;
   const int last         = input_map_start(map, mode + 1);

   memset(&buffer, 0, sizeof(buffer));
   if (!json_write_start(&out, json_buffer_write, &buffer, 2))
      return;

   json_write_open(&out, '[');
   for (i = input_map_start(map, mode); i < last; i++)
   {
      const char *name;
      const input_mapping_t *mapping = map->list + i;

      if (mapping->event == EVENT_NoType)
         continue;
      json_write_open(&out, '{');
      name = event_name(mapping->event);
      json_write_name(&out, "event", 5);
      json_write_string(&out, name, strlen(name));
      name = key_name(INPUT_KEY(mapping->id));
      json_write_name(&out, "key", 3);
      json_write_string(&out, name, strlen(name));
      if (mapping->modifiers)
      {
         json_write_name(&out, "mod", 3);
         modifiers_write(&out, mapping->modifiers);
      }
      json_write_close(&out, '}');
   }
   json_write_close(&out, ']');

   if (json_write_finish(&out) && buffer.text)
      settings_set(keyboard->settings, setting, buffer.text);
   free(buffer.text);
}

void keyboard_save(keyboard_input_t *keyboard)
{
   int i;

   settings_set_int(keyboard->settings, "event_ver", EVENT_LIST_VERSION);
   for (i = 0; i < ARRAY_LENGTH(saved); i++)
      save(keyboard, saved[i].mode, saved[i].setting);
   keyboard_enable_controllers(keyboard);
}

void keyboard_init(keyboard_input_t *keyboard, const input_host_t *host, settings_t *settings,
      bool is_qwertz)
{
   int i;
   /* Otherwise the numbers mean something else */
   const bool is_current = settings_get_int(settings, "event_ver") == EVENT_LIST_VERSION;

   memset(keyboard, 0, sizeof(*keyboard));
   keyboard->host          = host;
   keyboard->settings      = settings;
   keyboard->is_qwertz     = is_qwertz;
   keyboard->use_modifiers = settings_get_bool(settings, "modcombo");

   if (is_current)
      for (i = 0; i < ARRAY_LENGTH(saved); i++)
         load(keyboard, saved[i].mode, settings_get(settings, saved[i].setting));

   set_defaults(keyboard, EVENT_NoType, EVENT_MODE_EMULATION, is_current);
   set_defaults(keyboard, EVENT_NoType, EVENT_MODE_MENU, is_current);
   /* These aren't saved. */
   set_defaults(keyboard, EVENT_NoType, EVENT_MODE_EDIT, false);
   set_defaults(keyboard, EVENT_NoType, EVENT_MODE_PROMPT, false);
}

void keyboard_free(keyboard_input_t *keyboard)
{
   input_map_free(&keyboard->map);
}

/* ---------------------------------------------------------------------- */
/* Input                                                                  */
/* ---------------------------------------------------------------------- */

#if defined(BSPF_MACOS) || defined(MACOS_KEYS)
#define is_alt(modifiers) ((modifiers) & KBDM_GUI)
#else
#define is_alt(modifiers) ((modifiers) & KBDM_ALT)
#endif

void keyboard_event(keyboard_input_t *keyboard, int key, int modifiers, bool is_pressed,
      bool is_repeated)
{
   int event;
   const input_host_t *host     = keyboard->host;
   const enum event_state state = host->state(host->data);

#ifdef BSPF_UNIX
   if (keyboard->alt_tab_count > 1 && key == KBDK_TAB)
   {
      keyboard->alt_tab_count = 0;
      return;
   }
   if (key == KBDK_TAB && is_pressed && is_alt(modifiers))
   {
      keyboard->alt_tab_count = 1;
      return;
   }
#endif

   event = keyboard_find_event(keyboard, EVENT_MODE_EMULATION, key, modifiers);

   /* A CompuMate has a keyboard of its own */
   if ((state == EVENT_STATE_EMULATION || state == EVENT_STATE_PAUSE) &&
         host->console(host->data)->controllers[0]->type == CONTROLLER_COMPUMATE)
   {
      const int typed = keyboard_find_event(keyboard, EVENT_MODE_COMPUMATE, key, modifiers);

      if (event != EVENT_ExitMode && !is_alt(modifiers) && typed != EVENT_NoType)
      {
         host->event(host->data, typed, is_pressed, is_repeated);
         return;
      }
   }

   if (!is_pressed && host->change_state(host->data, event))
      return;

   if (state != EVENT_STATE_EMULATION && state != EVENT_STATE_PAUSE &&
         state != EVENT_STATE_PLAYBACK)
   {
      if (host->has_dialog(host->data))
         host->dialog_key(host->data, key, modifiers, is_pressed, is_repeated);
      /* The dialog may have changed this */
      event = keyboard_find_event(keyboard, EVENT_MODE_MENU, key, modifiers);
   }
   host->event(host->data, event, is_pressed, is_repeated);
}

void keyboard_toggle_modifiers(keyboard_input_t *keyboard, bool change)
{
   bool use = settings_get_bool(keyboard->settings, "modcombo");

   if (change)
   {
      use                     = !use;
      keyboard->use_modifiers = use;
      settings_set(keyboard->settings, "modcombo", use ? "1" : "0");
   }
   keyboard->host->message(keyboard->host->data,
         use ? "Modifier key combos enabled" : "Modifier key combos disabled");
}

/* ---------------------------------------------------------------------- */
/* Text                                                                   */
/* ---------------------------------------------------------------------- */

static void describe(const keyboard_input_t *keyboard, const input_mapping_t *mapping,
      char *text, size_t size)
{
   static const struct
   {
      const char *name;
      int left;
      int right;
   } sides[4] = {
      { "Ctrl",    KBDM_LCTRL,  KBDM_RCTRL },
#if defined(BSPF_MACOS) || defined(MACOS_KEYS)
      { "Option",  KBDM_LALT,   KBDM_RALT },
      { "Cmd",     KBDM_LGUI,   KBDM_RGUI },
#else
      { "Windows", KBDM_LGUI,   KBDM_RGUI },
      { "Alt",     KBDM_LALT,   KBDM_RALT },
#endif
      { "Shift",   KBDM_LSHIFT, KBDM_RSHIFT }
   };
   int i;
   const char *name;
   bool is_first = true;

   for (i = 0; i < 4; i++)
   {
      const bool left  = (mapping->modifiers & sides[i].left) != 0;
      const bool right = (mapping->modifiers & sides[i].right) != 0;

      if (!left && !right)
         continue;
      if (!is_first)
         strlcat(text, "-", size);
      if (!left || !right)
         strlcat(text, left ? "Left " : "Right ", size);
      strlcat(text, sides[i].name, size);
      is_first = false;
   }
   if (!is_first)
      strlcat(text, "+", size);
   if ((name = keyboard->host->key_name(INPUT_KEY(mapping->id))))
      strlcat(text, name, size);
}

void keyboard_describe(const keyboard_input_t *keyboard, int event, int mode, char *text,
      size_t size)
{
   int i, last;
   const input_map_t *map = &keyboard->map;

   mode    = event_get_mode(event, mode);
   last    = input_map_start(map, mode + 1);
   text[0] = '\0';
   for (i = input_map_start(map, mode); i < last; i++)
      if (map->list[i].event == event)
      {
         if (text[0])
            strlcat(text, ", ", size);
         describe(keyboard, map->list + i, text, size);
      }
}
