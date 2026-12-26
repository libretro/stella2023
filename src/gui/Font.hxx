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
//
//   Based on code from ScummVM - Scumm Interpreter
//   Copyright (C) 2002-2004 The ScummVM project
//============================================================================

#ifndef FONT_HXX
#define FONT_HXX

#include "fonts.h"
#include "bspf.hxx"

using FontDesc = font_desc_t;

namespace GUI {

// The fonts there are, see fonts.h
inline const FontDesc& stellaDesc = gui_fonts[FONT_STELLA];
inline const FontDesc& consoleDesc = gui_fonts[FONT_CONSOLE];
inline const FontDesc& consoleBDesc = gui_fonts[FONT_CONSOLE_BOLD];
inline const FontDesc& consoleMediumDesc = gui_fonts[FONT_CONSOLE_MEDIUM];
inline const FontDesc& consoleMediumBDesc = gui_fonts[FONT_CONSOLE_MEDIUM_BOLD];
inline const FontDesc& stellaMediumDesc = gui_fonts[FONT_STELLA_MEDIUM];
inline const FontDesc& stellaLargeDesc = gui_fonts[FONT_STELLA_LARGE];
inline const FontDesc& stella12x24tDesc = gui_fonts[FONT_STELLA_12X24];
inline const FontDesc& stella14x28tDesc = gui_fonts[FONT_STELLA_14X28];
inline const FontDesc& stella16x32tDesc = gui_fonts[FONT_STELLA_16X32];

/**
  One of these fonts, for the C++ code of the dialogs and the debugger.
*/
class Font
{
  public:
    explicit Font(const FontDesc& desc) : myFontDesc{&desc} { }

    const FontDesc& desc() const { return *myFontDesc; }

    int getFontHeight() const { return myFontDesc->height; }
    int getLineHeight() const { return font_line_height(myFontDesc); }
    int getMaxCharWidth() const { return myFontDesc->maxwidth; }

    int getCharWidth(uInt8 chr) const { return font_char_width(myFontDesc, chr); }

    int getStringWidth(string_view str) const {
      return font_text_width(myFontDesc, str.data(), str.size());
    }

  private:
    const FontDesc* const myFontDesc;

  private:
    // Following constructors and assignment operators not supported
    Font() = delete;
    Font(const Font&) = delete;
    Font(Font&&) = delete;
    Font& operator=(const Font&) = delete;
    Font& operator=(Font&&) = delete;
};

} // namespace GUI

#endif
