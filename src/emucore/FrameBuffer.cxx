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

#include "bspf.hxx"

#include "DialogContainer.hxx"
#include "EventHandler.hxx"
#include "OSystem.hxx"
#include "PNGLibrary.hxx"
#include "Settings.hxx"
#include "sound.h"
#include "state_manager.h"

#include "FBSurface.hxx"
#include "FrameBuffer.hxx"

#ifdef GUI_SUPPORT
  #include "Font.hxx"
  #include "StellaFont.hxx"
  #include "ConsoleMediumFont.hxx"
  #include "ConsoleMediumBFont.hxx"
  #include "StellaMediumFont.hxx"
  #include "StellaLargeFont.hxx"
  #include "Stella12x24tFont.hxx"
  #include "Stella14x28tFont.hxx"
  #include "Stella16x32tFont.hxx"
  #include "ConsoleFont.hxx"
#endif

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
FrameBuffer::FrameBuffer(OSystem& osystem)
  : myOSystem{osystem}
{
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void FrameBuffer::initialize()
{
  const display_host_t host = makeHost(myOSystem);

  if(!display_init(&myCore, myOSystem.settings().core(), &host))
    throw runtime_error("ERROR: Couldn't initialize SDL video");
#ifdef GUI_SUPPORT
  setupFonts();
#endif
}

namespace {
  OSystem& osystem(void* data) { return *static_cast<OSystem*>(data); }
} // namespace

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
display_host_t FrameBuffer::makeHost(OSystem& os)
{
  display_host_t h{};

  h.data = &os;
  h.audio_settings = &os.audioSettings();
  h.states = os.states();

  h.state = [] (void* data) {
    return osystem(data).hasEventHandler()
      ? osystem(data).eventHandler().core()->state : EVENT_STATE_NONE;
  };
  h.console = [] (void* data) { return osystem(data).consoleCore(); };
  h.pause_sound = [] (void* data, bool pause) {
    return sound_pause(osystem(data).sound(), pause);
  };
  h.reopen = [] (void* data) { osystem(data).createFrameBuffer(); };
  h.end_playback = [] (void* data) {
    osystem(data).eventHandler().enterMenuMode(EventHandlerState::TIMEMACHINE);
  };
  h.load_palette = [] (void* data, palette_t* palette) {
    if(!osystem(data).checkUserPalette(true))
      return;
    try
    {
      ByteBuffer in;
      const size_t size = osystem(data).paletteFile().read(in);
      palette_load_user(palette, in.get(), size);
    }
    catch(...) { }
  };
  h.bezel_directory = [] (void* data) {
    string& path = osystem(data).frameBuffer().myBezelPath;

    path = osystem(data).bezelDir().getPath();
    return path.c_str();
  };

#ifdef IMAGE_SUPPORT
  h.take_snapshot = [] (void* data) { osystem(data).png().takeSnapshot(); };
  h.load_image = [] (void* data, const char* path, video_surface_t* surface) {
    try
    {
      VariantList metaData;

      osystem(data).png().loadImage(path, *surface, metaData);
      return true;
    }
    catch(const std::exception&) { return false; }
  };
#else
  h.take_snapshot = [] (void*) { };
  h.load_image = [] (void*, const char*, video_surface_t*) { return false; };
#endif

#ifdef GUI_SUPPORT
  h.update_dialogs = [] (void* data) {
    DialogContainer& overlay = osystem(data).eventHandler().overlay();

    overlay.tick();
    return overlay.needsRedraw();
  };
  h.draw_dialogs = [] (void* data, bool all) {
    osystem(data).eventHandler().overlay().draw(all);
  };
  h.render_dialogs = [] (void* data) { osystem(data).eventHandler().overlay().render(); };
  h.can_resize_dialogs = [] (void* data) {
    return osystem(data).eventHandler().overlay().baseDialogIsActive();
  };
#else
  h.update_dialogs = [] (void*) { return false; };
  h.draw_dialogs = [] (void*, bool) { };
  h.render_dialogs = [] (void*) { };
  h.can_resize_dialogs = [] (void*) { return true; };
#endif
  return h;
}

#ifdef GUI_SUPPORT
// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void FrameBuffer::setupFonts()
{
  double minZoom = 2.;

  ////////////////////////////////////////////////////////////////////
  // Create fonts to draw text
  // NOTE: the logic determining appropriate font sizes is done here,
  //       so that the UI classes can just use the font they expect,
  //       and not worry about it
  //       This logic should also take into account the size of the
  //       framebuffer, and try to be intelligent about font sizes
  //       We can probably add ifdefs to take care of corner cases,
  //       but that means we've failed to abstract it enough ...
  ////////////////////////////////////////////////////////////////////

  // This font is used in a variety of situations when a really small
  // font is needed; we let the specific widget/dialog decide when to
  // use it
  mySmallFont = make_unique<GUI::Font>(GUI::stellaDesc); // 6x10

  if(myOSystem.settings().getBool("minimal_ui"))
  {
    // The general font used in all UI elements
    myFont = make_unique<GUI::Font>(GUI::stella12x24tDesc);           // 12x24
    // The info font used in all UI elements
    myInfoFont = make_unique<GUI::Font>(GUI::stellaLargeDesc);        // 10x20
  }
  else
  {
    constexpr int NUM_FONTS = 7;
    const FontDesc FONT_DESC[NUM_FONTS] = {
      GUI::consoleDesc, GUI::consoleMediumDesc, GUI::stellaMediumDesc,
      GUI::stellaLargeDesc, GUI::stella12x24tDesc, GUI::stella14x28tDesc,
      GUI::stella16x32tDesc};
    const string_view dialogFont = myOSystem.settings().getString("dialogfont");
    const FontDesc fd = getFontDesc(dialogFont);

    // The general font used in all UI elements
    myFont = make_unique<GUI::Font>(fd);                                //  default: 9x18
    // The info font used in all UI elements,
    //  automatically determined aiming for 1 / 1.4 (~= 18 / 13) size
    int fontIdx = 0;
    for(int i = 0; i < NUM_FONTS; ++i)
    {
      if(fd.height <= FONT_DESC[i].height * 1.4)
      {
        fontIdx = i;
        break;
      }
    }
    myInfoFont = make_unique<GUI::Font>(FONT_DESC[fontIdx]);            //  default 8x13

    // Determine minimal zoom level based on the default font
    //  So what fits with default font should fit for any font.
    //  However, we have to make sure all Dialogs are sized using the fontsize.
    const int zoom_h = (fd.height * 4 * 2) / GUI::stellaMediumDesc.height;
    const int zoom_w = (fd.maxwidth * 4 * 2) / GUI::stellaMediumDesc.maxwidth;
    // round to 25% steps, >= 200%
    minZoom = std::max(std::max(zoom_w, zoom_h) / 4., 2.);
  }

  // The font used by the ROM launcher
  const string_view lf = myOSystem.settings().getString("launcherfont");

  myLauncherFont = make_unique<GUI::Font>(getFontDesc(lf));       //  8x13

  display_set_fonts(&myCore, &myFont->desc(), &myInfoFont->desc(), minZoom);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
FontDesc FrameBuffer::getFontDesc(string_view name)
{
  if(name == "small")
    return GUI::consoleDesc;        //  8x13
  else if(name == "low_medium")
    return GUI::consoleMediumBDesc; //  9x15
  else if(name == "medium")
    return GUI::stellaMediumDesc;   //  9x18
  else if(name == "large" || name == "large10")
    return GUI::stellaLargeDesc;    // 10x20
  else if(name == "large12")
    return GUI::stella12x24tDesc;   // 12x24
  else if(name == "large14")
    return GUI::stella14x28tDesc;   // 14x28
  else // "large16"
    return GUI::stella16x32tDesc;   // 16x32
}
#endif

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
FBInitStatus FrameBuffer::createDisplay(string_view title, BufferType type,
                                        Common::Size size, bool honourHiDPI)
{
  switch(display_open(&myCore, string{title}.c_str(), static_cast<display_type>(type),
                      size.w, size.h, honourHiDPI))
  {
    case DISPLAY_OK:         return FBInitStatus::Success;
    case DISPLAY_TOO_LARGE:  return FBInitStatus::FailTooLarge;
    default:                 return FBInitStatus::FailNotSupported;
  }
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
shared_ptr<FBSurface> FrameBuffer::allocateSurface(int w, int h, ScalingInterpolation inter)
{
  return make_shared<FBSurface>(&myCore.video, w, h, inter);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
VariantList FrameBuffer::supportedRenderers() const
{
  VariantList l;

  for(int i = 0; i < myCore.video.num_renderers; ++i)
    VarList::push_back(l, myCore.video.renderers[i].label, myCore.video.renderers[i].name);
  return l;
}
