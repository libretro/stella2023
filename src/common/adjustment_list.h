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

/* No include guard: this is the list itself. Each user defines

   ADJUSTMENT(name, repeats, kind, value, change)

   first. 'repeats' is for a hotkey that is held; without it, the setting is one
   of few choices, or repeats by itself. */

/* Picture and sound */
ADJUSTMENT(VOLUME,                  1, OF_HOST,     0,                           NULL)
ADJUSTMENT(ZOOM,                    0, OF_HOST,     0,                           NULL)
ADJUSTMENT(FULLSCREEN,              0, OF_HOST,     0,                           NULL)
ADJUSTMENT(FS_ASPECT,               0, OF_HOST,     0,                           NULL)
ADJUSTMENT(ADAPT_REFRESH,           0, OF_HOST,     0,                           NULL)
ADJUSTMENT(OVERSCAN,                1, OF_HOST,     0,                           NULL)
ADJUSTMENT(TVFORMAT,                0, OF_CONSOLE,  0,                           console_change_format)
ADJUSTMENT(VCENTER,                 1, OF_CONSOLE,  0,                           console_change_vcenter)
ADJUSTMENT(ASPECT_RATIO,            0, OF_CONSOLE,  0,                           console_change_aspect_ratio)
ADJUSTMENT(VSIZE,                   1, OF_CONSOLE,  0,                           console_change_vsize)
ADJUSTMENT(PALETTE,                 0, OF_HOST,     0,                           NULL)
ADJUSTMENT(PALETTE_PHASE,           1, OF_HOST,     0,                           NULL)
ADJUSTMENT(PALETTE_RED_SCALE,       1, OF_HOST,     0,                           NULL)
ADJUSTMENT(PALETTE_RED_SHIFT,       1, OF_HOST,     0,                           NULL)
ADJUSTMENT(PALETTE_GREEN_SCALE,     1, OF_HOST,     0,                           NULL)
ADJUSTMENT(PALETTE_GREEN_SHIFT,     1, OF_HOST,     0,                           NULL)
ADJUSTMENT(PALETTE_BLUE_SCALE,      1, OF_HOST,     0,                           NULL)
ADJUSTMENT(PALETTE_BLUE_SHIFT,      1, OF_HOST,     0,                           NULL)
ADJUSTMENT(PALETTE_HUE,             1, OF_HOST,     0,                           NULL)
ADJUSTMENT(PALETTE_SATURATION,      1, OF_HOST,     0,                           NULL)
ADJUSTMENT(PALETTE_CONTRAST,        1, OF_HOST,     0,                           NULL)
ADJUSTMENT(PALETTE_BRIGHTNESS,      1, OF_HOST,     0,                           NULL)
ADJUSTMENT(PALETTE_GAMMA,           1, OF_HOST,     0,                           NULL)
ADJUSTMENT(NTSC_PRESET,             0, OF_HOST,     0,                           NULL)
ADJUSTMENT(NTSC_SHARPNESS,          1, OF_HOST,     0,                           NULL)
ADJUSTMENT(NTSC_RESOLUTION,         1, OF_HOST,     0,                           NULL)
ADJUSTMENT(NTSC_ARTIFACTS,          1, OF_HOST,     0,                           NULL)
ADJUSTMENT(NTSC_FRINGING,           1, OF_HOST,     0,                           NULL)
ADJUSTMENT(NTSC_BLEEDING,           1, OF_HOST,     0,                           NULL)
ADJUSTMENT(PHOSPHOR_MODE,           1, OF_CONSOLE,  0,                           console_change_phosphor_mode)
ADJUSTMENT(PHOSPHOR,                1, OF_CONSOLE,  0,                           console_change_phosphor_blend)
ADJUSTMENT(SCANLINES,               1, OF_HOST,     0,                           NULL)
ADJUSTMENT(SCANLINE_MASK,           0, OF_HOST,     0,                           NULL)
ADJUSTMENT(INTERPOLATION,           0, OF_CONSOLE,  0,                           console_change_interpolation)
ADJUSTMENT(BEZEL,                   0, OF_HOST,     0,                           NULL)

