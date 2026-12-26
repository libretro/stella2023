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
#include <string.h>

#include <string/stdstring.h>

#include "event_handler.h"
#include "input_tuning.h"
#include "ntsc_filter.h"

#define ARRAY_LENGTH(a) ((int)(sizeof(a) / sizeof((a)[0])))

/* Who does it */
enum adjustment_kind
{
   OF_HOST,
   OF_CONSOLE,
   OF_OBJECT,           /* of the TIA; 'value' is its bit, or 0 for all */
   OF_COLLISION,
   OF_TUNING,
   OF_INPUT,
   OF_STATES
};

static const struct
{
   void (*change)(console_t *console, int direction);
   uint8_t repeats;
   uint8_t kind;
   uint8_t value;
} adjustments[ADJUST_COUNT] = {
#define ADJUSTMENT(name, repeats, kind, value, change) { change, repeats, kind, value },
#include "adjustment_list.h"
#undef ADJUSTMENT
};

/* Those that the hotkeys for any setting go through */
static const struct
{
   enum adjustment first;
   enum adjustment last;
   const char *message;
} groups[] = {
   { ADJUST_VOLUME,           ADJUST_BEZEL,       "Audio & Video settings" },
   { ADJUST_DIGITAL_DEADZONE, ADJUST_MOUSE_RANGE, "Input Devices & Ports settings" },
   { ADJUST_DEVELOPER,        ADJUST_JITTER_REC,  "Debug settings" }
};

#define REPEATS 1          /* as long as it is held */
#define DIRECT  2          /* 'select' isn't in one of these groups */

