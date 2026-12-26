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

#include <formats/image.h>
#include <formats/rpng.h>

#include "file_lend.h"
#include "image_text.h"

#include "OSystem.hxx"
#include "Console.hxx"
#include "FrameBuffer.hxx"
#include "FBSurface.hxx"
#include "Props.hxx"
#include "version.h"
#include "PNGLibrary.hxx"

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
PNGLibrary::PNGLibrary(OSystem& osystem)
  : myOSystem{osystem}
{
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void PNGLibrary::loadImage(const string& filename, video_surface_t& surface,
                           VariantList& metaData)
{
  file_lend file;
  rpng_t* png = nullptr;

  const auto cleanup = [&]() {
    rpng_free(png);
    file_lend_close(&file);
  };
  const auto loadImageERROR = [&](const char* s) {
    cleanup();
    throw runtime_error(s);
  };

  if(!file_lend_open(&file, filename.c_str()))
    throw runtime_error("No image found");

  png = rpng_alloc();
  if(!png)
    loadImageERROR("Couldn't allocate memory for PNG image");

  // The file is only read from, and stays where it is until we're done
  if(!rpng_set_buf_ptr(png, const_cast<uInt8*>(file.data), file.size) ||
     !rpng_start(png))
    loadImageERROR("Unknown format in PNG image");
  rpng_set_raw_colour(png, true);

  // Read PNG header info
  while(rpng_iterate_image(png)) { }

  rpng_info info{};
  if(!rpng_is_valid(png) || !rpng_get_info(png, &info))
    loadImageERROR("Unknown format in PNG image");

  try
  {
    // First determine if we need to resize the surface
    if((static_cast<int>(info.width) > surface.image.width ||
        static_cast<int>(info.height) > surface.image.height) &&
       !video_surface_resize(&surface, info.width, info.height))
      throw std::bad_alloc();

    // Read the meta data we got
    metaData.clear();
    png_text_read(file.data, file.size,
      [](void* user, const char* key, const char* text, size_t len) {
        VarList::push_back(*static_cast<VariantList*>(user), key,
                           string_view{text, len});
      }, &metaData);
  }
  catch(...)
  {
    cleanup();
    throw;
  }

  // Decode the entire image in one go, directly into the surface
  surface.image.is_changed = true;

  void* pixels{nullptr};
  unsigned width{0}, height{0};
  int result = IMAGE_PROCESS_ERROR;
  if(rpng_set_output(png, surface.image.pixels, surface.image.width))
    do
      result = rpng_process_image(png, &pixels, file.size, &width, &height, false);
    while(result == IMAGE_PROCESS_NEXT);

  if(result != IMAGE_PROCESS_END)
    loadImageERROR("Error decoding the PNG image");
  cleanup();

  // The source dimensions are set here; the destination dimensions are
  // set by whoever owns the surface
  surface.src = {0, 0, static_cast<int>(info.width), static_cast<int>(info.height)};
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void PNGLibrary::saveImage(const string& filename, const VariantList& metaData)
{
  const display_t* const display = myOSystem.frameBuffer().core();
  const video_rect_t& image = display->mode.image;
  const video_rect_t rect = {
    video_scale_x(&display->video, image.x), video_scale_y(&display->video, image.y),
    video_scale_x(&display->video, image.w), video_scale_y(&display->video, image.h)
  };
  const size_t width = rect.w, height = rect.h;

  // Get framebuffer pixel data (we get ARGB format)
  if(width * height > mySnapBufferSize)
  {
    mySnapBuffer.reset();
    mySnapBufferSize = 0;
    mySnapBuffer.reset(new uInt32[width * height]);
    mySnapBufferSize = width * height;
  }
  video_read_pixels(&display->video, mySnapBuffer.get(), width * 4, &rect);

  // And save the image
  saveImageToDisk(filename, mySnapBuffer.get(), width, width, height, metaData);

  // Only continuous snapshots have a use for the buffer after this
  if(!continuousSnapEnabled())
  {
    mySnapBuffer.reset();
    mySnapBufferSize = 0;
  }
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void PNGLibrary::saveImage(const string& filename, const surface_t& surface,
                           const Common::Rect& rect, const VariantList& metaData)
{
  // Do we want the entire surface or just a section?
  size_t x = 0, y = 0, width = surface.width, height = surface.height;
  if(!rect.empty())
  {
    x = std::min<size_t>(rect.x(), width);
    y = std::min<size_t>(rect.y(), height);
    width = std::min<size_t>(rect.w(), width - x);
    height = std::min<size_t>(rect.h(), height - y);
  }

  // The encoder reads the surface where it is
  saveImageToDisk(filename, surface.pixels + y * surface.width + x, surface.width,
                  width, height, metaData);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void PNGLibrary::saveImageToDisk(const string& filename, const uInt32* pixels,
  size_t pitch, size_t width, size_t height, const VariantList& metaData)
{
  intfstream_t* out = file_create(filename.c_str());
  if(!out)
    throw runtime_error("ERROR: Couldn't create snapshot file");

  bool ok = width > 0 && height > 0 &&
    rpng_save_image_stream_fmt(reinterpret_cast<const uInt8*>(pixels), out,
      static_cast<unsigned>(width), static_cast<unsigned>(height),
      static_cast<int>(pitch * 4), RPNG_PIXFMT_XRGB8888, nullptr);

  // Write meta data
  if(ok && !metaData.empty())
  {
    ok = png_text_begin(out);
    for(const auto& [key, value]: metaData)
    {
      const string& text = value.toString();
      ok = ok && png_text_append(out, key.c_str(), text.data(), text.size());
    }
    ok = ok && png_text_end(out);
  }

  ok = intfstream_close(out) == 0 && ok;
  free(out);
  if(!ok)
    throw runtime_error("ERROR: Couldn't write snapshot file");
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void PNGLibrary::updateTime(uInt64 time)
{
  if(++mySnapCounter % mySnapInterval == 0)
    takeSnapshot(static_cast<uInt32>(time) >> 10);  // not quite milliseconds, but close enough
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void PNGLibrary::toggleContinuousSnapshots(bool perFrame)
{
  if(mySnapInterval == 0)
  {
    ostringstream buf;
    uInt32 interval = myOSystem.settings().getInt("ssinterval");
    if(perFrame)
    {
      buf << "Enabling snapshots every frame";
      interval = 1;
    }
    else
    {
      buf << "Enabling snapshots in " << interval << " second intervals";
      interval *= static_cast<uInt32>(myOSystem.frameRate());
    }
    myOSystem.frameBuffer().showTextMessage(buf.str());
    setContinuousSnapInterval(interval);
  }
  else
  {
    ostringstream buf;
    buf << "Disabling snapshots, generated "
      << (mySnapCounter / mySnapInterval)
      << " files";
    myOSystem.frameBuffer().showTextMessage(buf.str());
    setContinuousSnapInterval(0);
  }
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void PNGLibrary::setContinuousSnapInterval(uInt32 interval)
{
  mySnapInterval = interval;
  mySnapCounter = 0;

  if(interval == 0)
  {
    mySnapBuffer.reset();
    mySnapBufferSize = 0;
  }
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void PNGLibrary::takeSnapshot(uInt32 number)
{
  if(!myOSystem.hasConsole())
    return;

  // Figure out the correct snapshot name
  string filename;
  const string sspath = myOSystem.snapshotSaveDir().getPath() +
      (myOSystem.settings().getString("snapname") != "int"
        ? myOSystem.romFile().getNameWithExt("")
        : string{myOSystem.console().properties().get(PROP_CART_NAME)});

  // Check whether we want multiple snapshots created
  if(number > 0)
  {
    ostringstream buf;
    buf << sspath << "_" << std::hex << std::setw(8) << std::setfill('0')
        << number << ".png";
    filename = buf.str();
  }
  else if(!myOSystem.settings().getBool("sssingle"))
  {
    // Determine if the file already exists, checking each successive filename
    // until one doesn't exist
    filename = sspath + ".png";
    const FSNode node(filename);
    if(node.exists())
    {
      ostringstream buf;
      for(uInt32 i = 1; ;++i)
      {
        buf.str("");
        buf << sspath << "_" << i << ".png";
        const FSNode next(buf.str());
        if(!next.exists())
          break;
      }
      filename = buf.str();
    }
  }
  else
    filename = sspath + ".png";

  // Some text fields to add to the PNG snapshot
  VariantList metaData;
  ostringstream version;
  VarList::push_back(metaData, "Title", "Snapshot");
  version << "Stella " << STELLA_VERSION << " (Build " << STELLA_BUILD << ") ["
          << BSPF::ARCH << "]";
  VarList::push_back(metaData, "Software", version.str());
  const string name{(myOSystem.settings().getString("snapname") == "int")
      ? myOSystem.console().properties().get(PROP_CART_NAME)
      : string_view{myOSystem.romFile().getName()}};
  VarList::push_back(metaData, "ROM Name", name);
  VarList::push_back(metaData, "ROM MD5", myOSystem.console().properties().get(PROP_CART_MD5));

  display_t* const display = myOSystem.frameBuffer().core();
  char effects[256];
  tia_view_describe(display, effects, sizeof(effects));
  VarList::push_back(metaData, "TV Effects", effects);

  // Now create a PNG snapshot
  string message = "Snapshot saved";
  if(myOSystem.settings().getBool("ss1x"))
  {
    surface_t surface;

    try
    {
      if(!tia_view_copy(display, &surface))
        throw runtime_error("Not enough memory for the snapshot");
      PNGLibrary::saveImage(filename, surface, Common::Rect(), metaData);
    }
    catch(const runtime_error& e)
    {
      message = e.what();
    }
    surface_free(&surface);
  }
  else
  {
    // Make sure we have a 'clean' image, with no onscreen messages
    display_enable_messages(display, false);
    tia_view_render_snapshot(display);

    try
    {
      PNGLibrary::saveImage(filename, metaData);
    }
    catch(const runtime_error& e)
    {
      message = e.what();
    }

    // Re-enable old messages
    display_enable_messages(display, true);
  }
  myOSystem.frameBuffer().showTextMessage(message);
}

#endif  // IMAGE_SUPPORT
