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

#ifndef WIDGET_HXX
#define WIDGET_HXX

class Dialog;

#include <cassert>

#include "bspf.hxx"
#include "Rect.hxx"
#include "Event.hxx"
#include "EventHandlerConstants.hxx"
#include "FrameBufferConstants.hxx"
#include "StellaKeys.hxx"
#include "GuiObject.hxx"
#include "Font.hxx"
#include "widgets.h"

/**
  This is the base class for all widgets that are still C++. What isn't
  overridden is what the kind of widget in C does, see gui_widget.h and widgets.h.

  @author  Stephen Anthony
*/
class Widget : public GuiObject
{
  friend struct WidgetBridge;

  public:
    Widget(GuiObject* boss, const GUI::Font& font, int x, int y, int w, int h);
    // Of another kind, which was made for the same boss with the same font
    Widget(GuiObject* boss, const GUI::Font& font, widget_t* core);
    ~Widget() override;

    widget_t* widget() const { return myCore; }
    // NULL if it isn't one of these
    static Widget* of(const widget_t* core) {
      return core ? static_cast<Widget*>(core->object.owner) : nullptr;
    }

    int getLeft() const { return _x; }
    virtual int getTop() const { return _y; }
    int getRight() const { return _x + getWidth(); }
    virtual int getBottom() const { return _y + getHeight(); }
    virtual void setPos(int x, int y) { widget_move(myCore, x, y); }
    void setPosX(int x) { setPos(x, _y); }
    void setPosY(int y) { setPos(_x, y); }
    virtual void setWidth(int w)  { widget_resize(myCore, w, _h); }
    virtual void setHeight(int h) { widget_resize(myCore, _w, h); }
    void setSize(int w, int h)    { widget_resize(myCore, w, h); }

    virtual bool handleText(char text);
    virtual bool handleKeyDown(StellaKey key, StellaMod mod);
    virtual bool handleKeyUp(StellaKey key, StellaMod mod);
    virtual void handleMouseDown(int x, int y, MouseButton b, int clickCount);
    virtual void handleMouseUp(int x, int y, MouseButton b, int clickCount);
    virtual void handleMouseEntered();
    virtual void handleMouseLeft();
    virtual void handleMouseMoved(int x, int y);
    virtual void handleMouseWheel(int x, int y, int direction);
    virtual bool handleMouseClicks(int x, int y, MouseButton b);
    virtual void handleJoyDown(int stick, int button, bool longPress = false);
    virtual void handleJoyUp(int stick, int button);
    virtual void handleJoyAxis(int stick, JoyAxis axis, JoyDir adir, int button = JOY_CTRL_NONE);
    virtual bool handleJoyHat(int stick, int hat, JoyHatDir hdir, int button = JOY_CTRL_NONE);
    virtual bool handleEvent(Event::Type event);

    virtual void tick();
    void draw() { widget_draw(myCore); }

    void lostFocus() { widget_set_focus(myCore, false); }

    /** Set/clear FLAG_ENABLED */
    virtual void setEnabled(bool e) { widget_enable(myCore, e); }

    bool isEnabled() const          { return _flags & FLAG_ENABLED; }
    bool isHighlighted() const      { return _flags & FLAG_HILITED; }
    bool hasMouseFocus() const      { return _flags & FLAG_MOUSE_FOCUS; }
    int getWidth() const override { return myOps->width ? myOps->width(myCore) : _w; }
    virtual bool wantsFocus() const {
      return myOps->wants_focus ? myOps->wants_focus(myCore) : _flags & FLAG_RETAIN_FOCUS;
    }

    virtual void setID(uInt32 id) { _id = id; }
    uInt32 getID() const  { return _id; }

    const GUI::Font& font() const { return _font; }

    void setTextColor(ColorId color)   { _textcolor = color;   setDirty(); }
    void setTextColorHi(ColorId color) { _textcolorhi = color; setDirty(); }
    void setBGColor(ColorId color)     { _bgcolor = color;     setDirty(); }
    void setBGColorHi(ColorId color)   { _bgcolorhi = color;   setDirty(); }
    void setShadowColor(ColorId color) { myCore->shadow_color = color; setDirty(); }