static const struct
{
   uint16_t event;
   uint8_t what;
   int8_t direction;
   uint8_t select;         /* what these hotkeys adjust from then on */
   uint8_t flags;
} hotkeys[] = {
   { EVENT_VolumeDecrease,            ADJUST_VOLUME,                    -1, ADJUST_VOLUME,                REPEATS },
   { EVENT_VolumeIncrease,            ADJUST_VOLUME,                     1, ADJUST_VOLUME,                REPEATS },
   { EVENT_SoundToggle,               ADJUST_MUTE,                       1, ADJUST_VOLUME,                0 },
   { EVENT_VidmodeDecrease,           ADJUST_ZOOM,                      -1, ADJUST_ZOOM,                  REPEATS },
   { EVENT_VidmodeIncrease,           ADJUST_ZOOM,                       1, ADJUST_ZOOM,                  REPEATS },
   { EVENT_ToggleFullScreen,          ADJUST_FULLSCREEN,                 1, ADJUST_FULLSCREEN,            0 },
   { EVENT_ToggleAdaptRefresh,        ADJUST_ADAPT_REFRESH,              1, ADJUST_ADAPT_REFRESH,         0 },
   { EVENT_OverscanDecrease,          ADJUST_OVERSCAN,                  -1, ADJUST_OVERSCAN,              REPEATS },
   { EVENT_OverscanIncrease,          ADJUST_OVERSCAN,                   1, ADJUST_OVERSCAN,              REPEATS },
   { EVENT_FormatDecrease,            ADJUST_TVFORMAT,                  -1, ADJUST_TVFORMAT,              0 },
   { EVENT_FormatIncrease,            ADJUST_TVFORMAT,                   1, ADJUST_TVFORMAT,              0 },
   { EVENT_VCenterDecrease,           ADJUST_VCENTER,                   -1, ADJUST_VCENTER,               REPEATS },
   { EVENT_VCenterIncrease,           ADJUST_VCENTER,                    1, ADJUST_VCENTER,               REPEATS },
   { EVENT_VSizeAdjustDecrease,       ADJUST_VSIZE,                     -1, ADJUST_VSIZE,                 REPEATS },
   { EVENT_VSizeAdjustIncrease,       ADJUST_VSIZE,                      1, ADJUST_VSIZE,                 REPEATS },
   { EVENT_ToggleCorrectAspectRatio,  ADJUST_ASPECT_RATIO,               1, ADJUST_ASPECT_RATIO,          0 },
   { EVENT_PaletteDecrease,           ADJUST_PALETTE,                   -1, ADJUST_PALETTE,               0 },
   { EVENT_PaletteIncrease,           ADJUST_PALETTE,                    1, ADJUST_PALETTE,               0 },
   { EVENT_PreviousVideoMode,         ADJUST_NTSC_PRESET,               -1, ADJUST_NTSC_PRESET,           0 },
   { EVENT_NextVideoMode,             ADJUST_NTSC_PRESET,                1, ADJUST_NTSC_PRESET,           0 },
   { EVENT_VidmodeStd,                ADJUST_NTSC_SELECT,                0, ADJUST_NTSC_PRESET,           0 },
   { EVENT_VidmodeRGB,                ADJUST_NTSC_SELECT,                1, ADJUST_NTSC_PRESET,           0 },
   { EVENT_VidmodeSVideo,             ADJUST_NTSC_SELECT,                2, ADJUST_NTSC_PRESET,           0 },
   { EVENT_VidModeComposite,          ADJUST_NTSC_SELECT,                3, ADJUST_NTSC_PRESET,           0 },
   { EVENT_VidModeBad,                ADJUST_NTSC_SELECT,                4, ADJUST_NTSC_PRESET,           0 },
   { EVENT_VidModeCustom,             ADJUST_NTSC_SELECT,                5, ADJUST_NTSC_PRESET,           0 },
   { EVENT_PhosphorDecrease,          ADJUST_PHOSPHOR,                  -1, ADJUST_PHOSPHOR,              REPEATS },
   { EVENT_PhosphorIncrease,          ADJUST_PHOSPHOR,                   1, ADJUST_PHOSPHOR,              REPEATS },
   { EVENT_TogglePhosphor,            ADJUST_PHOSPHOR_TOGGLE,            1, ADJUST_PHOSPHOR,              0 },
   { EVENT_PhosphorModeDecrease,      ADJUST_PHOSPHOR_MODE,             -1, ADJUST_PHOSPHOR_MODE,         0 },
   { EVENT_PhosphorModeIncrease,      ADJUST_PHOSPHOR_MODE,              1, ADJUST_PHOSPHOR_MODE,         0 },
   { EVENT_ScanlinesDecrease,         ADJUST_SCANLINES,                 -1, ADJUST_SCANLINES,             REPEATS },
   { EVENT_ScanlinesIncrease,         ADJUST_SCANLINES,                  1, ADJUST_SCANLINES,             REPEATS },
   { EVENT_PreviousScanlineMask,      ADJUST_SCANLINE_MASK,             -1, ADJUST_SCANLINE_MASK,         0 },
   { EVENT_NextScanlineMask,          ADJUST_SCANLINE_MASK,              1, ADJUST_SCANLINE_MASK,         0 },
   { EVENT_ToggleInter,               ADJUST_INTERPOLATION,              1, ADJUST_INTERPOLATION,         0 },
   { EVENT_PreviousPaletteAttribute,  ADJUST_PALETTE_ATTRIBUTE_SELECT,  -1, ADJUST_PALETTE_ATTRIBUTE,     REPEATS | DIRECT },
   { EVENT_NextPaletteAttribute,      ADJUST_PALETTE_ATTRIBUTE_SELECT,   1, ADJUST_PALETTE_ATTRIBUTE,     REPEATS | DIRECT },
   { EVENT_PaletteAttributeDecrease,  ADJUST_PALETTE_ATTRIBUTE,         -1, ADJUST_PALETTE_ATTRIBUTE,     REPEATS | DIRECT },
   { EVENT_PaletteAttributeIncrease,  ADJUST_PALETTE_ATTRIBUTE,          1, ADJUST_PALETTE_ATTRIBUTE,     REPEATS | DIRECT },
   { EVENT_PreviousAttribute,         ADJUST_NTSC_ATTRIBUTE_SELECT,     -1, ADJUST_NTSC_ATTRIBUTE,        REPEATS | DIRECT },
   { EVENT_NextAttribute,             ADJUST_NTSC_ATTRIBUTE_SELECT,      1, ADJUST_NTSC_ATTRIBUTE,        REPEATS | DIRECT },
   { EVENT_DecreaseAttribute,         ADJUST_NTSC_ATTRIBUTE,            -1, ADJUST_NTSC_ATTRIBUTE,        REPEATS | DIRECT },
   { EVENT_IncreaseAttribute,         ADJUST_NTSC_ATTRIBUTE,             1, ADJUST_NTSC_ATTRIBUTE,        REPEATS | DIRECT },
   { EVENT_ToggleFrameStats,          ADJUST_STATS,                      1, ADJUST_STATS,                 0 },
   { EVENT_ToggleP0Collision,         ADJUST_P0_CX,                      1, ADJUST_P0_CX,                 0 },
   { EVENT_ToggleP0Bit,               ADJUST_P0_ENAM,                    1, ADJUST_P0_ENAM,               0 },
   { EVENT_ToggleP1Collision,         ADJUST_P1_CX,                      1, ADJUST_P1_CX,                 0 },
   { EVENT_ToggleP1Bit,               ADJUST_P1_ENAM,                    1, ADJUST_P1_ENAM,               0 },
   { EVENT_ToggleM0Collision,         ADJUST_M0_CX,                      1, ADJUST_M0_CX,                 0 },
   { EVENT_ToggleM0Bit,               ADJUST_M0_ENAM,                    1, ADJUST_M0_ENAM,               0 },
   { EVENT_ToggleM1Collision,         ADJUST_M1_CX,                      1, ADJUST_M1_CX,                 0 },
   { EVENT_ToggleM1Bit,               ADJUST_M1_ENAM,                    1, ADJUST_M1_ENAM,               0 },
   { EVENT_ToggleBLCollision,         ADJUST_BL_CX,                      1, ADJUST_BL_CX,                 0 },
   { EVENT_ToggleBLBit,               ADJUST_BL_ENAM,                    1, ADJUST_BL_ENAM,               0 },
   { EVENT_TogglePFCollision,         ADJUST_PF_CX,                      1, ADJUST_PF_CX,                 0 },
   { EVENT_TogglePFBit,               ADJUST_PF_ENAM,                    1, ADJUST_PF_ENAM,               0 },
   { EVENT_ToggleCollisions,          ADJUST_ALL_CX,                     1, ADJUST_ALL_CX,                0 },
   { EVENT_ToggleBits,                ADJUST_ALL_ENAM,                   1, ADJUST_ALL_ENAM,              0 },
   { EVENT_ToggleFixedColors,         ADJUST_FIXED_COL,                  1, ADJUST_FIXED_COL,             0 },
   { EVENT_ToggleColorLoss,           ADJUST_COLOR_LOSS,                 1, ADJUST_COLOR_LOSS,            0 },
   { EVENT_ToggleDeveloperSet,        ADJUST_DEVELOPER,                  1, ADJUST_DEVELOPER,             0 },
   { EVENT_ToggleJitter,              ADJUST_JITTER_TOGGLE,              1, ADJUST_JITTER_SENSE,          0 },
   { EVENT_JitterSenseDecrease,       ADJUST_JITTER_SENSE,              -1, ADJUST_JITTER_SENSE,          REPEATS },
   { EVENT_JitterSenseIncrease,       ADJUST_JITTER_SENSE,               1, ADJUST_JITTER_SENSE,          REPEATS },
   { EVENT_JitterRecDecrease,         ADJUST_JITTER_REC,                -1, ADJUST_JITTER_REC,            REPEATS },
   { EVENT_JitterRecIncrease,         ADJUST_JITTER_REC,                 1, ADJUST_JITTER_REC,            REPEATS },
   { EVENT_DecreaseDeadzone,          ADJUST_DIGITAL_DEADZONE,          -1, ADJUST_DIGITAL_DEADZONE,      REPEATS },
   { EVENT_IncreaseDeadzone,          ADJUST_DIGITAL_DEADZONE,           1, ADJUST_DIGITAL_DEADZONE,      REPEATS },
   { EVENT_DecAnalogDeadzone,         ADJUST_ANALOG_DEADZONE,           -1, ADJUST_ANALOG_DEADZONE,       REPEATS },
   { EVENT_IncAnalogDeadzone,         ADJUST_ANALOG_DEADZONE,            1, ADJUST_ANALOG_DEADZONE,       REPEATS },
   { EVENT_DecAnalogSense,            ADJUST_ANALOG_SENSITIVITY,        -1, ADJUST_ANALOG_SENSITIVITY,    REPEATS },
   { EVENT_IncAnalogSense,            ADJUST_ANALOG_SENSITIVITY,         1, ADJUST_ANALOG_SENSITIVITY,    REPEATS },
   { EVENT_DecAnalogLinear,           ADJUST_ANALOG_LINEARITY,          -1, ADJUST_ANALOG_LINEARITY,      REPEATS },
   { EVENT_IncAnalogLinear,           ADJUST_ANALOG_LINEARITY,           1, ADJUST_ANALOG_LINEARITY,      REPEATS },
   { EVENT_DecDejtterAveraging,       ADJUST_DEJITTER_AVERAGING,        -1, ADJUST_DEJITTER_AVERAGING,    REPEATS },
   { EVENT_IncDejtterAveraging,       ADJUST_DEJITTER_AVERAGING,         1, ADJUST_DEJITTER_AVERAGING,    REPEATS },
   { EVENT_DecDejtterReaction,        ADJUST_DEJITTER_REACTION,         -1, ADJUST_DEJITTER_REACTION,     REPEATS },
   { EVENT_IncDejtterReaction,        ADJUST_DEJITTER_REACTION,          1, ADJUST_DEJITTER_REACTION,     REPEATS },
   { EVENT_DecDigitalSense,           ADJUST_DIGITAL_SENSITIVITY,       -1, ADJUST_DIGITAL_SENSITIVITY,   REPEATS },
   { EVENT_IncDigitalSense,           ADJUST_DIGITAL_SENSITIVITY,        1, ADJUST_DIGITAL_SENSITIVITY,   REPEATS },
   { EVENT_ToggleAutoFire,            ADJUST_AUTO_FIRE_TOGGLE,           1, ADJUST_AUTO_FIRE,             0 },
   { EVENT_DecreaseAutoFire,          ADJUST_AUTO_FIRE,                 -1, ADJUST_AUTO_FIRE,             REPEATS },
   { EVENT_IncreaseAutoFire,          ADJUST_AUTO_FIRE,                  1, ADJUST_AUTO_FIRE,             REPEATS },
   { EVENT_ToggleFourDirections,      ADJUST_FOUR_DIRECTIONS,            1, ADJUST_FOUR_DIRECTIONS,       0 },
   { EVENT_ToggleKeyCombos,           ADJUST_MOD_KEY_COMBOS,             1, ADJUST_MOD_KEY_COMBOS,        0 },
   { EVENT_ToggleSAPortOrder,         ADJUST_SA_PORT_ORDER,              1, ADJUST_SA_PORT_ORDER,         0 },
   { EVENT_PrevMouseAsController,     ADJUST_USE_MOUSE,                 -1, ADJUST_USE_MOUSE,             0 },
   { EVENT_NextMouseAsController,     ADJUST_USE_MOUSE,                  1, ADJUST_USE_MOUSE,             0 },
   { EVENT_DecMousePaddleSense,       ADJUST_PADDLE_SENSITIVITY,        -1, ADJUST_PADDLE_SENSITIVITY,    REPEATS },
   { EVENT_IncMousePaddleSense,       ADJUST_PADDLE_SENSITIVITY,         1, ADJUST_PADDLE_SENSITIVITY,    REPEATS },
   { EVENT_DecMouseTrackballSense,    ADJUST_TRACKBALL_SENSITIVITY,     -1, ADJUST_TRACKBALL_SENSITIVITY, REPEATS },
   { EVENT_IncMouseTrackballSense,    ADJUST_TRACKBALL_SENSITIVITY,      1, ADJUST_TRACKBALL_SENSITIVITY, REPEATS },
   { EVENT_DecreaseDrivingSense,      ADJUST_DRIVING_SENSITIVITY,       -1, ADJUST_DRIVING_SENSITIVITY,   REPEATS },
   { EVENT_IncreaseDrivingSense,      ADJUST_DRIVING_SENSITIVITY,        1, ADJUST_DRIVING_SENSITIVITY,   REPEATS },
   { EVENT_PreviousCursorVisbility,   ADJUST_MOUSE_CURSOR,              -1, ADJUST_MOUSE_CURSOR,          0 },
   { EVENT_NextCursorVisbility,       ADJUST_MOUSE_CURSOR,               1, ADJUST_MOUSE_CURSOR,          0 },
   { EVENT_ToggleGrabMouse,           ADJUST_GRAB_MOUSE,                 1, ADJUST_GRAB_MOUSE,            0 },
   { EVENT_PreviousLeftPort,          ADJUST_LEFT_PORT,                 -1, ADJUST_LEFT_PORT,             0 },
   { EVENT_NextLeftPort,              ADJUST_LEFT_PORT,                  1, ADJUST_LEFT_PORT,             0 },
   { EVENT_PreviousRightPort,         ADJUST_RIGHT_PORT,                -1, ADJUST_RIGHT_PORT,            0 },
   { EVENT_NextRightPort,             ADJUST_RIGHT_PORT,                 1, ADJUST_RIGHT_PORT,            0 },
   { EVENT_ToggleSwapPorts,           ADJUST_SWAP_PORTS,                 1, ADJUST_SWAP_PORTS,            0 },
   { EVENT_ToggleSwapPaddles,         ADJUST_SWAP_PADDLES,               1, ADJUST_SWAP_PADDLES,          0 },
   { EVENT_DecreasePaddleCenterX,     ADJUST_PADDLE_CENTER_X,           -1, ADJUST_PADDLE_CENTER_X,       REPEATS },
   { EVENT_IncreasePaddleCenterX,     ADJUST_PADDLE_CENTER_X,            1, ADJUST_PADDLE_CENTER_X,       REPEATS },
   { EVENT_DecreasePaddleCenterY,     ADJUST_PADDLE_CENTER_Y,           -1, ADJUST_PADDLE_CENTER_Y,       REPEATS },
   { EVENT_IncreasePaddleCenterY,     ADJUST_PADDLE_CENTER_Y,            1, ADJUST_PADDLE_CENTER_Y,       REPEATS },
   { EVENT_PreviousMouseControl,      ADJUST_MOUSE_CONTROL,             -1, ADJUST_MOUSE_CONTROL,         0 },
   { EVENT_NextMouseControl,          ADJUST_MOUSE_CONTROL,              1, ADJUST_MOUSE_CONTROL,         0 },
   { EVENT_SaveState,                 ADJUST_STATE_SAVE,                -1, ADJUST_STATE,                 DIRECT },
   { EVENT_SaveAllStates,             ADJUST_STATE_SAVE_ALL,             1, ADJUST_STATE,                 DIRECT },
   { EVENT_PreviousState,             ADJUST_STATE,                     -1, ADJUST_STATE,                 REPEATS | DIRECT },
   { EVENT_NextState,                 ADJUST_STATE,                      1, ADJUST_STATE,                 REPEATS | DIRECT },
   { EVENT_ToggleAutoSlot,            ADJUST_STATE_AUTO_SLOT,            1, ADJUST_STATE,                 DIRECT },
   { EVENT_LoadState,                 ADJUST_STATE_LOAD,                -1, ADJUST_STATE,                 DIRECT },
   { EVENT_LoadAllStates,             ADJUST_STATE_LOAD_ALL,             1, ADJUST_STATE,                 DIRECT },
   { EVENT_DecreaseSpeed,             ADJUST_CHANGE_SPEED,              -1, ADJUST_CHANGE_SPEED,          REPEATS | DIRECT },
   { EVENT_IncreaseSpeed,             ADJUST_CHANGE_SPEED,               1, ADJUST_CHANGE_SPEED,          REPEATS | DIRECT },
   { EVENT_ToggleTurbo,               ADJUST_TURBO,                      1, ADJUST_CHANGE_SPEED,          DIRECT },
   { EVENT_ToggleBezel,               ADJUST_BEZEL,                      1, ADJUST_BEZEL,                 0 },
   { EVENT_DecreaseMouseAxesRange,    ADJUST_MOUSE_RANGE,               -1, ADJUST_MOUSE_RANGE,           REPEATS },
   { EVENT_IncreaseMouseAxesRange,    ADJUST_MOUSE_RANGE,                1, ADJUST_MOUSE_RANGE,           REPEATS },
};

