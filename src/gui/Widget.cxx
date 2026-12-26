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

#include "Dialog.hxx"
#include "FBSurface.hxx"
#include "OSystem.hxx"
#include "Widget.hxx"

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
GuiObject::GuiObject(OSystem& osystem, DialogContainer& parent, Dialog& dialog,
                     gui_object_t* object)
  : myOSystem{osystem},
    myParent{parent},
    myDialog{dialog},
    myObject{object},
    _x{object->x},
    _y{object->y},
    _w{object->w},
    _h{object->h},
    _flags{object->flags}
{
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void GuiObject::addFocusWidget(Widget* w)
{
  widget_list_add(&myObject->focus, w->widget());
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
int GuiObject::addToFocusList(const WidgetArray& list)
{
  fill(myObject->focus, list);
  return myObject->focus.count;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
WidgetArray GuiObject::getFocusList() const
{
  WidgetArray list;

  for(int i = 0; i < myObject->focus.count; ++i)
    list.push_back(Widget::of(myObject->focus.items[i]));
  return list;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
widget_list_t* GuiObject::fill(widget_list_t& list, const WidgetArray& widgets)
{
  for(const auto* w: widgets)
    widget_list_add(&list, w->widget());
  return &list;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
// What the C code calls for these widgets
struct WidgetBridge
{
  static Widget& of(widget_t* w) { return *Widget::of(w); }
  static const Widget& of(const widget_t* w) { return *Widget::of(w); }

  static void destroy(widget_t* w) { delete &of(w); }
  static void draw(widget_t* w, bool hilite) { of(w).drawWidget(hilite); }
  static void tick(widget_t* w) { of(w).tick(); }
  static void load(widget_t* w) { of(w).loadConfig(); }
  static void focusChanged(widget_t* w, bool focus) {
    focus ? of(w).receivedFocusWidget() : of(w).lostFocusWidget();
  }
  static widget_t* find(widget_t* w, int x, int y) {
    const widget_ops_t* const ops = of(w).myOps;
    return ops->find ? ops->find(w, x, y) : w;
  }
  static int width(const widget_t* w) { return of(w).getWidth(); }
  static bool wantsFocus(const widget_t* w) { return of(w).wantsFocus(); }
  static void command(widget_t* w, int cmd, int data, int id) {
    of(w).handleCommand(nullptr, cmd, data, id);
  }
  static bool event(widget_t* w, int e) { return of(w).handleEvent(static_cast<Event::Type>(e)); }
  static bool text(widget_t* w, char c) { return of(w).handleText(c); }
  static bool keyDown(widget_t* w, int key, int mod) {
    return of(w).handleKeyDown(static_cast<StellaKey>(key), static_cast<StellaMod>(mod));
  }
  static bool keyUp(widget_t* w, int key, int mod) {
    return of(w).handleKeyUp(static_cast<StellaKey>(key), static_cast<StellaMod>(mod));
  }
  static void mouseDown(widget_t* w, int x, int y, mouse_button b, int clicks) {
    of(w).handleMouseDown(x, y, static_cast<MouseButton>(b), clicks);
  }
  static void mouseUp(widget_t* w, int x, int y, mouse_button b, int clicks) {
    of(w).handleMouseUp(x, y, static_cast<MouseButton>(b), clicks);
  }
  static void mouseEntered(widget_t* w) { of(w).handleMouseEntered(); }
  static void mouseLeft(widget_t* w) { of(w).handleMouseLeft(); }
  static void mouseMoved(widget_t* w, int x, int y) { of(w).handleMouseMoved(x, y); }
  static void mouseWheel(widget_t* w, int x, int y, int dir) { of(w).handleMouseWheel(x, y, dir); }
  static bool mouseRepeats(widget_t* w, int x, int y, mouse_button b) {
    return of(w).handleMouseClicks(x, y, static_cast<MouseButton>(b));
  }
  static void joyDown(widget_t* w, int stick, int button, bool isLong) {
    of(w).handleJoyDown(stick, button, isLong);
  }
  static void joyUp(widget_t* w, int stick, int button) { of(w).handleJoyUp(stick, button); }
  static void joyAxis(widget_t* w, int stick, int axis, int dir, int button) {
    of(w).handleJoyAxis(stick, static_cast<JoyAxis>(axis), static_cast<JoyDir>(dir), button);
  }
  static bool joyHat(widget_t* w, int stick, int hat, int dir, int button) {
    return of(w).handleJoyHat(stick, hat, static_cast<JoyHatDir>(dir), button);
  }
  static bool hasTip(const widget_t* w) { return of(w).hasToolTip(); }
  static bool wantsTip(const widget_t* w) { return of(w).wantsToolTip(); }
  static void tip(const widget_t* w, int x, int y, char* text, size_t size) {
    const string tip = of(w).getToolTip(Common::Point(x, y));
    text[tip.copy(text, size - 1)] = '\0';
  }
  static bool tipChanges(const widget_t* w, int x, int y, int newX, int newY) {
    return of(w).changedToolTip(Common::Point(x, y), Common::Point(newX, newY));
  }

  static constexpr widget_ops_t ops = {
    destroy, draw, tick, load, focusChanged, find, width, wantsFocus, command,
    event, text, keyDown, keyUp,
    mouseDown, mouseUp, mouseEntered, mouseLeft, mouseMoved, mouseWheel, mouseRepeats,
    joyDown, joyUp, joyAxis, joyHat,
    hasTip, wantsTip, tip, tipChanges
  };
};

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
Widget::Widget(GuiObject* boss, const GUI::Font& font,
               int x, int y, int w, int h)
  : Widget(boss, font, static_cast<widget_t*>(widget_new(boss->object(), sizeof(widget_t),
           &widget_plain_ops, &font.desc(), x, y, w, h)))
{
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
Widget::Widget(GuiObject* boss, const GUI::Font& font, widget_t* core)
  : GuiObject(boss->instance(), boss->parent(), boss->dialog(), &core->object),
    myCore{core},
    myOps{core->ops},
    _boss{boss},
    _font{font},
    _id{core->id},
    _hasFocus{core->has_focus},
    _fontWidth{font.getMaxCharWidth()},
    _lineHeight{font.getLineHeight()},
    _bgcolor{core->bg_color},
    _bgcolorhi{core->bg_color_hi},
    _bgcolorlo{core->bg_color_lo},
    _textcolor{core->text_color},
    _textcolorhi{core->text_color_hi}
{
  core->object.owner = this;
  core->ops = &WidgetBridge::ops;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
Widget::~Widget()
{
  widget_free(myCore, myOps);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
bool Widget::handleText(char text)
{
  return myOps->text && myOps->text(myCore, text);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
bool Widget::handleKeyDown(StellaKey key, StellaMod mod)
{
  return myOps->key_down && myOps->key_down(myCore, key, mod);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
bool Widget::handleKeyUp(StellaKey key, StellaMod mod)
{
  return myOps->key_up && myOps->key_up(myCore, key, mod);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void Widget::handleMouseDown(int x, int y, MouseButton b, int clickCount)
{
  if(myOps->mouse_down)
    myOps->mouse_down(myCore, x, y, static_cast<mouse_button>(b), clickCount);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void Widget::handleMouseUp(int x, int y, MouseButton b, int clickCount)
{
  if(myOps->mouse_up)
    myOps->mouse_up(myCore, x, y, static_cast<mouse_button>(b), clickCount);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void Widget::handleMouseEntered()
{
  (myOps->mouse_entered ? myOps->mouse_entered : widget_default_mouse_entered)(myCore);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void Widget::handleMouseLeft()
{
  (myOps->mouse_left ? myOps->mouse_left : widget_default_mouse_left)(myCore);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void Widget::handleMouseMoved(int x, int y)
{
  if(myOps->mouse_moved)
    myOps->mouse_moved(myCore, x, y);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void Widget::handleMouseWheel(int x, int y, int direction)
{
  if(myOps->mouse_wheel)
    myOps->mouse_wheel(myCore, x, y, direction);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
bool Widget::handleMouseClicks(int x, int y, MouseButton b)
{
  return myOps->mouse_repeats && myOps->mouse_repeats(myCore, x, y, static_cast<mouse_button>(b));
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void Widget::handleJoyDown(int stick, int button, bool longPress)
{
  if(myOps->joy_down)
    myOps->joy_down(myCore, stick, button, longPress);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void Widget::handleJoyUp(int stick, int button)
{
  if(myOps->joy_up)
    myOps->joy_up(myCore, stick, button);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void Widget::handleJoyAxis(int stick, JoyAxis axis, JoyDir adir, int button)
{
  if(myOps->joy_axis)
    myOps->joy_axis(myCore, stick, static_cast<int>(axis), static_cast<int>(adir), button);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
bool Widget::handleJoyHat(int stick, int hat, JoyHatDir hdir, int button)
{
  return myOps->joy_hat && myOps->joy_hat(myCore, stick, hat, static_cast<int>(hdir), button);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
bool Widget::handleEvent(Event::Type event)
{
  return myOps->event && myOps->event(myCore, event);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void Widget::tick()
{
  (myOps->tick ? myOps->tick : widget_default_tick)(myCore);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void Widget::loadConfig()
{
  if(myOps->load)
    myOps->load(myCore);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void Widget::drawWidget(bool hilite)
{
  if(myOps->draw)
    myOps->draw(myCore, hilite);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void Widget::handleCommand(CommandSender*, int cmd, int data, int id)
{
  if(myOps->command)
    myOps->command(myCore, cmd, data, id);
  else
    gui_command(myCore->boss, cmd, data, id);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
string Widget::getToolTip(const Common::Point& pos) const
{
  char text[TIP_SIZE];

  if(myOps->tip)
    myOps->tip(myCore, pos.x, pos.y, text, sizeof(text));
  else
    widget_default_tip(myCore, text, sizeof(text));
  return text;
}