    void setToolTip(string_view text, Event::Type event1 = Event::Type::NoType,
                    EventMode mode = EventMode::kEmulationMode) {
      setToolTip(text, event1, Event::Type::NoType, mode);
    }
    void setToolTip(string_view text, Event::Type event1, Event::Type event2,
                    EventMode mode = EventMode::kEmulationMode) {
      widget_set_tip(myCore, string{text}.c_str(), event1, event2, static_cast<int>(mode));
    }
    void setToolTip(Event::Type event1, EventMode mode = EventMode::kEmulationMode) {
      setToolTip(event1, Event::Type::NoType, mode);
    }
    void setToolTip(Event::Type event1, Event::Type event2,
                    EventMode mode = EventMode::kEmulationMode) {
      widget_set_tip(myCore, nullptr, event1, event2, static_cast<int>(mode));
    }
    virtual string getToolTip(const Common::Point& pos) const;
    virtual bool changedToolTip(const Common::Point& oldPos,
                                const Common::Point& newPos) const {
      return myOps->tip_changes &&
        myOps->tip_changes(myCore, oldPos.x, oldPos.y, newPos.x, newPos.y);
    }

    virtual void loadConfig();

  protected:
    virtual void drawWidget(bool hilite);

    virtual void receivedFocusWidget() { focusChanged(true); }
    virtual void lostFocusWidget() { focusChanged(false); }

    virtual bool wantsToolTip() const {
      return (myOps->wants_tip ? myOps->wants_tip : widget_default_wants_tip)(myCore);
    }
    virtual bool hasToolTip() const {
      return (myOps->has_tip ? myOps->has_tip : widget_default_has_tip)(myCore);
    }
    string toolTipText() const { return gui_text(myCore->tip); }

    // By default, delegate unhandled commands to the boss
    void handleCommand(CommandSender* sender, int cmd, int data, int id) override;

  private:
    void focusChanged(bool focus) {
      if(myOps->focus_changed)
        myOps->focus_changed(myCore, focus);
    }

  private:
    widget_t* const myCore;
    // What its kind does
    const widget_ops_t* const myOps;

  protected:
    GuiObject* const _boss;
    const GUI::Font& _font;
    int&        _id;
    bool&       _hasFocus;
    const int   _fontWidth;
    int         _lineHeight;
    ColorId&    _bgcolor;
    ColorId&    _bgcolorhi;
    ColorId&    _bgcolorlo;
    ColorId&    _textcolor;
    ColorId&    _textcolorhi;

  private:
    // Following constructors and assignment operators not supported
    Widget() = delete;
    Widget(const Widget&) = delete;
    Widget(Widget&&) = delete;
    Widget& operator=(const Widget&) = delete;
    Widget& operator=(Widget&&) = delete;
};

// For those kinds that are in C and send commands
class CoreWidget : public Widget, public CommandSender
{
  public:
    CoreWidget(GuiObject* boss, const GUI::Font& font, widget_t* core)
      : Widget(boss, font, core), CommandSender(boss) { }

    void setTarget(CommandReceiver* target) override {
      CommandSender::setTarget(target);
      widget()->target = static_cast<GuiObject*>(target)->object();
    }
};

/* StaticTextWidget */
class StaticTextWidget : public CoreWidget
{
  public:
    enum {
      kClickedCmd = TEXT_CLICKED,
      kOpenUrlCmd = TEXT_OPEN_URL
    };

  public:
    StaticTextWidget(GuiObject* boss, const GUI::Font& font,
                     int x, int y, int w, int h,
                     string_view text = "", TextAlign align = TextAlign::Left,
                     ColorId shadowColor = kNone)
      : CoreWidget(boss, font, &text_widget_new(boss->object(), &font.desc(), x, y, w, h,
          string{text}.c_str(), static_cast<text_align>(align), shadowColor)->widget) { }
    StaticTextWidget(GuiObject* boss, const GUI::Font& font,
                     int x, int y,
                     string_view text = "", TextAlign align = TextAlign::Left,
                     ColorId shadowColor = kNone)
      : StaticTextWidget(boss, font, x, y, -1, 0, text, align, shadowColor) { }

    void setCmd(int cmd) { text()->command = cmd; }

    virtual void setValue(int value) { setLabel(std::to_string(value)); }
    void setLabel(string_view label) { text_widget_set(text(), string{label}.c_str()); }
    void setAlign(TextAlign align) { text()->align = static_cast<text_align>(align); setDirty(); }
    string getLabel() const { return gui_text(text()->text); }
    bool isEditable() const { return text()->is_editable; }

