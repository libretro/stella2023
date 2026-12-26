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

#ifndef POPUP_WIDGET_HXX
#define POPUP_WIDGET_HXX

#include "ContextMenu.hxx"
#include "EditableWidget.hxx"

/**
 * Popup or dropdown widget which, when clicked, "pop up" a list of items and
 * lets the user pick on of them.
 */
class PopUpWidget : public EditableWidget
{
  public:
    PopUpWidget(GuiObject* boss, const GUI::Font& font,
                int x, int y, int w, int h, const VariantList& items,
                string_view label = "", int labelWidth = 0, int cmd = 0)
      : PopUpWidget(boss, font, popup_new(boss->object(), &font.desc(), x, y, w, h,
          string{label}.c_str(), labelWidth, cmd)) {
      addItems(items);
    }

    int getTop() const override { return _y + 1; }
    int getBottom() const override { return _y + 1 + getHeight(); }

    /** Replace all items of the widget. */
    void addItems(const VariantList& items) { myMenu.addItems(items); }

    /** The item with this tag, or else the one with the other */
    void setSelected(const Variant& tag, const Variant& def = EmptyVariant) {
      menu_select_tag(myPopup.menu, tag.toCString(), def.toCString());
      popup_update(&myPopup);
    }
    void setSelectedIndex(int idx, bool changed = false) {
      popup_set_changed(&myPopup, changed);
      menu_select(myPopup.menu, idx);
      popup_update(&myPopup);
    }
    void setSelectedMax(bool changed = false) {
      setSelectedIndex(myPopup.menu->count - 1, changed);
    }
    void clearSelection() { menu_select(myPopup.menu, -1); }

    int getSelected() const { return myPopup.menu->selected; }
    const string& getSelectedName() const { return myMenu.getSelectedName(); }
    void setSelectedName(string_view name) { menu_rename(myPopup.menu, string{name}.c_str()); }
    const Variant& getSelectedTag() const { return myMenu.getSelectedTag(); }

    static int dropDownWidth(const GUI::Font& font) { return popup_extra_width(&font.desc()); }

  private:
    PopUpWidget(GuiObject* boss, const GUI::Font& font, popup_t* core)
      : EditableWidget(boss, font, &core->edit), myPopup{*core}, myMenu{core->menu} { }

    popup_t& myPopup;
    ContextMenu myMenu;
};

#endif
