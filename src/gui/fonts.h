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

#ifndef GUI_FONTS_H
#define GUI_FONTS_H

#include <retro_common_api.h>

#include "surface.h"

RETRO_BEGIN_DECLS

/* From the smallest to the largest */
enum gui_font
{
   FONT_STELLA,              /* 6x10 */
   FONT_CONSOLE,             /* 8x13 */
   FONT_CONSOLE_BOLD,        /* 8x13 */
   FONT_CONSOLE_MEDIUM,      /* 9x15 */
   FONT_CONSOLE_MEDIUM_BOLD, /* 9x15 */
   FONT_STELLA_MEDIUM,       /* 9x18 */
   FONT_STELLA_LARGE,        /* 10x20 */
   FONT_STELLA_12X24,        /* 12x24 */
   FONT_STELLA_14X28,        /* 14x28 */
   FONT_STELLA_16X32,        /* 16x32 */
   FONT_COUNT
};

extern const font_desc_t gui_fonts[FONT_COUNT];

#define font_line_height(font) ((font)->height + 2)

/* The one with a name of the settings; the largest if there is no such font */
const font_desc_t *font_by_name(const char *name);
/* What the dialogs use for information if this is their font: about 1.4 times
   smaller */
const font_desc_t *font_for_info(const font_desc_t *font);

RETRO_END_DECLS

#endif /* GUI_FONTS_H */