    void setLink(size_t start = string::npos, int len = 0, bool underline = false) {
      text_widget_set_link(text(), start, len, underline);
    }
    bool setUrl(string_view url = "", string_view label = "", string_view placeHolder = "") {
      return text_widget_set_url(text(), string{url}.c_str(), string{label}.c_str(),
                                 string{placeHolder}.c_str());
    }
    string getUrl() const { return gui_text(text()->url); }

  protected:
    // For the kinds that begin with a text
    using CoreWidget::CoreWidget;

    text_widget_t* text() const { return reinterpret_cast<text_widget_t*>(widget()); }
};

/* ButtonWidget */
class ButtonWidget : public StaticTextWidget
{
  public:
    ButtonWidget(GuiObject* boss, const GUI::Font& font,
                 int x, int y, int w, int h,
                 string_view label, int cmd = 0, bool repeat = false)
      : ButtonWidget(boss, font, button_new(boss->object(), &font.desc(), x, y, w, h,
          string{label}.c_str(), cmd, repeat)) { }
    ButtonWidget(GuiObject* boss, const GUI::Font& font,
                 int x, int y, int dw,
                 string_view label, int cmd = 0, bool repeat = false)
      : ButtonWidget(boss, font, x, y, font.getStringWidth(label) + dw,
                     font.getLineHeight() + 4, label, cmd, repeat) { }
    ButtonWidget(GuiObject* boss, const GUI::Font& font,
                 int x, int y,
                 string_view label, int cmd = 0, bool repeat = false)
      : ButtonWidget(boss, font, x, y, 20, label, cmd, repeat) { }
    ButtonWidget(GuiObject* boss, const GUI::Font& font,
                 int x, int y, int dw, int dh, const uInt32* bitmap, int bmw, int bmh,
                 int cmd = 0, bool repeat = false)
      : ButtonWidget(boss, font, x, y, dw, dh, icon_t{bitmap, bmw, bmh}, cmd, repeat) { }
    ButtonWidget(GuiObject* boss, const GUI::Font& font,
                 int x, int y, int dw, int dh, const icon_t& icon,
                 int cmd = 0, bool repeat = false)
      : ButtonWidget(boss, font, button_new_icon(boss->object(), &font.desc(), x, y, dw, dh,
          &icon, 0, nullptr, cmd, repeat)) { }
    ButtonWidget(GuiObject* boss, const GUI::Font& font,
                 int x, int y, int w, int h,
                 const icon_t& icon, int bmx, string_view label,
                 int cmd = 0, bool repeat= false)
      : ButtonWidget(boss, font, button_new_icon(boss->object(), &font.desc(), x, y, w, h,
          &icon, bmx, string{label}.c_str(), cmd, repeat)) { }
    // One that is there
    ButtonWidget(GuiObject* boss, const GUI::Font& font, button_t* core)
      : StaticTextWidget(boss, font, &core->text.widget) { }

    /* Sets/changes the button's bitmap **/
    void setBitmap(const uInt32* bitmap, int bmw, int bmh) { setIcon({bitmap, bmw, bmh}); }
    void setIcon(const icon_t& icon) {
      button_set_icon(reinterpret_cast<button_t*>(widget()), &icon);
    }

  protected:
    using StaticTextWidget::StaticTextWidget;
};

/* CheckboxWidget */
class CheckboxWidget : public ButtonWidget
{
  public:
    enum { kCheckActionCmd  = 'CBAC' };
    enum class FillType {
      Normal = CHECKBOX_NORMAL,
      Inactive = CHECKBOX_INACTIVE,
      Circle = CHECKBOX_CIRCLE
    };

  public:
    CheckboxWidget(GuiObject* boss, const GUI::Font& font, int x, int y,
                   string_view label, int cmd = 0)
      : CheckboxWidget(boss, font, checkbox_new(boss->object(), &font.desc(), x, y,
          string{label}.c_str(), cmd)) { }

    void setEditable(bool editable) { checkbox_set_editable(box(), editable); }
    void setFill(FillType type) { checkbox_set_fill(box(), static_cast<checkbox_fill>(type)); }

