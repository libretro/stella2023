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

#ifndef STORE_H
#define STORE_H

#include <boolean.h>

#include <retro_common_api.h>

RETRO_BEGIN_DECLS

struct settings;
struct properties;

/**
  Where settings, ROM properties and high scores stay between two runs.
  Without one ('store_t*' is NULL) they are gone with the program.
*/
typedef struct store
{
   void *data;

   void (*load_settings)(void *data, struct settings *settings);
   bool (*save_settings)(void *data, const struct settings *settings);
   bool (*save_setting)(void *data, const char *key, const char *value);

   /* False if there are none for that ROM. */
   bool (*load_properties)(void *data, const char *md5, struct properties *properties);
   /* Under the MD5 that is part of them. */
   bool (*save_properties)(void *data, const struct properties *properties);
   void (*remove_properties)(void *data, const char *md5);

   /* The text saved for a variation of a ROM, to be freed, or NULL. */
   char *(*load_scores)(void *data, const char *md5, int variation);
   bool (*save_scores)(void *data, const char *md5, int variation, const char *text);

   void (*close)(void *data);
} store_t;

RETRO_END_DECLS

#endif /* STORE_H */
