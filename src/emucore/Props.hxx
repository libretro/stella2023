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

#ifndef PROPERTIES_HXX
#define PROPERTIES_HXX

#include "bspf.hxx"
#include "properties.h"

/**
  The properties of a ROM (see properties.h), for what is still in C++.

  @author  Bradford W. Mott
*/
class Properties
{
  public:
    Properties() { properties_init(&myProperties); }
    ~Properties() { properties_free(&myProperties); }
    Properties(const Properties& other) : Properties() {
      properties_copy(&myProperties, &other.myProperties);
    }
    Properties& operator=(const Properties& other) {
      properties_copy(&myProperties, &other.myProperties);
      return *this;
    }

    /**
      One that belongs to somebody else. This is why there may be no other member.
    */
    static Properties& of(properties_t* core) { return *reinterpret_cast<Properties*>(core); }

    properties_t* core()             { return &myProperties; }
    const properties_t* core() const { return &myProperties; }

    /**
      Get a value, which is lent until this property is set again, and ends
      with a zero.
    */
    string_view get(property prop) const { return properties_get(&myProperties, prop); }

    void set(property prop, const char* value)   { properties_set(&myProperties, prop, value); }
    void set(property prop, const string& value) { set(prop, value.c_str()); }
    void set(property prop, string_view value)   { set(prop, string{value}); }

    void setDefaults()         { properties_clear(&myProperties); }
    void reset(property prop)  { properties_reset(&myProperties, prop); }

    bool operator==(const Properties& other) const {
      return properties_equal(&myProperties, &other.myProperties);
    }
    bool operator!=(const Properties& other) const { return !(*this == other); }

  private:
    properties_t myProperties;
};

static_assert(sizeof(Properties) == sizeof(properties_t));

#endif
