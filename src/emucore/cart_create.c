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

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bankswitch.h"
#include "cart_create.h"
#include "cart_mvc.h"
#include "logger.h"
#include "md5_text.h"
#include "rom_detect.h"

#define KB(n) ((size_t)(n) * 1024)

/* Files with several games of the same size */
typedef struct multicart
{
   enum bankswitch_type type;
   unsigned games;
   size_t max_size;              /* of a game, which has at least 2K */
} multicart_t;

static const multicart_t multicarts[] = {
   { BS_2IN1,   2,   KB(32) },
   { BS_4IN1,   4,   KB(16) },
   { BS_8IN1,   8,   KB(8)  },
   { BS_16IN1,  16,  KB(8)  },
   { BS_32IN1,  32,  KB(4)  },
   { BS_64IN1,  64,  KB(4)  },
   { BS_128IN1, 128, KB(4)  }
};

static const multicart_t *find_multicart(enum bankswitch_type type)
{
   unsigned i;

   for (i = 0; i < sizeof(multicarts) / sizeof(multicarts[0]); i++)
      if (multicarts[i].type == type)
         return &multicarts[i];
   return NULL;
}

/* Always the same for a ROM. A part of the MD5 that doesn't fit an int counts
   as 0, on which the random numbers of the cartridges have always relied. */
static uint32_t seed_from_md5(const char *md5)
{
   int i;
   uint32_t seed = 0;

   for (i = 0; i < 4 && strlen(md5) >= 32; i++)
   {
      char part[9];
      unsigned long value;

      memcpy(part, md5 + i * 8, 8);
      part[8] = '\0';
      value   = strtoul(part, NULL, 16);
      if (value <= 0x7fffffffUL)
         seed ^= (uint32_t)value;
   }
   return seed;
}

static cartridge_t *fail(cart_source_t *source, const char *why, enum bankswitch_type type)
{
   sprintf(source->error, "%.40s '%.20s'", why, bankswitch_list[type].name);
   return NULL;
}

/* The next game, or the one before, and what is needed for it */
static const uint8_t *choose_game(cart_source_t *source, const multicart_t *multicart,
                                  size_t size, enum bankswitch_type *type, unsigned *number)
{
   const uint8_t *image;
   const bool previous = settings_get_bool(source->settings, "romloadprev");

   *number = (unsigned)(settings_get_int(source->settings, "romloadcount") + (previous ? -1 : 1))
      % multicart->games;
   settings_set_int(source->settings, "romloadcount", (int)*number);

   image = source->image + *number * size;
   md5_text(image, size, source->md5);

   /* TODO: allow using ROM properties instead of autodetect only */
   if (size <= KB(2))
      *type = BS_2K;
   else if (size >= KB(8))
      *type = rom_detect_bankswitch(image, size);
   else
      *type = BS_4K;
   return image;
}

cartridge_t *cart_create(cart_source_t *source)
{
   cartridge_t *cart;
   const multicart_t *multicart;
   const char *detected      = "";
   const uint8_t *image      = source->image;
   size_t size               = source->size;
   unsigned number           = 0;
   enum bankswitch_type type = bankswitch_from_extension(source->path);
   enum bankswitch_type game;

   source->error[0] = '\0';

   /* The extension of the file wins */
   if (type == BS_AUTO)
      type = bankswitch_from_name(source->type);

   /* For information about the ROM, look at the image in any case */
   if (type == BS_AUTO || settings_get_bool(source->settings, "rominfo"))
   {
      const enum bankswitch_type found = rom_detect_bankswitch(image, size);

      if (type != BS_AUTO && type != found)
      {
         char text[80];

         sprintf(text, "Auto-detection not consistent: %.20s, %.20s",
               bankswitch_list[type].name, bankswitch_list[found].name);
         logger_error(text);
      }
      type     = found;
      detected = "*";
   }

   game = type;
   if ((multicart = find_multicart(type)))
   {
      size /= multicart->games;
      if (size * multicart->games != source->size || size < KB(2) ||
            size > multicart->max_size || (size & (size - 1)))
         return fail(source, "Invalid cart size for type", type);
      image = choose_game(source, multicart, size, &game, &number);
   }

   if (!cartridge_ops_for(game))
      return fail(source, "No support for type", game);

   if (!(cart = cartridge_new(game)))
   {
      strcpy(source->error, "Out of memory");
      return NULL;
   }
   cartridge_init(cart, seed_from_md5(source->md5), source->settings,
         source->message, source->data);
   if (!cart->ops->setup(cart, image, size) ||
         (game == BS_MVC && !cart_mvc_set_path((cart_mvc_t*)cart, source->path)))
   {
      cartridge_delete(cart);
      strcpy(source->error, "Out of memory");
      return NULL;
   }

   cart->image_type = type;
   if (multicart)
      sprintf(cart->game, " [G%u]", (number & 0xff) + 1);
   sprintf(cart->about, "%.20s%s%s (%u%s%s%.20s) ", bankswitch_list[type].name, detected,
         cart->game, (unsigned)(size < KB(1) ? size : size / KB(1)), size < KB(1) ? "B" : "K",
         multicart && game != BS_2K && game != BS_4K ? " " : "",
         multicart && game != BS_2K && game != BS_4K ? bankswitch_list[game].name : "");
   return cart;
}