void event_handler_init_hotkeys(event_handler_t *handler)
{
   int i;

   handler->adjustment = ADJUST_VOLUME;
   handler->direct     = ADJUST_NONE;
   for (i = 0; i < ARRAY_LENGTH(hotkeys); i++)
      handler->hotkeys[hotkeys[i].event] = (uint8_t)(i + 1);
}

/* ---------------------------------------------------------------------- */
/* Doing it                                                               */
/* ---------------------------------------------------------------------- */

#define say(handler, text) (handler)->host.input.message(handler, text)

static int wrap(int value, int count)
{
   return value < 0 ? count - 1 : value >= count ? 0 : value;
}

static void change_all_directions(event_handler_t *handler, int direction)
{
   bool allow = settings_get_bool(handler->settings, "joyallow4");

   if (direction)
   {
      allow                         = !allow;
      handler->allow_all_directions = allow;
      settings_set(handler->settings, "joyallow4", allow ? "1" : "0");
   }
   say(handler, allow ? "Allow all 4 joystick directions enabled" :
         "Allow all 4 joystick directions disabled");
}

static void change_adaptor_order(event_handler_t *handler, int direction)
{
   bool is_left_first = !strcmp(settings_get(handler->settings, "saport"), "lr");

   if (direction)
   {
      is_left_first = !is_left_first;
      joysticks_order_adaptors(&handler->joysticks, is_left_first ? "lr" : "rl");
   }
   say(handler, is_left_first ? "Stelladaptor ports left/right" : "Stelladaptor ports right/left");
}

