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
   { "AUTO",   "Auto-detect",                          0,              0 },
   { "03E0",   "03E0 (8K Braz. Parker Bros)",   8 * 1024,       8 * 1024 },
   { "0840",   "0840 (8K EconoBanking)",        8 * 1024,       8 * 1024 },
   { "0FA0",   "0FA0 (8K Fotomania)",           8 * 1024,       8 * 1024 },
   { "2IN1",   "2in1 Multicart (4-64K)",        4 * 1024,      64 * 1024 },
   { "4IN1",   "4in1 Multicart (8-64K)",        8 * 1024,      64 * 1024 },
   { "8IN1",   "8in1 Multicart (16-64K)",      16 * 1024,      64 * 1024 },
   { "16IN1",  "16in1 Multicart (32-128K)",    32 * 1024,     128 * 1024 },
   { "32IN1",  "32in1 Multicart (64/128K)",    64 * 1024,     128 * 1024 },
   { "64IN1",  "64in1 Multicart (128/256K)",  128 * 1024,     256 * 1024 },
   { "128IN1", "128in1 Multicart (256/512K)", 256 * 1024,     512 * 1024 },
   { "2K",     "2K (32-2048 bytes Atari)",             0,       4 * 1024 },
   { "3E",     "3E (Tigervision, 32K RAM)",     8 * 1024,     512 * 1024 },
   { "3EX",    "3EX (Tigervision, 256K RAM)",   8 * 1024,     512 * 1024 },
   { "3E+",    "3E+ (TJ modified 3E)",          8 * 1024,      64 * 1024 },
   { "3F",     "3F (512K Tigervision)",         8 * 1024,     512 * 1024 },
   { "4A50",   "4A50 (64K 4A50 + RAM)",        64 * 1024,      64 * 1024 },
   { "4K",     "4K (4K Atari)",                 4 * 1024,       4 * 1024 },
   { "4KSC",   "4KSC (CPUWIZ 4K + RAM)",        4 * 1024,       4 * 1024 },
   { "AR",     "AR (Supercharger)",             6 * 1024,      33 * 1024 },
   { "BF",     "BF (CPUWIZ 256K)",            256 * 1024,     256 * 1024 },
   { "BFSC",   "BFSC (CPUWIZ 256K + RAM)",    256 * 1024,     256 * 1024 },
   { "BUS",    "BUS (Experimental)",           32 * 1024,      32 * 1024 },
   { "CDF",    "CDF (Chris, Darrell, Fred)",   32 * 1024,     512 * 1024 },
   { "CM",     "CM (SpectraVideo CompuMate)",  16 * 1024,      16 * 1024 },
   { "CTY",    "CTY (CDW - Chetiry)",          32 * 1024,      32 * 1024 },
   { "CV",     "CV (Commavid extra RAM)",              0,       4 * 1024 },
   { "DF",     "DF (CPUWIZ 128K)",            128 * 1024,     128 * 1024 },
   { "DFSC",   "DFSC (CPUWIZ 128K + RAM)",    128 * 1024,     128 * 1024 },
   { "DPC",    "DPC (Pitfall II)",             10 * 1024,      11 * 1024 },
   { "DPC+",   "DPC+ (Enhanced DPC)",          16 * 1024,      64 * 1024 },
   { "E0",     "E0 (8K Parker Bros)",           8 * 1024,       8 * 1024 },
   { "E7",     "E7 (8-16K M Network)",          8 * 1024,      16 * 1024 },
   { "EF",     "EF (64K H. Runner)",           64 * 1024,      64 * 1024 },
   { "EFSC",   "EFSC (64K H. Runner + RAM)",   64 * 1024,      64 * 1024 },
   { "F0",     "F0 (Dynacom Megaboy)",         64 * 1024,      64 * 1024 },
   { "F4",     "F4 (32K Atari)",               32 * 1024,      32 * 1024 },
   { "F4SC",   "F4SC (32K Atari + RAM)",       32 * 1024,      32 * 1024 },
   { "F6",     "F6 (16K Atari)",               16 * 1024,      16 * 1024 },
   { "F6SC",   "F6SC (16K Atari + RAM)",       16 * 1024,      16 * 1024 },
   { "F8",     "F8 (8K Atari)",                 8 * 1024,       8 * 1024 },
   { "F8SC",   "F8SC (8K Atari + RAM)",         8 * 1024,       8 * 1024 },
   { "FA",     "FA (CBS RAM Plus)",            12 * 1024,      12 * 1024 },
   { "FA2",    "FA2 (CBS RAM Plus 24-32K)",    24 * 1024,      32 * 1024 },
   { "FC",     "FC (32K Amiga)",               32 * 1024,      32 * 1024 },
   { "FE",     "FE (8K Activision)",            8 * 1024,       8 * 1024 },
   { "GL",     "GL (GameLine Master Module)",   4 * 1024,       6 * 1024 },
   { "MDM",    "MDM (Menu Driven Megacart)",    8 * 1024,              0 },
   { "MVC",    "MVC (Movie Cart)",            1024 * 1024,              0 },
   { "SB",     "SB (128-256K SUPERbank)",     128 * 1024,     256 * 1024 },
   { "TVBOY",  "TV Boy (512K)",               512 * 1024,     512 * 1024 },
   { "UA",     "UA (8K UA Ltd.)",               8 * 1024,       8 * 1024 },
   { "UASW",   "UASW (8K UA swapped banks)",    8 * 1024,       8 * 1024 },
   { "WD",     "WD (Pink Panther)",             8 * 1024,       8 * 1024 },
   { "WDSW",   "WDSW (Pink Panther, bad)",      8 * 1024,   8 * 1024 + 5 },
   { "X07",    "X07 (64K AtariAge)",           64 * 1024,      64 * 1024 }
#ifdef CUSTOM_ARM
   ,{ "CUSTOM",  "CUSTOM (ARM)", 0, 0 }
#endif
};

static const bankswitch_extension_t extensions[] = {
   /* Extensions that tell nothing about the scheme */
   { "a26",   BS_AUTO },
   { "bin",   BS_AUTO },
   { "rom",   BS_AUTO },
#ifdef ZIP_SUPPORT
   { "zip",   BS_AUTO },
#endif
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

const char *bankswitch_rom_extension(const char *path)
{
   return find_extension(path) ? strrchr(path, '.') + 1 : NULL;
}

enum bankswitch_type bankswitch_from_extension(const char *path)
{
   const bankswitch_extension_t *found = find_extension(path);

   return found ? found->type : BS_AUTO;
}