    void setState(bool state, bool changed = false) { checkbox_set(box(), state, changed); }
    void toggleState()     { setState(!getState()); }
    bool getState() const  { return box()->is_checked; }

    static int boxSize(const GUI::Font& font) { return checkbox_box_size(&font.desc()); }
    static int prefixSize(const GUI::Font& font) { return checkbox_prefix_size(&font.desc()); }

  protected:
    CheckboxWidget(GuiObject* boss, const GUI::Font& font, checkbox_t* core)
      : ButtonWidget(boss, font, &core->button) { }

    checkbox_t* box() const { return reinterpret_cast<checkbox_t*>(widget()); }
};

/* RadioButtonWidget */
class RadioButtonWidget : public CheckboxWidget
{
  public:
    RadioButtonWidget(GuiObject* boss, const GUI::Font& font, int x, int y,
                      string_view label, radio_group_t* group, int cmd = 0)
      : CheckboxWidget(boss, font, &radio_new(boss->object(), &font.desc(), x, y,
          string{label}.c_str(), group, cmd)->checkbox) { }
};

/* SliderWidget */
class SliderWidget : public ButtonWidget
{
  public:
    SliderWidget(GuiObject* boss, const GUI::Font& font,
                 int x, int y, int w, int h,
                 string_view label = "", int labelWidth = 0, int cmd = 0,
                 int valueLabelWidth = 0, string_view valueUnit = "",
                 int valueLabelGap = 0, bool forceLabelSign = false)
      : ButtonWidget(boss, font, &slider_new(boss->object(), &font.desc(), x, y, w, h,
          string{label}.c_str(), labelWidth, cmd, valueLabelWidth, string{valueUnit}.c_str(),
          valueLabelGap, forceLabelSign)->button) { }
    SliderWidget(GuiObject* boss, const GUI::Font& font,
                 int x, int y,
                 string_view label = "", int labelWidth = 0, int cmd = 0,
                 int valueLabelWidth = 0, string_view valueUnit = "",
                 int valueLabelGap = 0, bool forceLabelSign = false)
      : SliderWidget(boss, font, x, y, font.getMaxCharWidth() * 10, font.getLineHeight(),
                     label, labelWidth, cmd, valueLabelWidth, valueUnit, valueLabelGap,
                     forceLabelSign) { }

    void setValue(int value) override { slider_set(slider(), value); }
    int getValue() const { return slider_value(slider()); }

    void setMinValue(int value) { slider_set_min(slider(), value); }
    int  getMinValue() const { return slider()->min; }
    void setMaxValue(int value) { slider_set_max(slider(), value); }
    int  getMaxValue() const { return slider()->max; }
    void setStepValue(int value) { slider_set_step(slider(), value); }
    int  getStepValue() const { return slider()->step; }
    void setValueLabel(string_view valueLabel) {
      slider_set_value_text(slider(), string{valueLabel}.c_str());
    }
    void setValueLabel(int value) { slider_set_value_number(slider(), value); }
    string getValueLabel() const { return gui_text(slider()->value_text); }
    void setValueUnit(string_view valueUnit) {
      slider_set_unit(slider(), string{valueUnit}.c_str());
    }

    void setTickmarkIntervals(int numIntervals) { slider_set_ticks(slider(), numIntervals); }

  private:
    slider_t* slider() const { return reinterpret_cast<slider_t*>(widget()); }
};

/* TimeLineWidget */
class TimeLineWidget : public ButtonWidget
{
  public:
    TimeLineWidget(GuiObject* boss, const GUI::Font& font,
                   int x, int y, int w, int h, string_view label = "", int cmd = 0)
      : ButtonWidget(boss, font, &time_line_new(boss->object(), &font.desc(), x, y, w, h,
          string{label}.c_str(), cmd)->button) { }

    void setValue(int value) override { time_line_set(line(), value); }
    uInt32 getValue() const { return line()->value; }
    void setMinValue(int value) { line()->min = value; }
    void setMaxValue(int value) { line()->max = value; }

    /**
      Steps are not necessarily linear in a timeline, so we need info
      on each interval instead.
    */
    void setStepValues(const IntArray& steps) {
      time_line_set_steps(line(), steps.data(), static_cast<int>(steps.size()));
    }

  private:
    time_line_t* line() const { return reinterpret_cast<time_line_t*>(widget()); }
};

#endif
