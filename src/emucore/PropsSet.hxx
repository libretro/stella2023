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

#ifndef PROPERTIES_SET_HXX
#define PROPERTIES_SET_HXX

#include "Props.hxx"
#include "bspf.hxx"

/**
  The properties of all ROMs (see properties.h), for what is still in C++.

  @author  Stephen Anthony
*/
class PropertiesSet
{
  public:
    /**
      One that belongs to somebody else. This is why there may be no other member.
    */
    static PropertiesSet& of(properties_set_t* core) { return *reinterpret_cast<PropertiesSet*>(core); }

    properties_set_t* core() { return &mySet; }

    /**
      Get the properties of the ROM with the given MD5, or the defaults (and
      false) if there are none.

      @param useDefaults  Only look at the built-in properties
    */
    bool getMD5(const string& md5, Properties& properties, bool useDefaults = false) const {
      return properties_set_find(&mySet, md5.c_str(), properties.core(), useDefaults);
    }

    /**
      Insert the properties into the set, and replace those that are there.

      @param save  Whether they go to the store, or are only for now
    */
    void insert(const Properties& properties, bool save = true) {
      properties_set_insert(&mySet, properties.core(), save);
    }

  private:
    properties_set_t mySet;

  private:
    // Following constructors and assignment operators not supported
    PropertiesSet() = delete;
    PropertiesSet(const PropertiesSet&) = delete;
    PropertiesSet(PropertiesSet&&) = delete;
    PropertiesSet& operator=(const PropertiesSet&) = delete;
    PropertiesSet& operator=(PropertiesSet&&) = delete;
};

static_assert(sizeof(PropertiesSet) == sizeof(properties_set_t));

#endif
