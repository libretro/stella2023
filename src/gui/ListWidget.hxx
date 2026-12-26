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

#ifndef LIST_WIDGET_HXX
#define LIST_WIDGET_HXX

#include "EditableWidget.hxx"
#include "lists.h"

/** ListWidget */
class ListWidget : public EditableWidget
{
  public:
    enum {
      kDoubleClickedCmd    = LIST_DOUBLE_CLICKED, // double click on item - 'data' will be item index
      kLongButtonPressCmd  = LIST_LONG_PRESSED,   // long button press
      kActivatedCmd        = LIST_ACTIVATED,      // item activated by return/enter - 'data' will be item index
      kDataChangedCmd      = LIST_DATA_CHANGED,   // item data changed - 'data' will be item index
      kSelectionChangedCmd = LIST_SELECTED,       // selection changed - 'data' will be item index
      kScrolledCmd         = LIST_SCROLLED,       // list scrolled - 'data' will be current position
      kParentDirCmd        = LIST_PARENT          // request to go to parent list, if applicable
    };

  public:
    int rows() const        { return myList.rows; }
    int currentPos() const  { return myList.first; }
    void setHeight(int h) override { list_set_height(&myList, h); }

    int getSelected() const { return myList.selected; }
    void setSelected(int item) { list_select(&myList, item); }
    void setSelected(string_view item) { list_select_text(&myList, string{item}.c_str()); }

    int getHighlighted() const { return myList.highlighted; }
    void setHighlighted(int item) { list_highlight(&myList, item); }

    int size() const { return myList.texts.count; }
    // Lent
    const char* getItem(int item) const { return texts_get(&myList.texts, item); }
    string getSelectedString() const {
      return getSelected() >= 0 && getSelected() < size() ? getItem(getSelected()) : "";
    }

    void scrollTo(int item) { list_scroll_to(&myList, item); }
    void scrollToEnd() { list_scroll_to_end(&myList); }

  protected:
    ListWidget(GuiObject* boss, const GUI::Font& font, list_t* core)
      : EditableWidget(boss, font, &core->edit), myList{*core} { }

    list_t& myList;
};

#endif
