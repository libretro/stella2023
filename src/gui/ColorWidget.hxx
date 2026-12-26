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

#ifndef COLOR_WIDGET_HXX
#define COLOR_WIDGET_HXX

#include "Widget.hxx"

/**
  Displays a color from the TIA palette.

  @author  Stephen Anthony
*/
class ColorWidget : public CoreWidget
{
  public:
    ColorWidget(GuiObject* boss, const GUI::Font& font,
                int x, int y, int w, int h, int cmd = 0, bool framed = true)
      : CoreWidget(boss, font, &color_box_new(boss->object(), &font.desc(), x, y, w, h,
          framed)->widget) { }

    void setColor(ColorId color) { color_box_set(box(), color); }
    ColorId getColor() const { return box()->color; }

    void setCrossed(bool enable) { color_box_cross(box(), enable); }

  private:
    color_box_t* box() const { return reinterpret_cast<color_box_t*>(widget()); }
};

#endif
