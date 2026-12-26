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

#include "EditableWidget.hxx"

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
// What the C code calls for these widgets
struct EditBridge
{
  static EditableWidget& of(const edit_t* edit) {
    return *static_cast<EditableWidget*>(Widget::of(&edit->widget));
  }

  static void rect(const edit_t* edit, video_rect_t* rect) {
    const Common::Rect r = of(edit).getEditRect();

    rect->x = r.x();
    rect->y = r.y();
    rect->w = r.w();
    rect->h = r.h();
  }
  static void start(edit_t* edit)  { of(edit).startEditMode(); }
  static void accept(edit_t* edit) { of(edit).endEditMode(); }
  static void cancel(edit_t* edit) { of(edit).abortEditMode(); }

  static constexpr edit_ops_t ops = { rect, start, accept, cancel };
};

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
EditableWidget::EditableWidget(GuiObject* boss, const GUI::Font& font,
                               int x, int y, int w, int h)
  : EditableWidget(boss, font, static_cast<edit_t*>(edit_new(boss->object(), sizeof(edit_t),
                   &edit_ops_base, &EditBridge::ops, &font.desc(), x, y, w, h)))
{
}
