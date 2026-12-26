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

#ifndef FRAMEBUFFER_CONSTANTS_HXX
#define FRAMEBUFFER_CONSTANTS_HXX

#include "display.h"
#include "tia_constants.h"
#include "bspf.hxx"

// Minimum size for a framebuffer window
namespace FBMinimum {
  static constexpr uInt32 Width = TIA_VIEWABLE_WIDTH * 2;
  static constexpr uInt32 Height = TIA_VIEWABLE_HEIGHT * 2;
}

// Return values for initialization of framebuffer window
enum class FBInitStatus {
  Success,
  FailComplete,
  FailTooLarge,
  FailNotSupported
};

enum class BufferType {
  None = DISPLAY_NONE,
  Launcher = DISPLAY_LAUNCHER,
  Emulator = DISPLAY_EMULATOR,
  Debugger = DISPLAY_DEBUGGER
};

enum class ScalingInterpolation {
  none,
  sharp,
  blur
};

// Positions for onscreen/overlaid messages
enum class MessagePosition {
  TopLeft = MESSAGE_TOP_LEFT,
  TopCenter = MESSAGE_TOP_CENTER,
  TopRight = MESSAGE_TOP_RIGHT,
  MiddleLeft = MESSAGE_MIDDLE_LEFT,
  MiddleCenter = MESSAGE_MIDDLE_CENTER,
  MiddleRight = MESSAGE_MIDDLE_RIGHT,
  BottomLeft = MESSAGE_BOTTOM_LEFT,
  BottomCenter = MESSAGE_BOTTOM_CENTER,
  BottomRight = MESSAGE_BOTTOM_RIGHT
};

// Colors indices to use for the various GUI elements, see ui_palette.h
using ColorId = uInt32;
static constexpr ColorId
  kColor = UI_COLOR,
  kBGColor = UI_BGCOLOR,
  kBGColorLo = UI_BGCOLOR_LO,
  kBGColorHi = UI_BGCOLOR_HI,
  kShadowColor = UI_SHADOW_COLOR,
  kTextColor = UI_TEXT_COLOR,
  kTextColorHi = UI_TEXT_COLOR_HI,
  kTextColorEm = UI_TEXT_COLOR_EM,
  kTextColorInv = UI_TEXT_COLOR_INV,
  kTextColorLink = UI_TEXT_COLOR_LINK,
  kDlgColor = UI_DLG_COLOR,
  kWidColor = UI_WID_COLOR,
  kWidColorHi = UI_WID_COLOR_HI,
  kWidFrameColor = UI_WID_FRAME_COLOR,
  kBtnColor = UI_BTN_COLOR,
  kBtnColorHi = UI_BTN_COLOR_HI,
  kBtnBorderColor = UI_BTN_BORDER_COLOR,
  kBtnBorderColorHi = UI_BTN_BORDER_COLOR_HI,
  kBtnTextColor = UI_BTN_TEXT_COLOR,
  kBtnTextColorHi = UI_BTN_TEXT_COLOR_HI,
  kCheckColor = UI_CHECK_COLOR,
  kScrollColor = UI_SCROLL_COLOR,
  kScrollColorHi = UI_SCROLL_COLOR_HI,
  kDbgChangedColor = UI_DBG_CHANGED_COLOR,
  kDbgChangedTextColor = UI_DBG_CHANGED_TEXT_COLOR,
  kDbgColorHi = UI_DBG_COLOR_HI,
  kDbgColorRed = UI_DBG_COLOR_RED,
  kSliderColor = UI_SLIDER_COLOR,
  kSliderColorHi = UI_SLIDER_COLOR_HI,
  kSliderBGColor = UI_SLIDER_BGCOLOR,
  kSliderBGColorHi = UI_SLIDER_BGCOLOR_HI,
  kSliderBGColorLo = UI_SLIDER_BGCOLOR_LO,
  kColorInfo = UI_COLOR_INFO,
  kColorTitleBar = UI_COLOR_TITLE_BAR,
  kColorTitleText = UI_COLOR_TITLE_TEXT,
  kNumColors = UI_NUM_COLORS,
  kNone = 0  // placeholder to represent default/no color
;

// Text alignment modes for drawString()
enum class TextAlign {
  Left,
  Center,
  Right
};

// Line types for drawing rectangular frames
enum class FrameStyle {
  Solid,
  Dashed
};

#endif // FRAMEBUFFER_CONSTANTS_HXX
