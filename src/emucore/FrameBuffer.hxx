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
//============================================================================

#ifndef FRAMEBUFFER_HXX
#define FRAMEBUFFER_HXX

class OSystem;
class FBSurface;

#ifdef GUI_SUPPORT
  #include "Font.hxx"
#endif

#include "Rect.hxx"
#include "Variant.hxx"
#include "FrameBufferConstants.hxx"
#include "EventHandlerConstants.hxx"
#include "display.h"
#include "bspf.hxx"

/**
  The display for the C++ code of the dialogs and the debugger: what it does is
  in display.c, and the picture of the TIA in tia_view.c.
*/
class FrameBuffer
{
  public:
    enum UpdateMode {
      NONE = 0,
      REDRAW = DISPLAY_REDRAW,
      RERENDER = DISPLAY_RERENDER
    };

  public:
    explicit FrameBuffer(OSystem& osystem);
    ~FrameBuffer() { display_free(&myCore); }

    display_t* core() { return &myCore; }

    // Throws an exception if there is no video
    void initialize();

    /**
      Create a window.

      @param title        The title of the window
      @param size         The dimensions of what is shown
      @param honourHiDPI  If true, enlarge them for the 'hidpi' setting
    */
    FBInitStatus createDisplay(string_view title, BufferType type,
                               Common::Size size, bool honourHiDPI = true);

    // Not for the emulation, which shows its frames itself
    void update(UpdateMode mode = UpdateMode::NONE) { display_update(&myCore, mode); }
    void setPendingRender() { myCore.is_pending = true; }

    void showTextMessage(string_view message,
                         MessagePosition position = MessagePosition::BottomCenter,
                         bool force = false) {
      display_say_at(&myCore, string{message}.c_str(),
                     static_cast<message_position>(position), force);
    }
    void showGaugeMessage(string_view message, string_view valueText,
                          float value, float minValue = 0.F, float maxValue = 100.F) {
      display_gauge(&myCore, string{message}.c_str(), string{valueText}.c_str(),
                    value, minValue, maxValue);
    }

    // It exists as long as its owners
    shared_ptr<FBSurface> allocateSurface(
      int w,
      int h,
      ScalingInterpolation inter = ScalingInterpolation::none
    );

    // Where the image is in the window, and the whole window
    Common::Rect imageRect() const {
      const video_rect_t& r = myCore.mode.image;
      return Common::Rect(Common::Point(r.x, r.y), r.w, r.h);
    }
    Common::Size screenSize() const {
      return Common::Size(myCore.mode.width, myCore.mode.height);
    }
    Common::Rect screenRect() const { return Common::Rect(screenSize()); }

    // The desktop that a type of window is on, without 'hidpi' scaling
    Common::Size desktopSize(BufferType bufferType) const {
      const display_monitor_t& m =
        myCore.monitors[display_get_monitor(&myCore, static_cast<display_type>(bufferType))];
      return Common::Size(m.width / m.scale, m.height / m.scale);
    }

    // The names of the renderers
    VariantList supportedRenderers() const;

    // In 'hidpi' mode, all surfaces are scaled to 2x normal size
    bool hidpiAllowed() const {
      return myCore.monitors[display_get_monitor(&myCore, DISPLAY_NONE)].can_scale;
    }
    uInt32 hidpiScaleFactor() const { return display_get_scale(&myCore); }

  #ifdef GUI_SUPPORT
    const GUI::Font& font() const { return *myFont; }
    const GUI::Font& infoFont() const { return *myInfoFont; }
    const GUI::Font& smallFont() const { return *mySmallFont; }
    const GUI::Font& launcherFont() const { return *myLauncherFont; }

    /**
      Get the font description from the font name

      @param name  The settings name of the font

      @return  The description of the font
    */
    static FontDesc getFontDesc(string_view name);
  #endif

    bool fullScreen() const { return video_is_fullscreen(&myCore.video); }
    void clear() { video_clear(&myCore.video); }

  private:
    static display_host_t makeHost(OSystem& osystem);

  #ifdef GUI_SUPPORT
    void setupFonts();
  #endif

  private:
    // The parent system for the framebuffer
    OSystem& myOSystem;

    display_t myCore{};

  #ifdef GUI_SUPPORT
    // The font object to use for the normal in-game GUI
    unique_ptr<GUI::Font> myFont;

    // The info font object to use for the normal in-game GUI
    unique_ptr<GUI::Font> myInfoFont;

    // The font object to use when space is very limited
    unique_ptr<GUI::Font> mySmallFont;

    // The font object to use for the ROM launcher
    unique_ptr<GUI::Font> myLauncherFont;
  #endif

    string myBezelPath;

  private:
    // Following constructors and assignment operators not supported
    FrameBuffer() = delete;
    FrameBuffer(const FrameBuffer&) = delete;
    FrameBuffer(FrameBuffer&&) = delete;
    FrameBuffer& operator=(const FrameBuffer&) = delete;
    FrameBuffer& operator=(FrameBuffer&&) = delete;
};

#endif
