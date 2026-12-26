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

#include "OSystem.hxx"
#include "FrameBuffer.hxx"
#include "Dialog.hxx"
#include "DialogContainer.hxx"
#include "TabWidget.hxx"

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
// What the C code calls for these dialogs
struct DialogBridge
{
  static Dialog& of(dialog_t* d) { return *static_cast<Dialog*>(d->object.owner); }

  static void destroy(dialog_t* d) { delete &of(d); }
  static void load(dialog_t* d) { of(d).loadConfig(); }
  static void place(dialog_t* d) { of(d).setPosition(); }
  static void draw(dialog_t* d) { of(d).drawDialog(); }
  static void rendered(dialog_t* d) { if(of(d)._renderCallback) of(d)._renderCallback(); }
  static void tick(dialog_t* d) { of(d).tick(); }
  static void command(dialog_t* d, int cmd, int data, int id) {
    of(d).handleCommand(nullptr, cmd, data, id);
  }
  static void cancel(dialog_t* d) { of(d).processCancel(); }
  static bool joyRepeats(dialog_t* d) { return of(d).repeatEnabled(); }
  static void event(dialog_t* d, int e) { of(d).handleEvent(static_cast<Event::Type>(e)); }
  static void text(dialog_t* d, char c) { of(d).handleText(c); }
  static void keyDown(dialog_t* d, int key, int mod, bool repeated) {
    of(d).handleKeyDown(static_cast<StellaKey>(key), static_cast<StellaMod>(mod), repeated);
  }
  static void keyUp(dialog_t* d, int key, int mod) {
    of(d).handleKeyUp(static_cast<StellaKey>(key), static_cast<StellaMod>(mod));
  }
  static void mouseDown(dialog_t* d, int x, int y, mouse_button b, int clicks) {
    of(d).handleMouseDown(x, y, static_cast<MouseButton>(b), clicks);
  }
  static void mouseUp(dialog_t* d, int x, int y, mouse_button b, int clicks) {
    of(d).handleMouseUp(x, y, static_cast<MouseButton>(b), clicks);
  }
  static void mouseMoved(dialog_t* d, int x, int y) { of(d).handleMouseMoved(x, y); }
  static void mouseWheel(dialog_t* d, int x, int y, int dir) { of(d).handleMouseWheel(x, y, dir); }
  static bool mouseRepeats(dialog_t* d, int x, int y, mouse_button b) {
    return of(d).handleMouseClicks(x, y, static_cast<MouseButton>(b));
  }
  static void joyDown(dialog_t* d, int stick, int button, bool isLong) {
    of(d).handleJoyDown(stick, button, isLong);
  }
  static void joyUp(dialog_t* d, int stick, int button) { of(d).handleJoyUp(stick, button); }
  static void joyAxis(dialog_t* d, int stick, int axis, int dir, int button) {
    of(d).handleJoyAxis(stick, static_cast<JoyAxis>(axis), static_cast<JoyDir>(dir), button);
  }
  static bool joyHat(dialog_t* d, int stick, int hat, int dir, int button) {
    return of(d).handleJoyHat(stick, hat, static_cast<JoyHatDir>(dir), button);
  }
  static int axisEvent(dialog_t* d, int stick, int axis, int dir, int button) {
    return of(d).getJoyAxisEvent(stick, static_cast<JoyAxis>(axis), static_cast<JoyDir>(dir),
                                 button);
  }