static void change_use_mouse(event_handler_t *handler, int direction)
{
   static const struct
   {
      const char *name;
      const char *message;
   } modes[] = {
      { "always", "Mouse controls all devices" },
      { "analog", "Mouse controls analog devices" },
      { "never",  "Mouse controls no devices" }
   };
   int i;
   const char *name = settings_get(handler->settings, "usemouse");

   for (i = ARRAY_LENGTH(modes) - 1; i > 0; i--)
      if (!strcmp(name, modes[i].name))
         break;
   i = wrap(i + direction, ARRAY_LENGTH(modes));
   settings_set(handler->settings, "usemouse", modes[i].name);
   event_handler_use_mouse(handler, modes[i].name);
   handler->host.request(handler, REQUEST_UPDATE_CURSOR, 0);
   say(handler, modes[i].message);
}

static void change_cursor(event_handler_t *handler, int direction)
{
   char text[80];
   const int cursor = wrap(settings_get_int(handler->settings, "cursor") + direction, 4);

   settings_set_int(handler->settings, "cursor", cursor);
   handler->host.request(handler, REQUEST_UPDATE_CURSOR, 0);
   sprintf(text, "Mouse cursor visibility: %cUI, %cEmulation", cursor & 2 ? '+' : '-',
         cursor & 1 ? '+' : '-');
   say(handler, text);
}

