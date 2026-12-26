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
#include "Settings.hxx"
#include "FBSurface.hxx"
#include "FrameBuffer.hxx"
#ifdef GUI_SUPPORT
  #include "Font.hxx"
                  #endif

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
FrameBuffer::FrameBuffer(display_t* core)
  : myCore{*core}
{
#ifdef GUI_SUPPORT
  setupFonts();
#endif
}

#ifdef GUI_SUPPORT
// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void FrameBuffer::setupFonts()
{
  const settings_t* const settings = myCore.settings;
  const font_desc_t* font = &gui_fonts[FONT_STELLA_12X24];
  const font_desc_t* infoFont = &gui_fonts[FONT_STELLA_LARGE];
  double minZoom = 2.;

  if(!settings_get_bool(settings, "minimal_ui"))
  {
    const font_desc_t* const standard = &gui_fonts[FONT_STELLA_MEDIUM];

    font = font_by_name(settings_get(settings, "dialogfont"));
    infoFont = font_for_info(font);

    // What fits with the standard font fits with any other, in steps of 25%
    const int zoom_h = (font->height * 4 * 2) / standard->height;
    const int zoom_w = (font->maxwidth * 4 * 2) / standard->maxwidth;
    minZoom = std::max(std::max(zoom_w, zoom_h) / 4., 2.);
  }
  myFont = make_unique<GUI::Font>(*font);
  myInfoFont = make_unique<GUI::Font>(*infoFont);
  mySmallFont = make_unique<GUI::Font>(GUI::stellaDesc);
  myLauncherFont = make_unique<GUI::Font>(*font_by_name(settings_get(settings, "launcherfont")));

  display_set_fonts(&myCore, font, infoFont, minZoom);
}
#endif

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
display_status FrameBuffer::createDisplay(string_view title, BufferType type,
                                          Common::Size size, bool honourHiDPI)
{
  return display_open(&myCore, string{title}.c_str(), static_cast<display_type>(type),
                      size.w, size.h, honourHiDPI);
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
