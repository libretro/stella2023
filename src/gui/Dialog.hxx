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

#ifndef DIALOG_HXX
#define DIALOG_HXX

class OSystem;
class DialogContainer;
class TabWidget;
class CommandSender;

#include "FBSurface.hxx"
#include "Widget.hxx"
#include "GuiObject.hxx"
#include "StellaKeys.hxx"
#include "EventHandlerConstants.hxx"
#include "gui_dialog.h"
#include "bspf.hxx"

/**
  This is the base class for all dialog boxes that are still C++; what they do
  if it isn't overridden is in gui_dialog.c.

  @author  Stephen Anthony
*/
class Dialog : public GuiObject
{
  friend struct DialogBridge;

  public:
    // Current Stella mode
    enum class AppMode { launcher, emulator, debugger };

    using RenderCallback = std::function<void()>;

    Dialog(OSystem& instance, DialogContainer& parent,
           int x = 0, int y = 0, int w = 0, int h = 0);
    Dialog(OSystem& instance, DialogContainer& parent, const GUI::Font& font,
           string_view title = "", int x = 0, int y = 0, int w = 0, int h = 0);
    ~Dialog() override;

    dialog_t* core() const { return myCore; }

    void clear() { dialog_clear(myCore); }
    void open()  { dialog_open(myCore); }
    void close() { dialog_close(myCore); }

    virtual void setPosition() { dialog_default_place(myCore); }
    virtual void drawDialog()  { dialog_default_draw(myCore); }
    virtual void loadConfig()  { }
    virtual void saveConfig()  { }
    virtual void setDefaults() { }

    void redraw(bool force = false) { dialog_redraw(myCore, force); }

    virtual void tick() { dialog_default_tick(myCore); }

    void addFocusWidget(Widget* w) override;
    int addToFocusList(const WidgetArray& list) override;
    int addToFocusList(const WidgetArray& list, const TabWidget* w, int tabId);
    void addBGroupToFocusList(const WidgetArray& list);
    void addTabWidget(TabWidget* w);
    void addDefaultWidget(ButtonWidget* w) { setButton(_defaultWidget, myCore->default_button, w); }
    void addExtraWidget(ButtonWidget* w)   { setButton(_extraWidget, myCore->extra_button, w); }
    void addOKWidget(ButtonWidget* w)      { setButton(_okWidget, myCore->ok_button, w); }
    void addCancelWidget(ButtonWidget* w)  { setButton(_cancelWidget, myCore->cancel_button, w); }
    void setFocus(const Widget* w) { dialog_set_focus(myCore, w ? w->widget() : nullptr); }

    /** Returns the base surface associated with this dialog. */
    FBSurface& surface() const { return FBSurface::of(myCore->surface); }

    /**
      This method is called each time the dialog is rendered.
      It is called *after* the dialog has been rendered, so it can be
      used to render another surface on top of it, among other things.
    */
    void addRenderCallback(const RenderCallback& callback) { _renderCallback = callback; }

    void setTitle(string_view title) { dialog_set_title(myCore, string{title}.c_str()); }

    /**
      Determine the maximum width/height of a dialog based on the minimum
      allowable bounds, also taking into account the current window size.
      Currently scales the width/height to 95% of allowable area when possible.

      NOTE: This method is meant to be used for dynamic, resizeable dialogs.
            That is, those that can change size during a program run, and
            *have* to take the current window size into account.

      @param w  The resulting width to use for the dialog
      @param h  The resulting height to use for the dialog

      @return  True if the dialog fits in the current window (scaled to 90%)
               False if the dialog is smaller than the current window, and
               has to be scaled down
    */
    bool getDynamicBounds(uInt32& w, uInt32& h) const;

    /**
      Checks if the dialogs fits into the actual sizes.

      @param w  The resulting width to use for the dialog
      @param h  The resulting height to use for the dialog

      @return  True if the dialog should be resized
    */
    bool shouldResize(uInt32& w, uInt32& h) const;

    // The text that is shown for the widget at the mouse
    void hideToolTip() { tip_hide(&myCore->tip); }
    void setToolTipFont(const GUI::Font& font) { tip_set_font(&myCore->tip, &font.desc()); }

    int lineHeight() const { return _font.getLineHeight(); }
    int fontHeight() const { return _font.getFontHeight(); }
    int fontWidth() const { return _font.getMaxCharWidth(); }
    int buttonHeight() const { return dialog_button_height(myCore); }
    int buttonWidth(string_view label) const {
      return dialog_button_width(myCore, string{label}.c_str());
    }
    int buttonGap() const { return dialog_button_gap(myCore); }
    int hBorder() const { return dialog_h_border(myCore); }
    int vBorder() const { return dialog_v_border(myCore); }
    int vGap() const { return dialog_v_gap(myCore); }
    int indent() const { return dialog_indent(myCore); }

  protected:
    enum {
      kHelpCmd = GUI_COMMAND_HELP
    };