/* It always tells the player how it is then. */
static void adjust(event_handler_t *handler, enum adjustment what, int direction)
{
   console_t *console = handler->host.input.console(handler);

   switch (adjustments[what].kind)
   {
      case OF_HOST:
         handler->host.adjust(handler, what, direction);
         return;

      case OF_TUNING:
         input_tune(&handler->host.input, handler->settings,
               (enum input_tuning)adjustments[what].value, direction);
         return;

      case OF_CONSOLE:
         if (console)
            adjustments[what].change(console, direction);
         return;

      case OF_OBJECT:
         if (console)
            console_change_object(console, adjustments[what].value, direction);
         return;

      case OF_COLLISION:
         if (console)
            console_change_collision(console, adjustments[what].value, direction);
         return;
   }

   switch (what)
   {
      case ADJUST_FOUR_DIRECTIONS:
         change_all_directions(handler, direction);
         break;
      case ADJUST_MOD_KEY_COMBOS:
         keyboard_toggle_modifiers(&handler->keyboard, direction != 0);
         break;
      case ADJUST_SA_PORT_ORDER:
         change_adaptor_order(handler, direction);
         break;
      case ADJUST_USE_MOUSE:
         change_use_mouse(handler, direction);
         break;
      case ADJUST_MOUSE_CURSOR:
         change_cursor(handler, direction);
         break;
      case ADJUST_MOUSE_CONTROL:
         say(handler, handler->mouse.count ? mouse_control_change(&handler->mouse, direction) :
               "Mouse input is disabled");
         break;
      case ADJUST_STATE:
         state_manager_change_slot(handler->states, direction);
         break;
      case ADJUST_STATE_SAVE:
         state_manager_save(handler->states, console, -1);
         break;
      case ADJUST_STATE_SAVE_ALL:
         state_manager_save_all(handler->states, console);
         break;
      case ADJUST_STATE_LOAD:
         state_manager_load(handler->states, console, -1);
         break;
      case ADJUST_STATE_LOAD_ALL:
         state_manager_load_all(handler->states, console);
         break;
      case ADJUST_STATE_AUTO_SLOT:
         state_manager_toggle_auto_slot(handler->states);
         break;
      default:
         break;
   }
}

