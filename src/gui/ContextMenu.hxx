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

#ifndef CONTEXT_MENU_HXX
#define CONTEXT_MENU_HXX

#include "bspf.hxx"
#include "Variant.hxx"
#include "Widget.hxx"
#include "menu.h"

/**
  A menu for the C++ code of the dialogs and the debugger, see menu.h.
*/
class ContextMenu
{
  public:
    enum { kItemSelectedCmd = MENU_SELECTED };

  public:
    ContextMenu(GuiObject* boss, const GUI::Font& font, const VariantList& items = {})
      : myCore{menu_new(boss->object(), &font.desc(), 0, 0)}, myIsOwner{true} {
      addItems(items);
    }
    // One that belongs to something else
    explicit ContextMenu(menu_t* core) : myCore{core} { }
    ~ContextMenu() {
      if(myIsOwner)
        menu_free(myCore);
    }

    menu_t* core() const { return myCore; }

    /** Replace all items */
    void addItems(const VariantList& items) {
      menu_clear(myCore);
      for(const auto& item: items)
        menu_add(myCore, item.first.c_str(), item.second.toCString());
    }

    /** Show context menu onscreen at the specified coordinates of the dialog */
    void show(int x, int y, int item = -1) { menu_show(myCore, x, y, item); }
    bool isVisible() const { return menu_is_shown(myCore); }

    const string& getSelectedName() const { return myName = menu_name(myCore); }
    const Variant& getSelectedTag() const { return myTag = Variant(menu_tag(myCore)); }

  private:
    menu_t* const myCore;
    const bool myIsOwner{false};
    // What was asked for last
    mutable string myName;
    mutable Variant myTag;

  private:
    // Following constructors and assignment operators not supported
    ContextMenu() = delete;
    ContextMenu(const ContextMenu&) = delete;
    ContextMenu(ContextMenu&&) = delete;
    ContextMenu& operator=(const ContextMenu&) = delete;
    ContextMenu& operator=(ContextMenu&&) = delete;
};

#endif
