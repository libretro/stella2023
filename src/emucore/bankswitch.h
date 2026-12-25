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

#ifndef BANKSWITCH_H
#define BANKSWITCH_H

#include <stddef.h>

#include <retro_common_api.h>

/*
  The bankswitch schemes: their names and descriptions, the image sizes
  each can have, and the file extensions that name them.
*/

RETRO_BEGIN_DECLS

enum bankswitch_type
{
   BS_AUTO, BS_03E0, BS_0840, BS_0FA0, BS_2IN1, BS_4IN1,
   BS_8IN1, BS_16IN1, BS_32IN1, BS_64IN1, BS_128IN1, BS_2K,
   BS_3E, BS_3EX, BS_3EP, BS_3F, BS_4A50, BS_4K,
   BS_4KSC, BS_AR, BS_BF, BS_BFSC, BS_BUS, BS_CDF,
   BS_CM, BS_CTY, BS_CV, BS_DF, BS_DFSC, BS_DPC,
   BS_DPCP, BS_E0, BS_E7, BS_EF, BS_EFSC, BS_F0,
   BS_F4, BS_F4SC, BS_F6, BS_F6SC, BS_F8, BS_F8SC,
   BS_FA, BS_FA2, BS_FC, BS_FE, BS_GL, BS_MDM,
   BS_MVC, BS_SB, BS_TVBOY, BS_UA, BS_UASW, BS_WD,
   BS_WDSW, BS_X07,
#ifdef CUSTOM_ARM
   BS_CUSTOM,
#endif
   BS_NUM_SCHEMES,
   BS_NUM_MULTI = BS_128IN1 - BS_2IN1 + 1
};

/* A size that doesn't limit anything */
#define BANKSWITCH_ANY_SIZE 0

typedef struct bankswitch_info
{
   const char *name;
   const char *desc;
   size_t min_size;
   size_t max_size;
} bankswitch_info_t;

extern const bankswitch_info_t bankswitch_list[BS_NUM_SCHEMES];

/* The scheme with this name, in any case, or BS_AUTO */
enum bankswitch_type bankswitch_from_name(const char *name);

/* The extension of a ROM file name, inside 'path', or NULL if 'path' doesn't
   end in one */
const char *bankswitch_rom_extension(const char *path);

/* The scheme the extension of a file name stands for, BS_AUTO if it tells
   nothing */
enum bankswitch_type bankswitch_from_extension(const char *path);

RETRO_END_DECLS

#endif
