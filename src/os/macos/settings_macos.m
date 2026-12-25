/*============================================================================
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
//==========================================================================*/

#import <Cocoa/Cocoa.h>

#include "settings_macos.h"

void settings_macos_read(void (*found)(void *data, const char *key, const char *value),
                         void *data)
{
   @autoreleasepool
   {
      NSString *bundle_id      = [[NSBundle mainBundle] bundleIdentifier];
      NSUserDefaults *defaults = [NSUserDefaults standardUserDefaults];
      NSArray *keys            = [[defaults persistentDomainForName:bundle_id] allKeys];
      NSEnumerator *all        = [keys objectEnumerator];
      NSString *key;

      while ((key = [all nextObject]) != nil)
      {
         NSString *value = [defaults stringForKey:key];

         if (value != nil)
            found(data, [key UTF8String], [value UTF8String]);
      }
   }
}
