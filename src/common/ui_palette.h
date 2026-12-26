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

#ifndef UI_PALETTE_H
#define UI_PALETTE_H

#include <stdint.h>

#include <retro_common_api.h>

RETRO_BEGIN_DECLS

/* The colors of the dialogs and messages, which follow those of the TIA */
enum ui_color
{
   UI_COLOR = 256,
   UI_BGCOLOR,
   UI_BGCOLOR_LO,
   UI_BGCOLOR_HI,
   UI_SHADOW_COLOR,
   UI_TEXT_COLOR,
   UI_TEXT_COLOR_HI,
   UI_TEXT_COLOR_EM,
   UI_TEXT_COLOR_INV,
   UI_TEXT_COLOR_LINK,
   UI_DLG_COLOR,
   UI_WID_COLOR,
   UI_WID_COLOR_HI,
   UI_WID_FRAME_COLOR,
   UI_BTN_COLOR,
   UI_BTN_COLOR_HI,
   UI_BTN_BORDER_COLOR,
   UI_BTN_BORDER_COLOR_HI,
   UI_BTN_TEXT_COLOR,
   UI_BTN_TEXT_COLOR_HI,
   UI_CHECK_COLOR,
   UI_SCROLL_COLOR,
   UI_SCROLL_COLOR_HI,
   UI_DBG_CHANGED_COLOR,
   UI_DBG_CHANGED_TEXT_COLOR,
   UI_DBG_COLOR_HI,
   UI_DBG_COLOR_RED,
   UI_SLIDER_COLOR,
   UI_SLIDER_COLOR_HI,
   UI_SLIDER_BGCOLOR,
   UI_SLIDER_BGCOLOR_HI,
   UI_SLIDER_BGCOLOR_LO,
   UI_COLOR_INFO,
   UI_COLOR_TITLE_BAR,
   UI_COLOR_TITLE_TEXT,
   UI_NUM_COLORS
};

#define UI_NUM_OWN_COLORS (UI_NUM_COLORS - UI_COLOR)

/* From UI_COLOR on, as 0x00RRGGBB; the standard ones if the name is unknown */
const uint32_t *ui_palette_get(const char *name);

RETRO_END_DECLS

#endif /* UI_PALETTE_H */
