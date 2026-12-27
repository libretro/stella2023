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

#include <string.h>

#include <string/stdstring.h>

#include "bankswitch.h"

typedef struct bankswitch_extension
{
   const char *name;
   enum bankswitch_type type;
} bankswitch_extension_t;

const bankswitch_info_t bankswitch_list[BS_NUM_SCHEMES] = {
   { "AUTO",   "Auto-detect" },
   { "03E0",   "03E0 (8K Braz. Parker Bros)" },
   { "0840",   "0840 (8K EconoBanking)" },
   { "0FA0",   "0FA0 (8K Fotomania)" },
   { "2IN1",   "2in1 Multicart (4-64K)" },
   { "4IN1",   "4in1 Multicart (8-64K)" },
   { "8IN1",   "8in1 Multicart (16-64K)" },
   { "16IN1",  "16in1 Multicart (32-128K)" },
   { "32IN1",  "32in1 Multicart (64/128K)" },
   { "64IN1",  "64in1 Multicart (128/256K)" },
   { "128IN1", "128in1 Multicart (256/512K)" },
   { "2K",     "2K (32-2048 bytes Atari)" },
   { "3E",     "3E (Tigervision, 32K RAM)" },
   { "3EX",    "3EX (Tigervision, 256K RAM)" },
   { "3E+",    "3E+ (TJ modified 3E)" },
   { "3F",     "3F (512K Tigervision)" },
   { "4A50",   "4A50 (64K 4A50 + RAM)" },
   { "4K",     "4K (4K Atari)" },
   { "4KSC",   "4KSC (CPUWIZ 4K + RAM)" },
   { "AR",     "AR (Supercharger)" },
   { "BF",     "BF (CPUWIZ 256K)" },
   { "BFSC",   "BFSC (CPUWIZ 256K + RAM)" },
   { "BUS",    "BUS (Experimental)" },
   { "CDF",    "CDF (Chris, Darrell, Fred)" },
   { "CM",     "CM (SpectraVideo CompuMate)" },
   { "CTY",    "CTY (CDW - Chetiry)" },
   { "CV",     "CV (Commavid extra RAM)" },
   { "DF",     "DF (CPUWIZ 128K)" },
   { "DFSC",   "DFSC (CPUWIZ 128K + RAM)" },
   { "DPC",    "DPC (Pitfall II)" },
   { "DPC+",   "DPC+ (Enhanced DPC)" },
   { "E0",     "E0 (8K Parker Bros)" },
   { "E7",     "E7 (8-16K M Network)" },
   { "EF",     "EF (64K H. Runner)" },
   { "EFSC",   "EFSC (64K H. Runner + RAM)" },
   { "F0",     "F0 (Dynacom Megaboy)" },
   { "F4",     "F4 (32K Atari)" },
   { "F4SC",   "F4SC (32K Atari + RAM)" },
   { "F6",     "F6 (16K Atari)" },
   { "F6SC",   "F6SC (16K Atari + RAM)" },
   { "F8",     "F8 (8K Atari)" },
   { "F8SC",   "F8SC (8K Atari + RAM)" },
   { "FA",     "FA (CBS RAM Plus)" },
   { "FA2",    "FA2 (CBS RAM Plus 24-32K)" },
   { "FC",     "FC (32K Amiga)" },
   { "FE",     "FE (8K Activision)" },
   { "GL",     "GL (GameLine Master Module)" },
   { "MDM",    "MDM (Menu Driven Megacart)" },
   { "MVC",    "MVC (Movie Cart)" },
   { "SB",     "SB (128-256K SUPERbank)" },
   { "TVBOY",  "TV Boy (512K)" },
   { "UA",     "UA (8K UA Ltd.)" },
   { "UASW",   "UASW (8K UA swapped banks)" },
   { "WD",     "WD (Pink Panther)" },
   { "WDSW",   "WDSW (Pink Panther, bad)" },
   { "X07",    "X07 (64K AtariAge)" }
#ifdef CUSTOM_ARM
   ,{ "CUSTOM",  "CUSTOM (ARM)" }
#endif
};

