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

class FSNode;

#include "Props.hxx"
#include "bspf.hxx"

/**
  The properties of all ROMs (see properties.h), for what is still in C++.

  @author  Stephen Anthony
*/
class PropertiesSet
{
  public:
    PropertiesSet() { properties_set_init(&mySet); }
    ~PropertiesSet() { properties_set_free(&mySet); }

    properties_set_t* core() { return &mySet; }

    void setStore(const store_t* store) { mySet.store = store; }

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

    /**
      Load properties for a specific ROM from a per-ROM properties file,
      if it exists.  In any event, also do some error checking, like making
      sure that the properties have a valid name, etc.

      NOTE: This method is meant to be called only when starting Stella
            and loading a ROM for the first time.  Currently, that means
            only from the ROM launcher or when actually opening the ROM.
            *** FOR ALL OTHER CASES, USE getMD5() ***

      @param rom  The node representing the rom file
      @param md5  The md5 of the property to get
    */
    void loadPerROM(const FSNode& rom, const string& md5);

  private:
    properties_set_t mySet;

  private:
    // Following constructors and assignment operators not supported
    PropertiesSet(const PropertiesSet&) = delete;
    PropertiesSet(PropertiesSet&&) = delete;
    PropertiesSet& operator=(const PropertiesSet&) = delete;
    PropertiesSet& operator=(PropertiesSet&&) = delete;
};

#endif