/* Controllers and other input */
ADJUSTMENT(DIGITAL_DEADZONE,        1, OF_TUNING,   INPUT_DIGITAL_DEAD_ZONE,     NULL)
ADJUSTMENT(ANALOG_DEADZONE,         1, OF_TUNING,   INPUT_ANALOG_DEAD_ZONE,      NULL)
ADJUSTMENT(ANALOG_SENSITIVITY,      1, OF_TUNING,   INPUT_PADDLE_SENSITIVITY,    NULL)
ADJUSTMENT(ANALOG_LINEARITY,        1, OF_TUNING,   INPUT_PADDLE_LINEARITY,      NULL)
ADJUSTMENT(DEJITTER_AVERAGING,      1, OF_TUNING,   INPUT_DEJITTER_AVERAGING,    NULL)
ADJUSTMENT(DEJITTER_REACTION,       1, OF_TUNING,   INPUT_DEJITTER_REACTION,     NULL)
ADJUSTMENT(DIGITAL_SENSITIVITY,     1, OF_TUNING,   INPUT_DIGITAL_SENSITIVITY,   NULL)
ADJUSTMENT(AUTO_FIRE,               1, OF_CONSOLE,  0,                           console_change_auto_fire_rate)
ADJUSTMENT(FOUR_DIRECTIONS,         0, OF_INPUT,    0,                           NULL)
ADJUSTMENT(MOD_KEY_COMBOS,          0, OF_INPUT,    0,                           NULL)
ADJUSTMENT(SA_PORT_ORDER,           0, OF_INPUT,    0,                           NULL)
ADJUSTMENT(USE_MOUSE,               0, OF_INPUT,    0,                           NULL)
ADJUSTMENT(PADDLE_SENSITIVITY,      1, OF_TUNING,   INPUT_MOUSE_SENSITIVITY,     NULL)
ADJUSTMENT(TRACKBALL_SENSITIVITY,   1, OF_TUNING,   INPUT_TRACKBALL_SENSITIVITY, NULL)
ADJUSTMENT(DRIVING_SENSITIVITY,     1, OF_TUNING,   INPUT_DRIVING_SENSITIVITY,   NULL)
ADJUSTMENT(MOUSE_CURSOR,            0, OF_INPUT,    0,                           NULL)
ADJUSTMENT(GRAB_MOUSE,              0, OF_HOST,     0,                           NULL)
ADJUSTMENT(LEFT_PORT,               0, OF_CONSOLE,  0,                           console_change_left_controller)
ADJUSTMENT(RIGHT_PORT,              0, OF_CONSOLE,  0,                           console_change_right_controller)
ADJUSTMENT(SWAP_PORTS,              0, OF_CONSOLE,  0,                           console_change_swap_ports)
ADJUSTMENT(SWAP_PADDLES,            0, OF_CONSOLE,  0,                           console_change_swap_paddles)
ADJUSTMENT(PADDLE_CENTER_X,         1, OF_CONSOLE,  0,                           console_change_paddle_center_x)
ADJUSTMENT(PADDLE_CENTER_Y,         1, OF_CONSOLE,  0,                           console_change_paddle_center_y)
ADJUSTMENT(MOUSE_CONTROL,           0, OF_INPUT,    0,                           NULL)
ADJUSTMENT(MOUSE_RANGE,             1, OF_CONSOLE,  0,                           console_change_paddle_range)

