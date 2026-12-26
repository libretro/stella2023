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

#ifndef MEDIA_FACTORY_HXX
#define MEDIA_FACTORY_HXX

#include "bspf.hxx"
#if defined(SDL_SUPPORT)
  #include "SDL_lib.hxx"
#endif

#include "Settings.hxx"
#if defined(RETRON77)
  #include "settings_r77.h"
#elif defined(BSPF_MACOS)
  extern "C" {
    int stellaMain(int argc, char* argv[]);
  }
#endif

/**
  This class deals with what comes from the library that is used for video,
  sound and input.

  As of SDL2, this code is greatly simplified.  However, it remains here
  in case we ever have multiple backend implementations again (should
  not be necessary since SDL2 covers this nicely).

  @author  Stephen Anthony
*/
class MediaFactory
{
  public:
    static unique_ptr<Settings> createSettings()
    {
      auto settings = make_unique<Settings>();

    #ifdef RETRON77
      settings_r77_init(settings->core());
    #endif
      return settings;
    }

    static void cleanUp()
    {
    #if defined(SDL_SUPPORT)
      SDL_Quit();
    #endif
    }

    static string backendName()
    {
    #if defined(SDL_SUPPORT)
      return SDLVersion();
    #else
      return "Custom backend";
    #endif
    }

    static bool supportsURL()
    {
    #if defined(SDL_SUPPORT)
      return SDLSupportsURL();
    #else
      return false;
    #endif
    }

    static bool openURL(const string& url)
    {
    #if defined(SDL_SUPPORT)
      return SDLOpenURL(url);
    #else
      return false;
    #endif
    }

  private:
    // Following constructors and assignment operators not supported
    MediaFactory() = delete;
    MediaFactory(const MediaFactory&) = delete;
    MediaFactory(MediaFactory&&) = delete;
    MediaFactory& operator=(const MediaFactory&) = delete;
    MediaFactory& operator=(MediaFactory&&) = delete;
};

#endif