/* ---------------------------------------------------------------------- */
/* Going through them                                                     */
/* ---------------------------------------------------------------------- */

static bool is_joystick(controller_t *controller)
{
   switch (controller->type)
   {
      case CONTROLLER_JOYSTICK:
      case CONTROLLER_BOOSTER_GRIP:
      case CONTROLLER_GENESIS:
      case CONTROLLER_JOY_2B_PLUS:
         return true;
      case CONTROLLER_QUAD_TARI:
         return is_joystick(controller_attached(controller, 0)) ||
            is_joystick(controller_attached(controller, 1));
      default:
         return false;
   }
}

static bool is_paddle(controller_t *controller)
{
   switch (controller->type)
   {
      case CONTROLLER_PADDLES:
      case CONTROLLER_PADDLES_IAXDR:
      case CONTROLLER_PADDLES_IAXIS:
         return true;
      case CONTROLLER_QUAD_TARI:
         return is_paddle(controller_attached(controller, 0)) ||
            is_paddle(controller_attached(controller, 1));
      default:
         return false;
   }
}

static bool is_analog(controller_t *controller)
{
   if (controller->type == CONTROLLER_QUAD_TARI)
      controller = controller_attached(controller, 0);
   return controller->ops->is_analog;
}

static bool is_trackball(const controller_t *controller)
{
   return controller->type == CONTROLLER_AMIGA_MOUSE ||
      controller->type == CONTROLLER_ATARI_MOUSE || controller->type == CONTROLLER_TRAK_BALL;
}