static const bankswitch_extension_t extensions[] = {
   /* Extensions that tell nothing about the scheme */
   { "a26",   BS_AUTO },
   { "bin",   BS_AUTO },
   { "rom",   BS_AUTO },
   { "cu",    BS_AUTO },
   /* The schemes; those that UnoCart and HarmonyCart know have the same
      name there */
   { "03E",   BS_03E0 },
   { "03E0",  BS_03E0 },
   { "084",   BS_0840 },
   { "0840",  BS_0840 },
   { "0FA",   BS_0FA0 },
   { "0FA0",  BS_0FA0 },
   { "2N1",   BS_2IN1 },
   { "4N1",   BS_4IN1 },
   { "8N1",   BS_8IN1 },
   { "16N",   BS_16IN1 },
   { "16N1",  BS_16IN1 },
   { "32N",   BS_32IN1 },
   { "32N1",  BS_32IN1 },
   { "64N",   BS_64IN1 },
   { "64N1",  BS_64IN1 },
   { "128",   BS_128IN1 },
   { "128N1", BS_128IN1 },
   { "2K",    BS_2K },
   { "3E",    BS_3E },
   { "3EX",   BS_3EX },
   { "3EP",   BS_3EP },
   { "3E+",   BS_3EP },
   { "3F",    BS_3F },
   { "4A5",   BS_4A50 },
   { "4A50",  BS_4A50 },
   { "4K",    BS_4K },
   { "4KS",   BS_4KSC },
   { "4KSC",  BS_4KSC },
   { "AR",    BS_AR },
   { "BF",    BS_BF },
   { "BFS",   BS_BFSC },
   { "BFSC",  BS_BFSC },
   { "BUS",   BS_BUS },
   { "CDF",   BS_CDF },
   { "CM",    BS_CM },
   { "CTY",   BS_CTY },
   { "CV",    BS_CV },
   { "DF",    BS_DF },
   { "DFS",   BS_DFSC },
   { "DFSC",  BS_DFSC },
   { "DPC",   BS_DPC },
   { "DPP",   BS_DPCP },
   { "DPCP",  BS_DPCP },
   { "E0",    BS_E0 },
   { "E7",    BS_E7 },
   { "E78",   BS_E7 },
   { "E78K",  BS_E7 },
   { "EF",    BS_EF },
   { "EFS",   BS_EFSC },
   { "EFSC",  BS_EFSC },
   { "F0",    BS_F0 },
   { "F4",    BS_F4 },
   { "F4S",   BS_F4SC },
   { "F4SC",  BS_F4SC },
   { "F6",    BS_F6 },
   { "F6S",   BS_F6SC },
   { "F6SC",  BS_F6SC },
   { "F8",    BS_F8 },
   { "F8S",   BS_F8SC },
   { "F8SC",  BS_F8SC },
   { "FA",    BS_FA },
   { "FA2",   BS_FA2 },
   { "FC",    BS_FC },
   { "FE",    BS_FE },
   { "GL",    BS_GL },
   { "MDM",   BS_MDM },
   { "MVC",   BS_MVC },
   { "SB",    BS_SB },
   { "TVB",   BS_TVBOY },
   { "TVBOY", BS_TVBOY },
   { "UA",    BS_UA },
   { "UASW",  BS_UASW },
   { "WD",    BS_WD },
   { "WDSW",  BS_WDSW },
   { "X07",   BS_X07 }
};

static const bankswitch_extension_t *find_extension(const char *path)
{
   size_t i;
   const char *dot = strrchr(path, '.');

   if (dot)
      for (i = 0; i < sizeof(extensions) / sizeof(extensions[0]); i++)
         if (string_is_equal_case_insensitive(dot + 1, extensions[i].name))
            return &extensions[i];

   return NULL;
}

enum bankswitch_type bankswitch_from_name(const char *name)
{
   int i;

   for (i = 0; i < BS_NUM_SCHEMES; i++)
      if (string_is_equal_case_insensitive(name, bankswitch_list[i].name))
         return (enum bankswitch_type)i;

   return BS_AUTO;
}

enum bankswitch_type bankswitch_from_extension(const char *path)
{
   const bankswitch_extension_t *found = find_extension(path);

   return found ? found->type : BS_AUTO;
}