/* For developers */
ADJUSTMENT(DEVELOPER,               0, OF_CONSOLE,  0,                           console_change_developer)
ADJUSTMENT(STATS,                   0, OF_HOST,     0,                           NULL)
ADJUSTMENT(P0_ENAM,                 0, OF_OBJECT,   P0Bit,                       NULL)
ADJUSTMENT(P1_ENAM,                 0, OF_OBJECT,   P1Bit,                       NULL)
ADJUSTMENT(M0_ENAM,                 0, OF_OBJECT,   M0Bit,                       NULL)
ADJUSTMENT(M1_ENAM,                 0, OF_OBJECT,   M1Bit,                       NULL)
ADJUSTMENT(BL_ENAM,                 0, OF_OBJECT,   BLBit,                       NULL)
ADJUSTMENT(PF_ENAM,                 0, OF_OBJECT,   PFBit,                       NULL)
ADJUSTMENT(ALL_ENAM,                0, OF_OBJECT,   0,                           NULL)
ADJUSTMENT(P0_CX,                   0, OF_COLLISION, P0Bit,                       NULL)
ADJUSTMENT(P1_CX,                   0, OF_COLLISION, P1Bit,                       NULL)
ADJUSTMENT(M0_CX,                   0, OF_COLLISION, M0Bit,                       NULL)
ADJUSTMENT(M1_CX,                   0, OF_COLLISION, M1Bit,                       NULL)
ADJUSTMENT(BL_CX,                   0, OF_COLLISION, BLBit,                       NULL)
ADJUSTMENT(PF_CX,                   0, OF_COLLISION, PFBit,                       NULL)
ADJUSTMENT(ALL_CX,                  0, OF_COLLISION, 0,                           NULL)
ADJUSTMENT(FIXED_COL,               0, OF_CONSOLE,  0,                           console_change_fixed_colors)
ADJUSTMENT(COLOR_LOSS,              0, OF_CONSOLE,  0,                           console_change_color_loss)
ADJUSTMENT(JITTER_SENSE,            1, OF_CONSOLE,  0,                           console_change_jitter_sense)
ADJUSTMENT(JITTER_REC,              1, OF_CONSOLE,  0,                           console_change_jitter_recovery)

/* These have hotkeys of their own only. */
ADJUSTMENT(STATE,                   1, OF_STATES,   0,                           NULL)
ADJUSTMENT(PALETTE_ATTRIBUTE,       1, OF_HOST,     0,                           NULL)
ADJUSTMENT(NTSC_ATTRIBUTE,          1, OF_HOST,     0,                           NULL)
ADJUSTMENT(CHANGE_SPEED,            1, OF_CONSOLE,  0,                           console_change_speed)

/* And these are only done by them, instead of another one. */
ADJUSTMENT(MUTE,                    0, OF_HOST,     0,                           NULL)
ADJUSTMENT(NTSC_SELECT,             0, OF_HOST,     0,                           NULL)
ADJUSTMENT(PALETTE_ATTRIBUTE_SELECT, 1, OF_HOST,     0,                           NULL)
ADJUSTMENT(NTSC_ATTRIBUTE_SELECT,   1, OF_HOST,     0,                           NULL)
ADJUSTMENT(PHOSPHOR_TOGGLE,         0, OF_CONSOLE,  0,                           console_change_phosphor)
ADJUSTMENT(AUTO_FIRE_TOGGLE,        0, OF_CONSOLE,  0,                           console_change_auto_fire)
ADJUSTMENT(JITTER_TOGGLE,           0, OF_CONSOLE,  0,                           console_change_jitter)
ADJUSTMENT(TURBO,                   0, OF_CONSOLE,  0,                           console_change_turbo)
ADJUSTMENT(STATE_SAVE,              0, OF_STATES,   0,                           NULL)
ADJUSTMENT(STATE_SAVE_ALL,          0, OF_STATES,   0,                           NULL)
ADJUSTMENT(STATE_LOAD,              0, OF_STATES,   0,                           NULL)
ADJUSTMENT(STATE_LOAD_ALL,          0, OF_STATES,   0,                           NULL)
ADJUSTMENT(STATE_AUTO_SLOT,         0, OF_STATES,   0,                           NULL)