/* Whether the player would see any difference right now */
static bool makes_sense(event_handler_t *handler, const console_t *console, enum adjustment what)
{
   const settings_t *settings = handler->settings;
   const event_host_t *host   = &handler->host;
   controller_t *left         = console->controllers[0];
   controller_t *right        = console->controllers[1];
   const char *use_mouse      = settings_get(settings, "usemouse");
   const bool has_mouse       = string_is_equal_noncase(use_mouse, "always") ||
      (string_is_equal_noncase(use_mouse, "analog") && (is_analog(left) || is_analog(right)));

   if (what >= ADJUST_PALETTE_PHASE && what <= ADJUST_PALETTE_BLUE_SHIFT)
      return !strcmp(settings_get(settings, "palette"), "custom");
   if (what >= ADJUST_NTSC_SHARPNESS && what <= ADJUST_NTSC_BLEEDING)
      return settings_get_int(settings, "tv.filter") == NTSC_PRESET_CUSTOM;

   switch (what)
   {
      case ADJUST_ZOOM:
         return !host->ask(handler, ASK_IS_FULLSCREEN);
      case ADJUST_OVERSCAN:
      case ADJUST_FS_ASPECT:
         return host->ask(handler, ASK_IS_FULLSCREEN);
      case ADJUST_ADAPT_REFRESH:
#ifdef BSPF_MACOS
         return false;
#else
         return host->ask(handler, ASK_IS_FULLSCREEN);
#endif
      case ADJUST_ASPECT_RATIO:
         return !settings_get_bool(settings, "tia.fs_stretch") ||
            !host->ask(handler, ASK_IS_FULLSCREEN);
      case ADJUST_SCANLINE_MASK:
         return settings_get_int(settings, "tv.scanlines") > 0;
      case ADJUST_INTERPOLATION:
         return strcmp(settings_get(settings, "video"), "software") != 0;
      case ADJUST_BEZEL:
         return settings_get_bool(settings, "bezel.windowed") ||
            host->ask(handler, ASK_IS_FULLSCREEN);

      case ADJUST_GRAB_MOUSE:
         return host->ask(handler, ASK_CAN_GRAB_MOUSE);
      case ADJUST_DIGITAL_DEADZONE:
      case ADJUST_FOUR_DIRECTIONS:
         return is_joystick(left) || is_joystick(right);
      case ADJUST_PADDLE_SENSITIVITY:
      case ADJUST_MOUSE_RANGE:
         if (!has_mouse)
            return false;
         return is_paddle(left) || is_paddle(right);
      case ADJUST_ANALOG_DEADZONE:
      case ADJUST_ANALOG_SENSITIVITY:
      case ADJUST_ANALOG_LINEARITY:
      case ADJUST_DEJITTER_AVERAGING:
      case ADJUST_DEJITTER_REACTION:
      case ADJUST_DIGITAL_SENSITIVITY:
      case ADJUST_SWAP_PADDLES:
      case ADJUST_PADDLE_CENTER_X:
      case ADJUST_PADDLE_CENTER_Y:
         return is_paddle(left) || is_paddle(right);
      case ADJUST_TRACKBALL_SENSITIVITY:
         return has_mouse && (is_trackball(left) || is_trackball(right));
      case ADJUST_DRIVING_SENSITIVITY:
         return left->type == CONTROLLER_DRIVING || right->type == CONTROLLER_DRIVING;
      case ADJUST_MOUSE_CONTROL:
         return has_mouse && handler->mouse.is_used;
      case ADJUST_SA_PORT_ORDER:
         return joysticks_count_adaptors(&handler->joysticks) > 0;

      case ADJUST_COLOR_LOSS:
         return console->machine->system.timing == CONSOLE_PAL;
      default:
         return true;
   }
}

