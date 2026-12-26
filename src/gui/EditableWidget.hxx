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

#ifndef EDITABLE_WIDGET_HXX
#define EDITABLE_WIDGET_HXX

#include "Rect.hxx"
#include "Widget.hxx"
#include "edit.h"

/**
  Base class for widgets which need to edit text, for the C++ code of the dialogs
  and the debugger; see edit.h. Those which edit in their own way override the
  functions below.
*/
class EditableWidget : public CoreWidget
{
  friend struct EditBridge;

  public:
    /** Function used to test if a specified character can be inserted
        into the internal buffer */
    using TextFilter = bool (*)(char);

    enum {
      kAcceptCmd  = EDIT_ACCEPTED,
      kCancelCmd  = EDIT_CANCELED,
      kChangedCmd = EDIT_CHANGED
    };

  public:
    EditableWidget(GuiObject* boss, const GUI::Font& font, int x, int y, int w, int h);
    // One of the kinds that are in C
    EditableWidget(GuiObject* boss, const GUI::Font& font, edit_t* core)
      : CoreWidget(boss, font, &core->widget), myEdit{*core} { }

    void setText(string_view str) { edit_set(&myEdit, string{str}.c_str()); }
    void setMaxLen(int len) { myEdit.max_length = len; }
    string getText() const { return myEdit.text; }
    bool isEditable() const { return myEdit.is_editable; }
    bool isChanged() { return edit_is_changed(&myEdit); }
    void setEditable(bool editable, bool hiliteBG = false) {
      edit_set_editable(&myEdit, editable, hiliteBG);
    }
    void setTextFilter(TextFilter filter) { myEdit.filter = filter; }

  protected:
    virtual void startEditMode() { edit_default_start(&myEdit); }
    virtual void endEditMode()   { edit_default_accept(&myEdit); }
    virtual void abortEditMode() { edit_default_cancel(&myEdit); }
    virtual Common::Rect getEditRect() const { return {}; }

    void commit() { edit_commit(&myEdit); }
    void abort()  { edit_set(&myEdit, gui_text(myEdit.backup)); }
    void resetSelection() { myEdit.selection = 0; }
    void drawEditText(int x, int y, int w, ColorId color) {
      edit_draw_text(&myEdit, x, y, w, color);
    }
    void drawCaretSelection() { edit_draw_caret(&myEdit); }

    // What is shown, without anything else
    void setEditString(string_view str) { edit_replace(&myEdit, string{str}.c_str()); }
    void setBackupString(const char* str) { gui_set_text(&myEdit.backup, str); }

  protected:
    edit_t& myEdit;
    bool& _editMode{myEdit.is_editing};

  private:
    // Following constructors and assignment operators not supported
    EditableWidget() = delete;
    EditableWidget(const EditableWidget&) = delete;
    EditableWidget(EditableWidget&&) = delete;
    EditableWidget& operator=(const EditableWidget&) = delete;
    EditableWidget& operator=(EditableWidget&&) = delete;
};

#endif