    virtual void handleText(char text) { dialog_default_text(myCore, text); }
    virtual void handleKeyDown(StellaKey key, StellaMod modifiers, bool repeated = false) {
      dialog_default_key_down(myCore, key, modifiers, repeated);
    }
    virtual void handleKeyUp(StellaKey key, StellaMod modifiers) {
      dialog_default_key_up(myCore, key, modifiers);
    }
    virtual void handleMouseDown(int x, int y, MouseButton b, int clickCount) {
      dialog_default_mouse_down(myCore, x, y, static_cast<mouse_button>(b), clickCount);
    }
    virtual void handleMouseUp(int x, int y, MouseButton b, int clickCount) {
      dialog_default_mouse_up(myCore, x, y, static_cast<mouse_button>(b), clickCount);
    }
    virtual void handleMouseWheel(int x, int y, int direction) {
      dialog_default_mouse_wheel(myCore, x, y, direction);
    }
    virtual void handleMouseMoved(int x, int y) { dialog_default_mouse_moved(myCore, x, y); }
    virtual bool handleMouseClicks(int x, int y, MouseButton b) {
      return dialog_default_mouse_repeats(myCore, x, y, static_cast<mouse_button>(b));
    }
    virtual void handleJoyDown(int stick, int button, bool longPress = false) {
      dialog_default_joy_down(myCore, stick, button, longPress);
    }
    virtual void handleJoyUp(int stick, int button) {
      dialog_default_joy_up(myCore, stick, button);
    }
    virtual void handleJoyAxis(int stick, JoyAxis axis, JoyDir adir, int button = JOY_CTRL_NONE) {
      dialog_default_joy_axis(myCore, stick, static_cast<int>(axis), static_cast<int>(adir), button);
    }
    virtual bool handleJoyHat(int stick, int hat, JoyHatDir hdir, int button = JOY_CTRL_NONE) {
      return dialog_default_joy_hat(myCore, stick, hat, static_cast<int>(hdir), button);
    }
    virtual void handleEvent(Event::Type event) {}
    void handleCommand(CommandSender* sender, int cmd, int data, int id) override {
      dialog_default_command(myCore, cmd, data, id);
    }
    virtual Event::Type getJoyAxisEvent(int stick, JoyAxis axis, JoyDir adir, int button) {
      return static_cast<Event::Type>(dialog_default_axis_event(myCore, stick,
        static_cast<int>(axis), static_cast<int>(adir), button));
    }

    // To the widget that has the focus; returns whether it was for it
    bool sendToFocus(Event::Type event) {
      return myCore->focused && widget_event(myCore->focused, event);
    }
    bool sendToFocus(StellaKey key, StellaMod mod) {
      return myCore->focused && widget_key_down(myCore->focused, key, mod);
    }

    void addOKBGroup(WidgetArray& wid, const GUI::Font& font,
                     string_view okText = "OK",
                     int buttonWidth = 0);

    void addOKCancelBGroup(WidgetArray& wid, const GUI::Font& font,
                           string_view okText = "OK",
                           string_view cancelText = "Cancel",
                           bool focusOKButton = true,
                           int buttonWidth = 0);

    void addDefaultsOKCancelBGroup(WidgetArray& wid, const GUI::Font& font,
                                   string_view okText = "OK",
                                   string_view cancelText = "Cancel",
                                   string_view defaultsText = "Defaults",
                                   bool focusOKButton = true) {
      addDefaultsExtraOKCancelBGroup(wid, font, "", 0, okText, cancelText, defaultsText,
                                     focusOKButton);
    }

    void addDefaultsExtraOKCancelBGroup(WidgetArray& wid, const GUI::Font& font,
                                        string_view extraText, int extraCmd,
                                        string_view okText = "OK",
                                        string_view cancelText = "Cancel",
                                        string_view defaultsText = "Defaults",
                                        bool focusOKButton = true);

    void processCancelWithoutWidget(bool state = true) { myCore->can_cancel = state; }
    virtual void processCancel() { close(); }

    // Doesn't darken the dialog below
    void setNoShading() { myCore->has_no_shade = true; }

    /** Define the size (allowed) for the dialog. */
    void setSize(uInt32 w, uInt32 h, uInt32 max_w, uInt32 max_h) {
      dialog_set_size(myCore, w, h, max_w, max_h);
    }
    void positionAt(uInt32 pos) { dialog_place_at(myCore, pos); }

    virtual bool repeatEnabled() { return true; }

  private:
    static void setButton(ButtonWidget*& button, widget_t*& core, ButtonWidget* w) {
      button = w;
      core = w ? w->widget() : nullptr;
    }
    // C++ widgets for the buttons that were made
    ButtonWidget* wrap(const GUI::Font& font, widget_t* core);
    void wrapButtons(WidgetArray& wid, const GUI::Font& font, widget_list_t& list);

  private:
    dialog_t* const myCore;
    RenderCallback _renderCallback;

  protected:
    const GUI::Font& _font;

    ButtonWidget* _defaultWidget{nullptr};
    ButtonWidget* _extraWidget{nullptr};
    ButtonWidget* _okWidget{nullptr};
    ButtonWidget* _cancelWidget{nullptr};

    int& _th;

  private:
    // Following constructors and assignment operators not supported
    Dialog() = delete;
    Dialog(const Dialog&) = delete;
    Dialog(Dialog&&) = delete;
    Dialog& operator=(const Dialog&) = delete;
    Dialog& operator=(Dialog&&) = delete;
};

#endif
