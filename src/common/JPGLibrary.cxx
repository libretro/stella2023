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

#ifdef IMAGE_SUPPORT

#include <retro_endianness.h>

#include "file_lend.h"

#include "OSystem.hxx"
#include "FBSurface.hxx"
#include "tinyexif_lib.hxx"

#include "JPGLibrary.hxx"

namespace {
  // Where the decoder's rows go; called from C, so nothing may be thrown
  bool jpgSize(void* user, unsigned width, unsigned height)
  {
    auto& surface = *static_cast<FBSurface*>(user);
    try
    {
      // First determine if we need to resize the surface
      if(width > surface.width() || height > surface.height())
        surface.resize(width, height);
      return true;
    }
    catch(...) { return false; }
  }

  uInt8* jpgRow(void* user, unsigned y)
  {
    uInt32 *s_buf{nullptr}, s_pitch{0};
    static_cast<const FBSurface*>(user)->basePtr(s_buf, s_pitch);
    return reinterpret_cast<uInt8*>(s_buf + static_cast<size_t>(y) * s_pitch);
  }
} // namespace

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
JPGLibrary::JPGLibrary(OSystem&)
  : myDecoder{rjpeg_alloc()}
{
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
JPGLibrary::~JPGLibrary()
{
  rjpeg_free(myDecoder);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void JPGLibrary::loadImage(const string& filename, FBSurface& surface,
                           VariantList& metaData)
{
  file_lend file;
  if(!file_lend_open(&file, filename.c_str()))
    throw runtime_error("No image found");

  // Decode the entire image in one go, directly into the surface
  const rjpeg_rows rows = { jpgSize, jpgRow, nullptr, &surface };
  unsigned width{0}, height{0};
  if(!rjpeg_decode_rows(myDecoder, file.data, file.size, false, &rows,
                        &width, &height))
  {
    file_lend_close(&file);
    throw runtime_error("Error decoding the JPG image");
  }

#ifdef MSB_FIRST
  // Rows are BGRA bytes, while the surface holds ARGB words
  uInt32 *s_buf{nullptr}, s_pitch{0};
  surface.basePtr(s_buf, s_pitch);
  for(uInt32 y = 0; y < height; ++y, s_buf += s_pitch)
    for(uInt32 x = 0; x < width; ++x)
      s_buf[x] = SWAP32(s_buf[x]);
#endif

  // Read the meta data we got
  try
  {
    readMetaData(file.data, file.size, metaData);
  }
  catch(...)
  {
    file_lend_close(&file);
    throw;
  }
  file_lend_close(&file);

  // The source dimensions are set here; the destination dimensions are
  // set by whoever owns the surface
  surface.setSrcPos(0, 0);
  surface.setSrcSize(width, height);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void JPGLibrary::readMetaData(const uInt8* data, size_t size,
                              VariantList& metaData)
{
  metaData.clear();

  // parse image EXIF metadata
  const TinyEXIF::EXIFInfo imageEXIF(data, static_cast<unsigned>(size));
  if(imageEXIF.Fields)
  {
    // For now we only read the image description
    if(!imageEXIF.ImageDescription.empty())
      VarList::push_back(metaData, "ImageDescription", imageEXIF.ImageDescription);
  }
}

#endif  // IMAGE_SUPPORT
