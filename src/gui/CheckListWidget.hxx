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

#ifndef CHECK_LIST_WIDGET_HXX
#define CHECK_LIST_WIDGET_HXX

#include "ListWidget.hxx"

/** CheckListWidget */
class CheckListWidget : public ListWidget
{
  public:
    enum { kListItemChecked = LIST_CHECKED /* checkbox toggled on current line*/ };

  public:
    CheckListWidget(GuiObject* boss, const GUI::Font& font,
                    int x, int y, int w, int h)
      : ListWidget(boss, font, &check_list_new(boss->object(), &font.desc(), x, y, w, h)->list) { }

    void setList(const StringList& list, const BoolArray& state) {
      texts_clear(&myList.texts);
      for(size_t i = 0; i < list.size(); ++i)
        check_list_add(checks(), list[i].c_str(), state[i]);
      check_list_update(checks());
    }

    bool getState(int line) const {
      return line >= 0 && line < size() && checks()->is_checked[line];
    }
    bool getSelectedState() const { return getState(getSelected()); }

  private:
    check_list_t* checks() const { return reinterpret_cast<check_list_t*>(&myList); }
};

#endif
