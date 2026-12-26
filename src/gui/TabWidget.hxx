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

#ifndef TAB_WIDGET_HXX
#define TAB_WIDGET_HXX

#include "Widget.hxx"

class TabWidget : public CoreWidget
{
  public:
    static constexpr int NO_WIDTH = TAB_NO_WIDTH;
    static constexpr int AUTO_WIDTH = TAB_AUTO_WIDTH;

    enum { kTabChangedCmd = TABS_CHANGED };

  public:
    TabWidget(GuiObject* boss, const GUI::Font& font, int x, int y, int w, int h)
      : CoreWidget(boss, font, &tabs_new(boss->object(), &font.desc(), x, y, w, h)->widget) { }

    tabs_t* tabs() const { return reinterpret_cast<tabs_t*>(widget()); }

    // Widgets which are added afterwards belong to the new tab
    int addTab(string_view title, int tabWidth = NO_WIDTH) {
      return tabs_add(tabs(), string{title}.c_str(), tabWidth);
    }
    void setActiveTab(int tabID, bool show = false) { tabs_activate(tabs(), tabID, show); }
    void enableTab(int tabID, bool enable = true) { tabs()->tabs[tabID].is_disabled = !enable; }
    void activateTabs() { tabs_announce(tabs()); }

    void setParentWidget(int tabID, Widget* parent) { tabs()->tabs[tabID].parent = parent->widget(); }
    // The help on a tab
    void setTabHelpAnchor(int tabID, string_view helpAnchor, bool debugger = false) {
      gui_set_help(&tabs_get_parent(tabs(), tabID)->object,
                   debugger ? GUI_HELP_DEBUGGER_DOCS : GUI_HELP_DOCS, string{helpAnchor}.c_str());
    }

    int getTabWidth()  { return tabs()->tab_width;  }
    int getTabHeight() { return tabs()->tab_height; }
    int getActiveTab() { return tabs()->active; }
};

#endif
