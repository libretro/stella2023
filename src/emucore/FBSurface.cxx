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

#include "FBSurface.hxx"

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
FBSurface::FBSurface(video_t* video, int width, int height, ScalingInterpolation inter)
{
  if(!video_surface_init(&myCore, video, width, height, static_cast<video_scaling>(inter)))
    throw std::bad_alloc();
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void FBSurface::resize(int width, int height)
{
  if(!video_surface_resize(&myCore, width, height))
    throw std::bad_alloc();
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
text_style_t FBSurface::textStyle(ColorId color, TextAlign align, int deltax,
                                  bool useEllipsis, ColorId shadowColor,
                                  size_t linkStart, size_t linkLen, bool underline)
{
  text_style_t style;

  style.color = color;
  style.shadow = shadowColor;
  style.link_color = kTextColorLink;
  style.align = static_cast<text_align>(align);
  style.scroll = deltax;
  style.has_ellipsis = useEllipsis;
  style.is_underlined = underline;
  style.link_start = linkStart;
  style.link_length = linkLen;
  return style;
}
