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

#include "FSNode.hxx"
#include "PropsSet.hxx"
#include "logger.h"

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void PropertiesSet::loadPerROM(const FSNode& rom, const string& md5)
{
  Properties props;

  // First, does this ROM have a per-ROM properties entry?
  // If so, load it into the database
  const FSNode propsNode(rom.getPathWithExt(".pro"));
  if(propsNode.exists())
  {
    try
    {
      ByteBuffer image;
      const size_t size = propsNode.read(image);
      const char* text = reinterpret_cast<const char*>(image.get());

      properties_read(props.core(), &text, text + size);
      insert(props, false);
    }
    catch(const runtime_error& err)
    {
      logger_error(err.what());
    }
  }

  // Next, make sure we have a valid md5 and name
  bool toInsert = false;
  if(!getMD5(md5, props))
  {
    props.set(PROP_CART_MD5, md5);
    toInsert = true;
  }
  if(toInsert || props.get(PROP_CART_NAME).empty())
  {
    props.set(PROP_CART_NAME, rom.getNameWithExt(""));
    toInsert = true;
  }

  // Finally, insert properties if any info was missing
  if(toInsert)
    insert(props, false);
}
