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

#ifndef FBSURFACE_HXX
#define FBSURFACE_HXX

#include "Font.hxx"
#include "FrameBufferConstants.hxx"
#include "Rect.hxx"
#include "video_sdl.h"
#include "bspf.hxx"

/**
  A surface for the C++ code of the dialogs, the debugger and the picture: see
  surface.h for how it is drawn to, and video_sdl.h for how it is shown.

  'src' is the part of its pixels which is shown, and 'dst' where it is in the
  window (possibly scaled).
*/
class FBSurface
{
  public:
    FBSurface(video_t* video, int width, int height, ScalingInterpolation inter);
    ~FBSurface() { video_surface_free(&myCore); }

    // One that is C, for as long as it exists
    static FBSurface& of(video_surface_t& core) {
      static_assert(sizeof(FBSurface) == sizeof(video_surface_t));
      return reinterpret_cast<FBSurface&>(core);
    }

    video_surface_t& core() { return myCore; }
    const surface_t& image() const { return myCore.image; }

    // The pixels, and how many of them there are from one line to the next
    void basePtr(uInt32*& pixels, uInt32& pitch) {
      myCore.image.is_changed = true;
      pixels = myCore.image.pixels;
      pitch = myCore.image.width;
    }
    void basePtr(const uInt32*& pixels, uInt32& pitch) const {
      pixels = myCore.image.pixels;
      pitch = myCore.image.width;
    }

    void line(int x, int y, int x2, int y2, ColorId color) {
      surface_draw_line(&myCore.image, x, y, x2, y2, color);
    }
    void hLine(int x, int y, int x2, ColorId color) {
      surface_draw_hline(&myCore.image, x, y, x2, color);
    }
    void vLine(int x, int y, int y2, ColorId color) {
      surface_draw_vline(&myCore.image, x, y, y2, color);
    }
    void fillRect(int x, int y, int w, int h, ColorId color) {
      surface_fill(&myCore.image, x, y, w, h, color);
    }
    void box(int x, int y, int w, int h, ColorId colorA, ColorId colorB) {
      surface_draw_box(&myCore.image, x, y, w, h, colorA, colorB);
    }
    void frameRect(int x, int y, int w, int h, ColorId color,
                   FrameStyle style = FrameStyle::Solid) {
      surface_draw_frame(&myCore.image, x, y, w, h, color, style == FrameStyle::Dashed);
    }
    void drawBitmap(const uInt32* bitmap, int x, int y, ColorId color, int h = 8) {
      surface_draw_bitmap(&myCore.image, bitmap, x, y, color, h, h);
    }
    void drawBitmap(const uInt32* bitmap, int x, int y, ColorId color, int w, int h) {
      surface_draw_bitmap(&myCore.image, bitmap, x, y, color, w, h);
    }
    void drawPixels(const uInt32* data, int x, int y, int numpixels) {
      surface_draw_pixels(&myCore.image, data, x, y, numpixels);
    }
    void drawChar(const GUI::Font& font, uInt8 c, int x, int y, ColorId color,
                  ColorId shadowColor = kNone) {
      surface_draw_char(&myCore.image, &font.desc(), c, x, y, color, shadowColor);
    }

    /**
      Draw as many lines of text as there is room for.

      @param w            The width of the string area
      @param h            The height of the string area
      @param deltax       The horizontal scroll offset
      @param useEllipsis  Whether to use '...' when the string is too long
      @param linkStart    The start position of a link in the string
      @param linkLen      The length of this link
      @param underline    Whether to underline it

      @return  Number of lines drawn
    */
    int drawString(const GUI::Font& font, string_view s, int x, int y, int w, int h,
                   ColorId color, TextAlign align = TextAlign::Left,
                   int deltax = 0, bool useEllipsis = true, ColorId shadowColor = kNone,
                   size_t linkStart = string::npos, size_t linkLen = 0,
                   bool underline = false) {
      const text_style_t style = textStyle(color, align, deltax, useEllipsis, shadowColor,
                                           linkStart, linkLen, underline);
      return surface_draw_lines(&myCore.image, &font.desc(), s.data(), s.size(),
                                x, y, w, h, &style);
    }

    /**
      The same for a single line.

      @return  x coordinate of the end of the string
    */
    int drawString(const GUI::Font& font, string_view s, int x, int y, int w,
                   ColorId color, TextAlign align = TextAlign::Left,
                   int deltax = 0, bool useEllipsis = true, ColorId shadowColor = kNone,
                   size_t linkStart = string::npos, size_t linkLen = 0,
                   bool underline = false) {
      const text_style_t style = textStyle(color, align, deltax, useEllipsis, shadowColor,
                                           linkStart, linkLen, underline);
      return surface_draw_text(&myCore.image, &font.desc(), s.data(), s.size(),
                               x, y, w, &style);
    }

    // The alpha is 0-100%
    void setBlending(bool enable, uInt32 alpha) {
      myCore.is_blended = enable;
      myCore.alpha = alpha;
    }
    bool isBlended() const { return myCore.is_blended; }
    uInt32 blendAlpha() const { return myCore.alpha; }

    uInt32 width() const { return myCore.image.width; }
    uInt32 height() const { return myCore.image.height; }

    Common::Rect srcRect() const { return toRect(myCore.src); }
    Common::Rect dstRect() const { return toRect(myCore.dst); }
    void setSrcPos(int x, int y) {
      myCore.image.is_changed |= x != myCore.src.x || y != myCore.src.y;
      myCore.src.x = x;  myCore.src.y = y;
    }
    void setSrcSize(int w, int h) { myCore.src.w = w;  myCore.src.h = h; }
    void setDstPos(int x, int y)  { myCore.dst.x = x;  myCore.dst.y = y; }
    void setDstSize(int w, int h) { myCore.dst.w = w;  myCore.dst.h = h; }
    void setDstRect(const Common::Rect& r) {
      setDstPos(r.x(), r.y());
      setDstSize(r.w(), r.h());
    }

    // If it isn't visible, it is not rendered under any circumstances
    void setVisible(bool visible) { myCore.is_hidden = !visible; }

    // From coordinates of the window to those of this surface
    void translateCoords(Int32& x, Int32& y) const {
      x = (x - myCore.dst.x) / (myCore.dst.w / myCore.src.w);
      y = (y - myCore.dst.y) / (myCore.dst.h / myCore.src.h);
    }

    // Returns true if rendering actually occurred
    bool render() { return video_surface_render(&myCore); }

    void invalidate() { invalidateRect(0, 0, width(), height()); }
    void invalidateRect(int x, int y, int w, int h) {
      surface_clear(&myCore.image, x, y, w, h);
    }

    void resize(int width, int height);
    void setScalingInterpolation(ScalingInterpolation inter) {
      myCore.scaling = static_cast<video_scaling>(inter);
    }

  private:
    static Common::Rect toRect(const video_rect_t& r) {
      return Common::Rect(r.x, r.y, r.x + r.w, r.y + r.h);
    }
    static text_style_t textStyle(ColorId color, TextAlign align, int deltax,
                                  bool useEllipsis, ColorId shadowColor,
                                  size_t linkStart, size_t linkLen, bool underline);

  private:
    video_surface_t myCore{};

    // Following constructors and assignment operators not supported
    FBSurface() = delete;
    FBSurface(const FBSurface&) = delete;
    FBSurface(FBSurface&&) = delete;
    FBSurface& operator=(const FBSurface&) = delete;
    FBSurface& operator=(FBSurface&&) = delete;
};

#endif