  static constexpr dialog_ops_t ops = {
    destroy, load, place, draw, rendered, tick, command, cancel, joyRepeats,
    event, text, keyDown, keyUp,
    mouseDown, mouseUp, mouseMoved, mouseWheel, mouseRepeats,
    joyDown, joyUp, joyAxis, joyHat, axisEvent
  };
};

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
Dialog::Dialog(OSystem& instance, DialogContainer& parent, const GUI::Font& font,
               string_view title, int x, int y, int w, int h)
  : GuiObject(instance, parent, *this, static_cast<gui_object_t*>(dialog_new(parent.core(),
              sizeof(dialog_t), &DialogBridge::ops, &font.desc(), string{title}.c_str(),
              x, y, w, h))),
    myCore{reinterpret_cast<dialog_t*>(object())},
    _font{font},
    _th{myCore->title_h}
{
  object()->owner = this;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
Dialog::Dialog(OSystem& instance, DialogContainer& parent,
               int x, int y, int w, int h)
  : Dialog(instance, parent, instance.frameBuffer().font(), "", x, y, w, h)
{
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
Dialog::~Dialog()
{
  dialog_free(myCore);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void Dialog::addFocusWidget(Widget* w)
{
  dialog_add_focus(myCore, w ? w->widget() : nullptr);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
int Dialog::addToFocusList(const WidgetArray& list)
{
  widget_list_t widgets{};
  const int size = dialog_add_focus_list(myCore, fill(widgets, list));

  widget_list_free(&widgets);
  return size;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
int Dialog::addToFocusList(const WidgetArray& list, const TabWidget* w, int tabId)
{
  widget_list_t widgets{};
  const int size = dialog_add_tab_focus_list(myCore, fill(widgets, list),
                                             w ? w->tabs() : nullptr, tabId);

  widget_list_free(&widgets);
  return size;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void Dialog::addBGroupToFocusList(const WidgetArray& list)
{
  widget_list_clear(&myCore->buttons);
  fill(myCore->buttons, list);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void Dialog::addTabWidget(TabWidget* w)
{
  if(w)
    dialog_add_tabs(myCore, w->tabs());
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
ButtonWidget* Dialog::wrap(const GUI::Font& font, widget_t* core)
{
  if(!core)
    return nullptr;
  return core->object.owner
    ? static_cast<ButtonWidget*>(Widget::of(core))
    : new ButtonWidget(this, font, reinterpret_cast<button_t*>(core));
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void Dialog::wrapButtons(WidgetArray& wid, const GUI::Font& font, widget_list_t& list)
{
  _defaultWidget = wrap(font, myCore->default_button);
  _extraWidget = wrap(font, myCore->extra_button);
  _okWidget = wrap(font, myCore->ok_button);
  _cancelWidget = wrap(font, myCore->cancel_button);
  for(int i = 0; i < list.count; ++i)
    wid.push_back(Widget::of(list.items[i]));
  widget_list_free(&list);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void Dialog::addOKBGroup(WidgetArray& wid, const GUI::Font& font,
                         string_view okText, int buttonWidth)
{
  widget_list_t list{};

  dialog_add_ok(myCore, &list, &font.desc(), string{okText}.c_str(), buttonWidth);
  wrapButtons(wid, font, list);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void Dialog::addOKCancelBGroup(WidgetArray& wid, const GUI::Font& font,
                               string_view okText, string_view cancelText,
                               bool focusOKButton, int buttonWidth)
{
  widget_list_t list{};

  dialog_add_ok_cancel(myCore, &list, &font.desc(), string{okText}.c_str(),
                       string{cancelText}.c_str(), focusOKButton, buttonWidth);
  wrapButtons(wid, font, list);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void Dialog::addDefaultsExtraOKCancelBGroup(
      WidgetArray& wid, const GUI::Font& font,
      string_view extraText, int extraCmd,
      string_view okText, string_view cancelText, string_view defaultsText,
      bool focusOKButton)
{
  const string extra{extraText};
  widget_list_t list{};

  dialog_add_defaults_ok_cancel(myCore, &list, &font.desc(), string{defaultsText}.c_str(),
                                extra.empty() ? nullptr : extra.c_str(), extraCmd,
                                string{okText}.c_str(), string{cancelText}.c_str(),
                                focusOKButton);
  wrapButtons(wid, font, list);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
bool Dialog::getDynamicBounds(uInt32& w, uInt32& h) const
{
  int maxW = 0, maxH = 0;
  const bool fits = dialog_get_bounds(myCore, &maxW, &maxH);

  w = maxW;
  h = maxH;
  return fits;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
bool Dialog::shouldResize(uInt32& w, uInt32& h) const
{
  int maxW = 0, maxH = 0;
  const bool resize = dialog_should_resize(myCore, &maxW, &maxH);

  w = maxW;
  h = maxH;
  return resize;
}
