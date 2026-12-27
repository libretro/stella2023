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

#ifndef CART_CREATE_H
#define CART_CREATE_H

#include <stddef.h>
#include <stdint.h>

#include <retro_common_api.h>

#include "cartridge.h"
#include "settings.h"

RETRO_BEGIN_DECLS

/* What a cartridge is made from */
typedef struct cart_source
{
   const uint8_t *image;         /* which is copied */
   size_t size;
   const char *path;             /* of the ROM file */
   const char *type;             /* the name of its bankswitch scheme, or "AUTO" */
   settings_t *settings;
   cartridge_memory_t *memory;   /* to be in, or NULL */
   /* Gets what is to be shown to the player, along with 'data' */
   void (*message)(void *data, const char *text);
   void *data;
   /* Of the image; that of the game which was chosen if there are several */
   char md5[33];
   char error[80];               /* why there is no cartridge */
} cart_source_t;

/* Finds out the bankswitch scheme if that isn't given. A file with several
   games yields another one each time. NULL if it isn't possible. */
cartridge_t *cart_create(cart_source_t *source);

RETRO_END_DECLS

#endif /* CART_CREATE_H */
