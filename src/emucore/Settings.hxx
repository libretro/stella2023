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

#ifndef SETTINGS_HXX
#define SETTINGS_HXX

#include "Variant.hxx"
#include "bspf.hxx"
#include "settings.h"

/**
  The settings (see settings.h), for what is still in C++.

  @author  Stephen Anthony
*/
class Settings
{
  public:
    Settings() {
      if(!settings_init(&mySettings))
        throw std::bad_alloc();
    }
    ~Settings() { settings_free(&mySettings); }

    settings_t* core()             { return &mySettings; }
    const settings_t* core() const { return &mySettings; }

    /**
      Get the value assigned to the specified key.  A text is lent until this
      setting is set again, and ends with a zero.
    */
    string_view getString(const char* key) const { return settings_get(&mySettings, key); }
    int getInt(const char* key) const     { return settings_get_int(&mySettings, key); }
    float getFloat(const char* key) const {
      return static_cast<float>(settings_get_double(&mySettings, key));
    }
    bool getBool(const char* key) const   { return settings_get_bool(&mySettings, key); }
    Common::Size getSize(const char* key) const   { return Common::Size(getString(key)); }
    Common::Point getPoint(const char* key) const { return Common::Point(getString(key)); }

    string_view getString(const string& key) const { return getString(key.c_str()); }
    int getInt(const string& key) const     { return getInt(key.c_str()); }
    float getFloat(const string& key) const { return getFloat(key.c_str()); }
    bool getBool(const string& key) const   { return getBool(key.c_str()); }
    Common::Point getPoint(const string& key) const { return getPoint(key.c_str()); }

    /**
      Set the value associated with the specified key.
    */
    void setValue(const char* key, const Variant& value) {
      settings_set(&mySettings, key, value.toCString());
    }
    void setValue(const string& key, const Variant& value) {
      setValue(key.c_str(), value);
    }

  private:
    settings_t mySettings;

  private:
    // Following constructors and assignment operators not supported
    Settings(const Settings&) = delete;
    Settings(Settings&&) = delete;
    Settings& operator=(const Settings&) = delete;
    Settings& operator=(Settings&&) = delete;
};

#endif
