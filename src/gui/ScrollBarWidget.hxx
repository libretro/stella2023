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

#ifndef SCROLL_BAR_WIDGET_HXX
#define SCROLL_BAR_WIDGET_HXX

#include "Widget.hxx"

class ScrollBarWidget : public CoreWidget
{
  public:
    ScrollBarWidget(GuiObject* boss, const GUI::Font& font,
                    int x, int y, int w, int h)
      : ScrollBarWidget(boss, font, scroll_bar_new(boss->object(), &font.desc(), x, y, w, h)) { }

    void recalc() { scroll_bar_update(&myBar); }

    static int scrollBarWidth(const GUI::Font& font) { return scroll_bar_width(&font.desc()); }

  private:
    ScrollBarWidget(GuiObject* boss, const GUI::Font& font, scroll_bar_t* bar)
      : CoreWidget(boss, font, &bar->widget), myBar{*bar} { }

    scroll_bar_t& myBar;

  public:
    int& _numEntries{myBar.count};
    int& _entriesPerPage{myBar.per_page};
    int& _currentPos{myBar.pos};
    int& _wheel_lines{myBar.wheel_lines};
};

#endif