static int find_group(enum adjustment what)
{
   int i;

   for (i = ARRAY_LENGTH(groups) - 1; i > 0; i--)
      if (what >= groups[i].first && what <= groups[i].last)
         break;
   return i;
}

/* The next one in this direction; with 0 the current one, if that makes sense */
static void select_next(event_handler_t *handler, const console_t *console, int direction)
{
   const int group  = find_group(handler->adjustment);
   const int first  = groups[group].first;
   const int count  = groups[group].last - first + 1;
   int index        = (int)handler->adjustment - first;

   for (;;)
   {
      index = wrap(index + direction, count);
      if (makes_sense(handler, console, (enum adjustment)(first + index)))
         break;
      if (!direction)
         direction = 1;
   }
   handler->adjustment = (enum adjustment)(first + index);
}

/* Those for any setting */
static bool general_hotkey(event_handler_t *handler, int event, bool is_pressed, bool is_repeated)
{
   const console_t *console;
   int direction                 = 1;
   const bool was_adjusting      = handler->is_adjusting;
   const enum adjustment direct  = handler->direct;

   if (is_pressed)
   {
      handler->is_adjusting = false;
      handler->direct       = ADJUST_NONE;
   }

   switch (event)
   {
      case EVENT_PreviousSettingGroup:
         direction = -1;
         /* fallthrough */
      case EVENT_NextSettingGroup:
         if (is_pressed && !is_repeated)
         {
            const int group = wrap(find_group(handler->adjustment) + direction,
                  ARRAY_LENGTH(groups));

            say(handler, groups[group].message);
            handler->adjustment = groups[group].first;
         }
         return true;

      case EVENT_PreviousSetting:
         direction = -1;
         /* fallthrough */
      case EVENT_NextSetting:
         /* Only show it */
         if (is_pressed && !is_repeated && (console = handler->host.input.console(handler)))
         {
            select_next(handler, console, was_adjusting ? direction : 0);
            adjust(handler, handler->adjustment, 0);
            handler->is_adjusting = true;
         }
         return true;

      case EVENT_SettingDecrease:
         direction = -1;
         /* fallthrough */
      case EVENT_SettingIncrease:
         if (!is_pressed)
            return true;
         if (direct != ADJUST_NONE)
         {
            handler->direct = direct;
            if (!is_repeated || adjustments[direct].repeats)
               adjust(handler, direct, direction);
         }
         else if (!is_repeated || adjustments[handler->adjustment].repeats)
         {
            /* The first time, only show it */
            adjust(handler, handler->adjustment, was_adjusting ? direction : 0);
            handler->is_adjusting = true;
         }
         return true;
   }
   return false;
}

bool event_handler_hotkey(event_handler_t *handler, int event, bool is_pressed, bool is_repeated)
{
   int i;

   /* Nothing is adjusted any longer once the message is gone, or if anything
      else was pressed. */
   if (!handler->host.ask(handler, ASK_IS_MESSAGE_SHOWN))
   {
      handler->is_adjusting = false;
      handler->direct       = ADJUST_NONE;
   }
   if (general_hotkey(handler, event, is_pressed, is_repeated))
      return true;

   if ((i = handler->hotkeys[event] - 1) < 0)
      return false;
   if (!is_pressed || (is_repeated && !(hotkeys[i].flags & REPEATS)) ||
         (event == EVENT_ToggleGrabMouse && handler->host.ask(handler, ASK_IS_FULLSCREEN)))
      return true;

   adjust(handler, (enum adjustment)hotkeys[i].what, hotkeys[i].direction);
   if (hotkeys[i].flags & DIRECT)
      handler->direct = (enum adjustment)hotkeys[i].select;
   else
   {
      handler->adjustment = (enum adjustment)hotkeys[i].select;
      if (handler->adjustment == ADJUST_ZOOM && handler->host.ask(handler, ASK_IS_FULLSCREEN))
         handler->adjustment = ADJUST_FS_ASPECT;
      handler->is_adjusting = true;
   }
   return true;
}
