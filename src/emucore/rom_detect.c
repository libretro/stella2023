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

#ifdef _MSC_VER
#include <compat/msvc.h>
#endif
#include <boolean.h>

#include "logger.h"
#include "rom_detect.h"
#include "serializer.h"

/* The part of a streamed movie that is read to recognise it: two fields */
#define MVC_FRAME_SIZE (2 * 4096)

#define MIN(a, b) ((a) < (b) ? (a) : (b))

/* Whether one of the rows of 'table' is found in the image */
#define SEARCH_ANY(image, size, table) \
   search_any(image, size, (table)[0], sizeof(table) / sizeof((table)[0]), \
              sizeof((table)[0]))

/* Whether 'signature' is found at least 'min_hits' times, not counting ones
   that overlap */
static bool search_for_bytes(const uint8_t *image, size_t size,
                             const uint8_t *signature, size_t sig_size,
                             unsigned min_hits)
{
   const uint8_t first = signature[0];
   unsigned hits       = 0;
   size_t i;
   size_t end;

   if (size <= sig_size)
      return false;
   end = size - sig_size;

   for (i = 0; i < end; i++)
   {
      if (image[i] != first || memcmp(image + i + 1, signature + 1, sig_size - 1))
         continue;
      if (++hits == min_hits)
         return true;
      i += sig_size;
   }

   return false;
}

/* All rows are looked for in one pass. 'rows' of the bytes that start one
   has a bit for each such row; no table has more than 32 */
static bool search_any(const uint8_t *image, size_t size,
                       const uint8_t *signatures, size_t count, size_t sig_size)
{
   uint32_t rows[256];
   size_t i;
   size_t end;

   if (size <= sig_size)
      return false;
   end = size - sig_size;

   memset(rows, 0, sizeof(rows));
   for (i = 0; i < count; i++)
      rows[signatures[i * sig_size]] |= (uint32_t)1 << i;

   for (i = 0; i < end; i++)
   {
      uint32_t left             = rows[image[i]];
      const uint8_t *signature = signatures;

      for (; left; left >>= 1, signature += sig_size)
         if ((left & 1) && !memcmp(image + i + 1, signature + 1, sig_size - 1))
            return true;
   }

   return false;
}

static bool is_probably_sc(const uint8_t *image, size_t size)
{
   /* We assume a Superchip cart repeats the first 128 bytes for the second
      128 bytes in the RAM area, which is the first 256 bytes of each 4K bank */
   const uint8_t *ptr = image;
   while (size)
   {
      if (memcmp(ptr, ptr + 128, 128) != 0)
         return false;

      ptr  += (4 * 1024);
      size -= (4 * 1024);
   }
   return true;
}

static bool is_probably_arm(const uint8_t *image, size_t size)
{
   /* ARM code contains the following 'loader' patterns in the first 1K
      Thanks to Thomas Jentzsch of AtariAge for this advice */
   static const uint8_t signature[2][4] = {
      { 0xA0, 0xC1, 0x1F, 0xE0 },
      { 0x00, 0x80, 0x02, 0xE0 }
   };

   if (search_for_bytes(image, MIN(size, 1 * 1024), signature[0], 4, 1))
      return true;

   return search_for_bytes(image, MIN(size, 1 * 1024), signature[1], 4, 1);
}

static bool is_probably_03e0(const uint8_t *image, size_t size)
{
   /* 03E0 cart bankswitching for Brazilian Parker Bros ROMs, switches segment
      0 into bank 0 by accessing address 0x3E0 using 'LDA $3E0' or 'ORA $3E0'. */
   static const uint8_t signature[2][4] = {
      { 0x0D, 0xE0, 0x03, 0x0D },  /* ORA $3E0, ORA (Popeye) */
      { 0xAD, 0xE0, 0x03, 0xAD }  /* LDA $3E0, ORA (Montezuma's Revenge) */
   };

   return SEARCH_ANY(image, size, signature);
}

static bool is_probably_0840(const uint8_t *image, size_t size)
{
   /* 0840 cart bankswitching is triggered by accessing addresses 0x0800
      or 0x0840 at least twice */
   static const uint8_t signature1[3][3] = {
      { 0xAD, 0x00, 0x08 },  /* LDA $0800 */
      { 0xAD, 0x40, 0x08 },  /* LDA $0840 */
      { 0x2C, 0x00, 0x08 }  /* BIT $0800 */
   };
   static const uint8_t signature2[2][4] = {
      { 0x0C, 0x00, 0x08, 0x4C },  /* NOP $0800; JMP ... */
      { 0x0C, 0xFF, 0x0F, 0x4C }  /* NOP $0FFF; JMP ... */
   };

   int i;

   for (i = 0; i < 3; i++)
      if (search_for_bytes(image, size, signature1[i], 3, 2))
         return true;
   for (i = 0; i < 2; i++)
      if (search_for_bytes(image, size, signature2[i], 4, 2))
         return true;

   return false;
}

static bool is_probably_0fa0(const uint8_t *image, size_t size)
{
   /* Other Brazilian (Fotomania) ROM's bankswitching switches to bank 1 by
      accessing address 0xFC0 using 'BIT $FC0', 'BIT $FC0' or 'STA $FC0'
      Also a game (Motocross) using 'BIT $EFC0' has been found */
   static const uint8_t signature[4][3] = {
      { 0x2C, 0xC0, 0x0F },  /* BIT $FC0  (H.E.R.O., Kung-Fu Master) */
      { 0x8D, 0xC0, 0x0F },  /* STA $FC0  (Pole Position, Subterranea) */
      { 0xAD, 0xC0, 0x0F },  /* LDA $FC0  (Front Line, Zaxxon) */
      { 0x2C, 0xC0, 0xEF }  /* BIT $EFC0 (Motocross) */
   };

   return SEARCH_ANY(image, size, signature);
}

static bool is_probably_3e(const uint8_t *image, size_t size)
{
   /* 3E cart RAM bankswitching is triggered by storing the bank number
      in address 3E using 'STA $3E', ROM bankswitching is triggered by
      storing the bank number in address 3F using 'STA $3F'.
      We expect the latter will be present at least 2 times, since there
      are at least two banks */

   static const uint8_t signature1[] = { 0x85, 0x3E };  /* STA $3E */
   static const uint8_t signature2[] = { 0x85, 0x3F };  /* STA $3F */

   return search_for_bytes(image, size, signature1, 2, 1)
      && search_for_bytes(image, size, signature2, 2, 2);
}

static bool is_probably_3ex(const uint8_t *image, size_t size)
{
   /* 3EX cart have at least 2 occurrences of the string "3EX" */
   static const uint8_t _3EX[] = { '3', 'E', 'X' };

   return search_for_bytes(image, size, _3EX, 3, 2);
}

static bool is_probably_3eplus(const uint8_t *image, size_t size)
{
   /* 3E+ cart is identified key 'TJ3E' in the ROM */
   static const uint8_t tj3e[] = { 'T', 'J', '3', 'E' };

   return search_for_bytes(image, size, tj3e, 4, 1);
}

static bool is_probably_3f(const uint8_t *image, size_t size)
{
   /* 3F cart bankswitching is triggered by storing the bank number
      in address 3F using 'STA $3F'
      We expect it will be present at least 2 times, since there are
      at least two banks */
   static const uint8_t signature[] = { 0x85, 0x3F };  /* STA $3F */

   return search_for_bytes(image, size, signature, 2, 2);
}

static bool is_probably_4a50(const uint8_t *image, size_t size)
{
   /* 4A50 carts store address $4A50 at the NMI vector, which
      in this scheme is always in the last page of ROM at
      $1FFA - $1FFB (at least this is true in rev 1 of the format) */
   if (image[size-6] == 0x50 && image[size-5] == 0x4A)
      return true;

   /* Program starts at $1Fxx with NOP $6Exx or NOP $6Fxx? */
   if (((image[0xfffd] & 0x1f) == 0x1f) &&
        (image[image[0xfffd] * 256 + image[0xfffc]] == 0x0c) &&
        ((image[image[0xfffd] * 256 + image[0xfffc] + 2] & 0xfe) == 0x6e))
      return true;

   return false;
}

static bool is_probably_4ksc(const uint8_t *image, size_t size)
{
   /* We check if the first 256 bytes are identical *and* if there's
      an "SC" signature for one of our larger SC types at 1FFA. */
   const uint8_t first = image[0];
   int i;

   for (i = 1; i < 256; ++i)
      if (image[i] != first)
         return false;

   return (image[size-6] == 'S') && (image[size-5] == 'C');
}

static bool is_probably_bf(const uint8_t *image, size_t size,
                           enum bankswitch_type *type)
{
   /* BF carts store strings 'BFBF' and 'BFSC' starting at address $FFF8
      This signature is attributed to "RevEng" of AtariAge */
   static const uint8_t bf[]   = { 'B', 'F', 'B', 'F' };
   static const uint8_t bfsc[] = { 'B', 'F', 'S', 'C' };

   if (search_for_bytes(image+size-8, 8, bf, 4, 1))
   {
      *type = BS_BF;
      return true;
   }
   else if (search_for_bytes(image+size-8, 8, bfsc, 4, 1))
   {
      *type = BS_BFSC;
      return true;
   }

   return false;
}

static bool is_probably_bus(const uint8_t *image, size_t size)
{
   /* BUS ARM code has 2 occurrences of the string BUS
      Note: all Harmony/Melody custom drivers also contain the value
      0x10adab1e (LOADABLE) if needed for future improvement */
   static const uint8_t bus[] = { 'B', 'U', 'S' };

   return search_for_bytes(image, size, bus, 3, 2);
}

static bool is_probably_cdf(const uint8_t *image, size_t size)
{
   /* CDF ARM code has 3 occurrences of the string CDF
      Note: all Harmony/Melody custom drivers also contain the value
      0x10adab1e (LOADABLE) if needed for future improvement */
   static const uint8_t cdf[] = { 'C', 'D', 'F' };
   static const uint8_t cdfjplus[] = { 'P', 'L', 'U', 'S', 'C', 'D', 'F', 'J' };

   return search_for_bytes(image, size, cdf, 3, 3)
       || search_for_bytes(image, size, cdfjplus, 8, 1);
}

static bool is_probably_cty(const uint8_t *image, size_t size)
{
   static const uint8_t lenin[] = { 'L', 'E', 'N', 'I', 'N' };

   return search_for_bytes(image, size, lenin, 5, 1);
}

static bool is_probably_cv(const uint8_t *image, size_t size)
{
   /* CV RAM access occurs at addresses $f3ff and $f400
      These signatures are attributed to the MESS project */
   static const uint8_t signature[2][3] = {
      { 0x9D, 0xFF, 0xF3 },  /* STA $F3FF,X  MagiCard */
      { 0x99, 0x00, 0xF4 }  /* STA $F400,Y  Video Life */
   };

   if (search_for_bytes(image, size, signature[0], 3, 1))
      return true;

   return search_for_bytes(image, size, signature[1], 3, 1);
}

static bool is_probably_df(const uint8_t *image, size_t size,
                           enum bankswitch_type *type)
{

   /* DF carts store strings 'DFDF' and 'DFSC' starting at address $FFF8
      This signature is attributed to "RevEng" of AtariAge */
   static const uint8_t df[]   = { 'D', 'F', 'D', 'F' };
   static const uint8_t dfsc[] = { 'D', 'F', 'S', 'C' };

   if (search_for_bytes(image+size-8, 8, df, 4, 1))
   {
      *type = BS_DF;
      return true;
   }
   else if (search_for_bytes(image+size-8, 8, dfsc, 4, 1))
   {
      *type = BS_DFSC;
      return true;
   }

   return false;
}

static bool is_probably_dpcplus(const uint8_t *image, size_t size)
{
   /* DPC+ ARM code has 2 occurrences of the string DPC+
      Note: all Harmony/Melody custom drivers also contain the value
      0x10adab1e (LOADABLE) if needed for future improvement */
   static const uint8_t dpcp[] = { 'D', 'P', 'C', '+' };

   return search_for_bytes(image, size, dpcp, 4, 2);
}

static bool is_probably_e0(const uint8_t *image, size_t size)
{
   /* E0 cart bankswitching is triggered by accessing addresses
      $FE0 to $FF9 using absolute non-indexed addressing
      To eliminate false positives (and speed up processing), we
      search for only certain known signatures
      Thanks to "stella@casperkitty.com" for this advice
      These signatures are attributed to the MESS project */
   static const uint8_t signature[8][3] = {
      { 0x8D, 0xE0, 0x1F },  /* STA $1FE0 */
      { 0x8D, 0xE0, 0x5F },  /* STA $5FE0 */
      { 0x8D, 0xE9, 0xFF },  /* STA $FFE9 */
      { 0x0C, 0xE0, 0x1F },  /* NOP $1FE0 */
      { 0xAD, 0xE0, 0x1F },  /* LDA $1FE0 */
      { 0xAD, 0xE9, 0xFF },  /* LDA $FFE9 */
      { 0xAD, 0xED, 0xFF },  /* LDA $FFED */
      { 0xAD, 0xF3, 0xBF }  /* LDA $BFF3 */
   };

   return SEARCH_ANY(image, size, signature);
}

static bool is_probably_e7(const uint8_t *image, size_t size)
{
   /* E7 cart bankswitching is triggered by accessing addresses
      $FE0 to $FE6 using absolute non-indexed addressing
      To eliminate false positives (and speed up processing), we
      search for only certain known signatures
      Thanks to "stella@casperkitty.com" for this advice
      These signatures are attributed to the MESS project */
   static const uint8_t signature[7][3] = {
      { 0xAD, 0xE2, 0xFF },  /* LDA $FFE2 */
      { 0xAD, 0xE5, 0xFF },  /* LDA $FFE5 */
      { 0xAD, 0xE5, 0x1F },  /* LDA $1FE5 */
      { 0xAD, 0xE7, 0x1F },  /* LDA $1FE7 */
      { 0x0C, 0xE7, 0x1F },  /* NOP $1FE7 */
      { 0x8D, 0xE7, 0xFF },  /* STA $FFE7 */
      { 0x8D, 0xE7, 0x1F }  /* STA $1FE7 */
   };

   return SEARCH_ANY(image, size, signature);
}

static bool is_probably_e78k(const uint8_t *image, size_t size)
{
   /* E78K cart bankswitching is triggered by accessing addresses
      $FE4 to $FE6 using absolute non-indexed addressing
      To eliminate false positives (and speed up processing), we
      search for only certain known signatures */
   static const uint8_t signature[3][3] = {
      { 0xAD, 0xE4, 0xFF },  /* LDA $FFE4 */
      { 0xAD, 0xE5, 0xFF },  /* LDA $FFE5 */
      { 0xAD, 0xE6, 0xFF },  /* LDA $FFE6 */
   };

   return SEARCH_ANY(image, size, signature);
}

static bool is_probably_ef(const uint8_t *image, size_t size,
                           enum bankswitch_type *type)
{
   /* Newer EF carts store strings 'EFEF' and 'EFSC' starting at address $FFF8
      This signature is attributed to "RevEng" of AtariAge */
   static const uint8_t efef[] = { 'E', 'F', 'E', 'F' };
   static const uint8_t efsc[] = { 'E', 'F', 'S', 'C' };
   static const uint8_t signature[4][3] = {
      { 0x0C, 0xE0, 0xFF },  /* NOP $FFE0 */
      { 0xAD, 0xE0, 0xFF },  /* LDA $FFE0 */
      { 0x0C, 0xE0, 0x1F },  /* NOP $1FE0 */
      { 0xAD, 0xE0, 0x1F }  /* LDA $1FE0 */
   };

   if (search_for_bytes(image+size-8, 8, efef, 4, 1))
   {
      *type = BS_EF;
      return true;
   }
   else if (search_for_bytes(image+size-8, 8, efsc, 4, 1))
   {
      *type = BS_EFSC;
      return true;
   }

   /* Otherwise, EF cart bankswitching switches banks by accessing addresses
      0xFE0 to 0xFEF, usually with either a NOP or LDA
      It's likely that the code will switch to bank 0, so that's what is tested */
   if (SEARCH_ANY(image, size, signature))
   {
      /* The same, with or without RAM */
      *type = is_probably_sc(image, size) ? BS_EFSC : BS_EF;
      return true;
   }

   return false;
}

static bool is_probably_fa2(const uint8_t *image)
{
   size_t i;

   /* This currently tests only the 32K version of FA2; the 24 and 28K
       versions are easy, in that they're the only possibility with those
       file sizes */

   /* 32K version has all zeros in 29K-32K area */
   for (i = 29 * 1024; i < 32 * 1024; ++i)
      if (image[i] != 0)
        return false;

   return true;
}

static bool is_probably_fc(const uint8_t *image, size_t size)
{
   /* FC bankswitching uses consecutive writes to 3 hotspots */
   static const uint8_t signature[3][6] = {
      { 0x8d, 0xf8, 0x1f, 0x4a, 0x4a, 0x8d },  /* STA $1FF8, LSR, LSR, STA... Power Play Arcade Menus, 3-D Ghost Attack */
      { 0x8d, 0xf8, 0xff, 0x8d, 0xfc, 0xff },  /* STA $FFF8, STA $FFFC        Surf's Up (4K) */
      { 0x8c, 0xf9, 0xff, 0xad, 0xfc, 0xff }  /* STY $FFF9, LDA $FFFC        3-D Havoc */
   };

   return SEARCH_ANY(image, size, signature);
}

static bool is_probably_fe(const uint8_t *image, size_t size)
{
   /* FE bankswitching is very weird, but always seems to include a
      'JSR $xxxx'
      These signatures are (mostly) attributed to the MESS project */
   static const uint8_t signature[5][5] = {
      { 0x20, 0x00, 0xD0, 0xC6, 0xC5 },  /* JSR $D000; DEC $C5  Decathlon */
      { 0x20, 0xC3, 0xF8, 0xA5, 0x82 },  /* JSR $F8C3; LDA $82  Robot Tank */
      { 0xD0, 0xFB, 0x20, 0x73, 0xFE },  /* BNE $FB; JSR $FE73  Space Shuttle (NTSC/PAL) */
      { 0xD0, 0xFB, 0x20, 0x68, 0xFE },  /* BNE $FB; JSR $FE73  Space Shuttle (SECAM) */
      { 0x20, 0x00, 0xF0, 0x84, 0xD6 }  /* JSR $F000; $84, $D6 Thwocker */
   };

   return SEARCH_ANY(image, size, signature);
}

static bool is_probably_gl(const uint8_t *image, size_t size)
{
   static const uint8_t signature[] = { 0xad, 0xb8, 0x0c };  /* LDA $0CB8 */

   return search_for_bytes(image, size, signature, 3, 1);
}

static bool is_probably_mdm(const uint8_t *image, size_t size)
{
   /* MDM cart is identified key 'MDMC' in the first 8K of ROM */
   static const uint8_t mdmc[] = { 'M', 'D', 'M', 'C' };

   return search_for_bytes(image, MIN(size, 8 * 1024), mdmc, 4, 1);
}

static bool is_probably_mvc(const uint8_t *image, size_t size)
{
   /* MVC version 0 */
   static const uint8_t sig[] = { 'M', 'V', 'C', 0 };

   return search_for_bytes(image, MIN(size, sizeof(sig) + 1), sig, sizeof(sig), 1);
}

static bool is_probably_tvboy(const uint8_t *image, size_t size)
{
   /* TV Boy cart bankswitching switches banks by accessing addresses 0x1800..$187F */
   static const uint8_t signature[5] = { 0x91, 0x82, 0x6c, 0xfc, 0xff };  /* STA ($82),Y; JMP ($FFFC) */

   return search_for_bytes(image, size, signature, 5, 1);
}

static bool is_probably_ua(const uint8_t *image, size_t size)
{
   /* UA cart bankswitching switches to bank 1 by accessing address 0x240
      using 'STA $240' or 'LDA $240'.
      Brazilian (Digivison) cart bankswitching switches to bank 1 by accessing address 0x2C0
      using 'BIT $2C0', 'STA $2C0' or 'LDA $2C0' */
   static const uint8_t signature[6][3] = {
      { 0x8D, 0x40, 0x02 },  /* STA $240 (Funky Fish, Pleiades) */
      { 0xAD, 0x40, 0x02 },  /* LDA $240 (???) */
      { 0xBD, 0x1F, 0x02 },  /* LDA $21F,X (Gingerbread Man) */
      { 0x2C, 0xC0, 0x02 },  /* BIT $2C0 (Time Pilot) */
      { 0x8D, 0xC0, 0x02 },  /* STA $2C0 (Fathom, Vanguard) */
      { 0xAD, 0xC0, 0x02 },  /* LDA $2C0 (Mickey) */
   };

   return SEARCH_ANY(image, size, signature);
}

static bool is_probably_wd(const uint8_t *image, size_t size)
{
   /* WD cart bankswitching switches banks by accessing address 0x30..0x3f */
   static const uint8_t signature[1][3] = {
      { 0xA5, 0x39, 0x4C }  /* LDA $39, JMP */
   };

   return search_for_bytes(image, size, signature[0], 3, 1);
}

static bool is_probably_x07(const uint8_t *image, size_t size)
{
   /* X07 bankswitching switches to bank 0, 1, 2, etc by accessing address 0x08xd */
   static const uint8_t signature[6][3] = {
      { 0xAD, 0x0D, 0x08 },  /* LDA $080D */
      { 0xAD, 0x1D, 0x08 },  /* LDA $081D */
      { 0xAD, 0x2D, 0x08 },  /* LDA $082D */
      { 0x0C, 0x0D, 0x08 },  /* NOP $080D */
      { 0x0C, 0x1D, 0x08 },  /* NOP $081D */
      { 0x0C, 0x2D, 0x08 }  /* NOP $082D */
   };

   return SEARCH_ANY(image, size, signature);
}

static bool uses_f8_hotspot(const uint8_t *image, size_t size)
{
   static const uint8_t signature[2][3] = {
      { 0x8D, 0xF9, 0x1F },  /* STA $1FF9 */
      { 0x8D, 0xF9, 0xFF }  /* STA $FFF9 */
   };

   return search_for_bytes(image, size, signature[0], 3, 2)
       || search_for_bytes(image, size, signature[1], 3, 2);
}

static enum bankswitch_type detect_bankswitch(const uint8_t *image, size_t size)
{
   enum bankswitch_type type = BS_AUTO;

   if ((size % 8448) == 0 || size == 6 * 1024)
   {
      if (size == 6 * 1024 && is_probably_gl(image, size))
         type = BS_GL;
      else
         type = BS_AR;
   }
   else if ((size <= 2 * 1024)
         || (size == 4 * 1024 && !memcmp(image, image + 2 * 1024, 2 * 1024)))
   {
      type = is_probably_cv(image, size) ? BS_CV : BS_2K;
   }
   else if (size == 4 * 1024)
   {
      if (is_probably_cv(image, size))
         type = BS_CV;
      else if (is_probably_4ksc(image, size))
         type = BS_4KSC;
      else if (is_probably_fc(image, size))
         type = BS_FC;
      else if (is_probably_gl(image, size))
         type = BS_GL;
      else
         type = BS_4K;
   }
   else if (size == 8 * 1024)
   {
      if (is_probably_sc(image, size))
         type = BS_F8SC;
      else if (memcmp(image, image + 4 * 1024, 4 * 1024) == 0)
         type = BS_4K;
      else if (is_probably_e0(image, size))
         type = BS_E0;
      else if (is_probably_3ex(image, size))
         type = BS_3EX;
      else if (is_probably_3e(image, size))
         type = BS_3E;
      else if (is_probably_3f(image, size))
         type = BS_3F;
      else if (is_probably_ua(image, size))
         type = BS_UA;
      else if (is_probably_0fa0(image, size))
         type = BS_0FA0;
      else if (is_probably_fe(image, size) && !uses_f8_hotspot(image, size))
         type = BS_FE;
      else if (is_probably_0840(image, size))
         type = BS_0840;
      else if (is_probably_e78k(image, size))
         type = BS_E7;
      else if (is_probably_wd(image,size))
         type = BS_WD;
      else if (is_probably_fc(image, size))
         type = BS_FC;
      else if (is_probably_03e0(image, size))
         type = BS_03E0;
      else
         type = BS_F8;
   }
   else if (size == 8 * 1024 + 3)  /* 8195 bytes (Experimental) */
   {
      type = BS_WDSW;
   }
   else if (size >= 10 * 1024 && size <= 10 * 1024 + 256)  /* ~10K - Pitfall2 */
   {
      type = BS_DPC;
   }
   else if (size == 12 * 1024)
   {
      if (is_probably_e7(image, size))
         type = BS_E7;
      else
         type = BS_FA;
   }
   else if (size == 16 * 1024)
   {
      if (is_probably_sc(image, size))
         type = BS_F6SC;
      else if (is_probably_e7(image, size))
         type = BS_E7;
      else if (is_probably_fc(image, size))
         type = BS_FC;
      else if (is_probably_3ex(image, size))
         type = BS_3EX;
      else if (is_probably_3e(image, size))
         type = BS_3E;
   /* no known 16K 3F ROMS
      else if (is_probably_3f(image, size))
         type = BS_3F;
   */
      else
         type = BS_F6;
   }
   else if (size == 24 * 1024 || size == 28 * 1024)
   {
      type = BS_FA2;
   }
   else if (size == 29 * 1024)
   {
      if (is_probably_arm(image, size))
         type = BS_FA2;
      else
         type = BS_DPCP;
   }
   else if (size == 32 * 1024)
   {
      if (is_probably_cty(image, size))
         type = BS_CTY;
      else if (is_probably_cdf(image, size))
         type = BS_CDF;
      else if (is_probably_dpcplus(image, size))
         type = BS_DPCP;
      else if (is_probably_sc(image, size))
         type = BS_F4SC;
      else if (is_probably_3ex(image, size))
         type = BS_3EX;
      else if (is_probably_3e(image, size))
         type = BS_3E;
      else if (is_probably_3f(image, size))
         type = BS_3F;
      else if (is_probably_bus(image, size))
         type = BS_BUS;
      else if (is_probably_fa2(image))
         type = BS_FA2;
      else if (is_probably_fc(image, size))
         type = BS_FC;
      else
         type = BS_F4;
   }
   else if (size == 60 * 1024)
   {
      if (is_probably_cty(image, size))
         type = BS_CTY;
      else
         type = BS_F4;
   }
   else if (size == 64 * 1024)
   {
      if (is_probably_cdf(image, size))
         type = BS_CDF;
      else if (is_probably_3ex(image, size))
         type = BS_3EX;
      else if (is_probably_3e(image, size))
         type = BS_3E;
      else if (is_probably_3f(image, size))
         type = BS_3F;
      else if (is_probably_4a50(image, size))
         type = BS_4A50;
      else if (is_probably_ef(image, size, &type))
         ;  /* type has been set directly in the function */
      else if (is_probably_x07(image, size))
         type = BS_X07;
      else
         type = BS_F0;
   }
   else if (size == 128 * 1024)
   {
      if (is_probably_cdf(image, size))
         type = BS_CDF;
      else if (is_probably_3ex(image, size))
         type = BS_3EX;
      else if (is_probably_3e(image, size))
         type = BS_3E;
      else if (is_probably_df(image, size, &type))
         ;  /* type has been set directly in the function */
      else if (is_probably_3f(image, size))
         type = BS_3F;
      else if (is_probably_4a50(image, size))
         type = BS_4A50;
      else
         type = BS_SB;
   }
   else if (size == 256 * 1024)
   {
      if (is_probably_cdf(image, size))
         type = BS_CDF;
      else if (is_probably_3ex(image, size))
         type = BS_3EX;
      else if (is_probably_3e(image, size))
         type = BS_3E;
      else if (is_probably_bf(image, size, &type))
         ;  /* type has been set directly in the function */
      else if (is_probably_3f(image, size))
         type = BS_3F;
      else
         type = BS_SB;
   }
   else if (size == 512 * 1024)
   {
      if (is_probably_tvboy(image, size))
         type = BS_TVBOY;
      else if (is_probably_cdf(image, size))
         type = BS_CDF;
      else if (is_probably_3ex(image, size))
         type = BS_3EX;
      else if (is_probably_3e(image, size))
         type = BS_3E;
      else if (is_probably_3f(image, size))
         type = BS_3F;
   }
   else  /* what else can we do? */
   {
      if (is_probably_3ex(image, size))
         type = BS_3EX;
      else if (is_probably_3e(image, size))
         type = BS_3E;
      else if (is_probably_3f(image, size))
         type = BS_3F;
   }

   /* Variable sized ROM formats are independent of image size and come last */
   if (is_probably_3eplus(image, size))
      type = BS_3EP;
   else if (is_probably_mdm(image, size))
      type = BS_MDM;
   else if (is_probably_mvc(image, size))
      type = BS_MVC;

   return type == BS_AUTO ? BS_4K : type;  /* the most common one */
}

enum bankswitch_type rom_detect_bankswitch(const uint8_t *image, size_t size)
{
   char text[96];
   const enum bankswitch_type type = detect_bankswitch(image, size);

   snprintf(text, sizeof(text), "Bankswitching type '%s' detected",
            bankswitch_list[type].desc);
   logger_debug(text);

   return type;
}

size_t rom_detect_streamed(const char *path)
{
   serializer_t s;
   uint8_t *image;
   size_t found = 0;

   if (bankswitch_from_extension(path) == BS_MVC)
      return MVC_FRAME_SIZE;

   if (!serializer_open(&s, path, SERIALIZER_READ_ONLY))
      return 0;

   if ((image = (uint8_t*)malloc(MVC_FRAME_SIZE)))
   {
      static const uint8_t sig[] = { 'M', 'V', 'C', 0 };  /* MVC version 0 */

      serializer_get_byte_array(&s, image, MVC_FRAME_SIZE);  /* fails if it is shorter */
      if (serializer_ok(&s) && search_for_bytes(image, MVC_FRAME_SIZE, sig, sizeof(sig), 1))
         found = MVC_FRAME_SIZE;
      free(image);
   }
   serializer_free(&s);

   return found;
}

static bool uses_joystick_button(const uint8_t *image, size_t size,
                                 enum controller_jack port)
{
   if (port == CONTROLLER_JACK_LEFT)
   {
      /* check for INPT4 access */
      static const uint8_t signature_0[25][3] = {
         { 0x24, 0x0c, 0x10 },  /* bit INPT4; bpl (joystick games only) */
         { 0x24, 0x0c, 0x30 },  /* bit INPT4; bmi (joystick games only) */
         { 0xa5, 0x0c, 0x10 },  /* lda INPT4; bpl (joystick games only) */
         { 0xa5, 0x0c, 0x30 },  /* lda INPT4; bmi (joystick games only) */
         { 0xb5, 0x0c, 0x10 },  /* lda INPT4,x; bpl (joystick games only) */
         { 0xb5, 0x0c, 0x30 },  /* lda INPT4,x; bmi (joystick games only) */
         { 0x24, 0x3c, 0x10 },  /* bit INPT4|$30; bpl (joystick games + Compumate) */
         { 0x24, 0x3c, 0x30 },  /* bit INPT4|$30; bmi (joystick, keyboard and mindlink games) */
         { 0xa5, 0x3c, 0x10 },  /* lda INPT4|$30; bpl (joystick and keyboard games) */
         { 0xa5, 0x3c, 0x30 },  /* lda INPT4|$30; bmi (joystick, keyboard and mindlink games) */
         { 0xb5, 0x3c, 0x10 },  /* lda INPT4|$30,x; bpl (joystick, keyboard and driving games) */
         { 0xb5, 0x3c, 0x30 },  /* lda INPT4|$30,x; bmi (joystick and keyboard games) */
         { 0xb4, 0x0c, 0x30 },  /* ldy INPT4|$30,x; bmi (joystick games only) */
         { 0xa5, 0x3c, 0x2a },  /* ldy INPT4|$30; rol (joystick games only) */
         { 0xa6, 0x3c, 0x8e },  /* ldx INPT4|$30; stx (joystick games only) */
         { 0xa6, 0x0c, 0x8e },  /* ldx INPT4; stx (joystick games only) */
         { 0xa4, 0x3c, 0x8c },  /* ldy INPT4; sty (joystick games only, Scramble) */
         { 0xa5, 0x0c, 0x8d },  /* lda INPT4; sta (joystick games only, Super Cobra Arcade) */
         { 0xa4, 0x0c, 0x30 },  /* ldy INPT4|; bmi (only Game of Concentration) */
         { 0xa4, 0x3c, 0x30 },  /* ldy INPT4|$30; bmi (only Game of Concentration) */
         { 0xa5, 0x0c, 0x25 },  /* lda INPT4; and (joystick games only) */
         { 0xa6, 0x3c, 0x30 },  /* ldx INPT4|$30; bmi (joystick games only) */
         { 0xa6, 0x0c, 0x30 },  /* ldx INPT4; bmi */
         { 0xa5, 0x0c, 0x0a },  /* lda INPT4; asl (joystick games only) */
         { 0xb5, 0x0c, 0x4a }  /* lda INPT4,x; lsr (joystick games only) */
      };
      static const uint8_t signature_1[11][4] = {
         { 0xb9, 0x0c, 0x00, 0x10 },  /* lda INPT4,y; bpl (joystick games only) */
         { 0xb9, 0x0c, 0x00, 0x30 },  /* lda INPT4,y; bmi (joystick games only) */
         { 0xb9, 0x3c, 0x00, 0x10 },  /* lda INPT4,y; bpl (joystick games only) */
         { 0xb9, 0x3c, 0x00, 0x30 },  /* lda INPT4,y; bmi (joystick games only) */
         { 0xa5, 0x0c, 0x0a, 0xb0 },  /* lda INPT4; asl; bcs (joystick games only) */
         { 0xb5, 0x0c, 0x29, 0x80 },  /* lda INPT4,x; and #$80 (joystick games only) */
         { 0xb5, 0x3c, 0x29, 0x80 },  /* lda INPT4|$30,x; and #$80 (joystick games only) */
         { 0xa5, 0x0c, 0x29, 0x80 },  /* lda INPT4; and #$80 (joystick games only) */
         { 0xa5, 0x3c, 0x29, 0x80 },  /* lda INPT4|$30; and #$80 (joystick games only) */
         { 0xa5, 0x0c, 0x49, 0x80 },  /* lda INPT4; eor #$80 (Lady Bug Arcade only) */
         { 0xb9, 0x0c, 0x00, 0x4a }  /* lda INPT4,y; lsr (Wizard of Wor Arcade only) */
      };
      static const uint8_t signature_2[10][5] = {
         { 0xa5, 0x0c, 0x25, 0x0d, 0x10 },  /* lda INPT4; and INPT5; bpl (joystick games only) */
         { 0xa5, 0x0c, 0x25, 0x0d, 0x30 },  /* lda INPT4; and INPT5; bmi (joystick games only) */
         { 0xa5, 0x3c, 0x25, 0x3d, 0x10 },  /* lda INPT4|$30; and INPT5|$30; bpl (joystick games only) */
         { 0xa5, 0x3c, 0x25, 0x3d, 0x30 },  /* lda INPT4|$30; and INPT5|$30; bmi (joystick games only) */
         { 0xb5, 0x38, 0x29, 0x80, 0xd0 },  /* lda INPT0|$30,y; and #$80; bne (Basic Programming) */
         { 0xa9, 0x80, 0x24, 0x0c, 0xd0 },  /* lda #$80; bit INPT4; bne (bBasic) */
         { 0xa5, 0x0c, 0x29, 0x80, 0xd0 },  /* lda INPT4; and #$80; bne (joystick games only) */
         { 0xa5, 0x3c, 0x29, 0x80, 0xd0 },  /* lda INPT4|$30; and #$80; bne (joystick games only) */
         { 0xad, 0x0c, 0x00, 0x29, 0x80 },  /* lda.w INPT4; and #$80 (joystick games only) */
         { 0xb9, 0x0c, 0x00, 0x29, 0x80 }  /* lda.w INPT4,y; and #$80 (joystick games only) */
      };

      if (SEARCH_ANY(image, size, signature_0))
         return true;

      if (SEARCH_ANY(image, size, signature_1))
         return true;

      if (SEARCH_ANY(image, size, signature_2))
         return true;
   }
   else if (port == CONTROLLER_JACK_RIGHT)
   {
      /* check for INPT5 and indexed INPT4 access */
      static const uint8_t signature_0[16][3] = {
         { 0x24, 0x0d, 0x10 },  /* bit INPT5; bpl (joystick games only) */
         { 0x24, 0x0d, 0x30 },  /* bit INPT5; bmi (joystick games only) */
         { 0xa5, 0x0d, 0x10 },  /* lda INPT5; bpl (joystick games only) */
         { 0xa5, 0x0d, 0x30 },  /* lda INPT5; bmi (joystick games only) */
         { 0xb5, 0x0c, 0x10 },  /* lda INPT4,x; bpl (joystick games only) */
         { 0xb5, 0x0c, 0x30 },  /* lda INPT4,x; bmi (joystick games only) */
         { 0x24, 0x3d, 0x10 },  /* bit INPT5|$30; bpl (joystick games, Compumate) */
         { 0x24, 0x3d, 0x30 },  /* bit INPT5|$30; bmi (joystick and keyboard games) */
         { 0xa5, 0x3d, 0x10 },  /* lda INPT5|$30; bpl (joystick games only) */
         { 0xa5, 0x3d, 0x30 },  /* lda INPT5|$30; bmi (joystick and keyboard games) */
         { 0xb5, 0x3c, 0x10 },  /* lda INPT4|$30,x; bpl (joystick, keyboard and driving games) */
         { 0xb5, 0x3c, 0x30 },  /* lda INPT4|$30,x; bmi (joystick and keyboard games) */
         { 0xa4, 0x3d, 0x30 },  /* ldy INPT5; bmi (only Game of Concentration) */
         { 0xa5, 0x0d, 0x25 },  /* lda INPT5; and (joystick games only) */
         { 0xa6, 0x3d, 0x30 },  /* ldx INPT5|$30; bmi (joystick games only) */
         { 0xa6, 0x0d, 0x30 }  /* ldx INPT5; bmi */
      };
      static const uint8_t signature_1[7][4] = {
         { 0xb9, 0x0c, 0x00, 0x10 },  /* lda INPT4,y; bpl (joystick games only) */
         { 0xb9, 0x0c, 0x00, 0x30 },  /* lda INPT4,y; bmi (joystick games only) */
         { 0xb9, 0x3c, 0x00, 0x10 },  /* lda INPT4,y; bpl (joystick games only) */
         { 0xb9, 0x3c, 0x00, 0x30 },  /* lda INPT4,y; bmi (joystick games only) */
         { 0xb5, 0x0c, 0x29, 0x80 },  /* lda INPT4,x; and #$80 (joystick games only) */
         { 0xb5, 0x3c, 0x29, 0x80 },  /* lda INPT4|$30,x; and #$80 (joystick games only) */
         { 0xa5, 0x3d, 0x29, 0x80 }  /* lda INPT5|$30; and #$80 (joystick games only) */
      };
      static const uint8_t signature_2[3][5] = {
         { 0xb5, 0x38, 0x29, 0x80, 0xd0 },  /* lda INPT0|$30,y; and #$80; bne (Basic Programming) */
         { 0xa9, 0x80, 0x24, 0x0d, 0xd0 },  /* lda #$80; bit INPT5; bne (bBasic) */
         { 0xad, 0x0d, 0x00, 0x29, 0x80 }  /* lda.w INPT5|$30; and #$80 (joystick games only) */
      };

      if (SEARCH_ANY(image, size, signature_0))
         return true;

      if (SEARCH_ANY(image, size, signature_1))
         return true;

      if (SEARCH_ANY(image, size, signature_2))
         return true;
   }
   return false;
}

/* Returns true if the port's joystick direction access code is found. */
static bool uses_joystick_directions(const uint8_t *image, size_t size)
{
   /* check for SWCHA access (both ports) */
   static const uint8_t signature[8][3] = {
      { 0xad, 0x80, 0x02 },  /* lda SWCHA (also found in MagiCard, so this needs properties now!) */
      { 0xae, 0x80, 0x02 },  /* ldx SWCHA */
      { 0xac, 0x80, 0x02 },  /* ldy SWCHA */
      { 0x2c, 0x80, 0x02 },  /* bit SWCHA */
      { 0x0d, 0x80, 0x02 },  /* ora SWCHA (Official Frogger) */
      { 0x2d, 0x80, 0x02 },  /* and SWCHA (Crypts of Chaos, some paddle games) */
      { 0x4d, 0x80, 0x02 },  /* eor SWCHA (Chopper Command) */
      { 0xad, 0x88, 0x02 },  /* lda SWCHA|8 (Jawbreaker) */
   };

   return SEARCH_ANY(image, size, signature);
}

static bool uses_keyboard(const uint8_t *image, size_t size,
                          enum controller_jack port)
{
   if (port == CONTROLLER_JACK_LEFT)
   {
      /* check for INPT0 *AND* INPT1 access */
      static const uint8_t signature_0_0[7][3] = {
         { 0x24, 0x38, 0x30 },  /* bit INPT0|$30; bmi */
         { 0xa5, 0x38, 0x10 },  /* lda INPT0|$30; bpl */
         { 0xa4, 0x38, 0x30 },  /* ldy INPT0|$30; bmi */
         { 0xb5, 0x38, 0x30 },  /* lda INPT0|$30,x; bmi */
         { 0x24, 0x08, 0x30 },  /* bit INPT0; bmi */
         { 0x24, 0x08, 0x10 },  /* bit INPT0; bpl (Tap-A-Mole, also e.g. Chopper Command, Secret Quest, River Raid II) */
         { 0xa6, 0x08, 0x30 }  /* ldx INPT0; bmi */
      };
      static const uint8_t signature_0_2[1][5] = {
         { 0xb5, 0x38, 0x29, 0x80, 0xd0 }  /* lda INPT0,x; and #80; bne */
      };
      static const uint8_t signature_1_0[8][3] = {
         { 0x24, 0x39, 0x10 },  /* bit INPT1|$30; bpl */
         { 0x24, 0x39, 0x30 },  /* bit INPT1|$30; bmi */
         { 0xa5, 0x39, 0x10 },  /* lda INPT1|$30; bpl */
         { 0xa4, 0x39, 0x30 },  /* ldy INPT1|$30; bmi */
         { 0xb5, 0x38, 0x30 },  /* lda INPT0|$30,x; bmi */
         { 0x24, 0x09, 0x30 },  /* bit INPT1; bmi */
         { 0x24, 0x09, 0x10 },  /* bit INPT1; bpl (Tap-A-Mole and some Genesis games) */
         { 0xa6, 0x09, 0x30 }  /* ldx INPT1; bmi */
      };
      static const uint8_t signature_1_2[1][5] = {
         { 0xb5, 0x38, 0x29, 0x80, 0xd0 }  /* lda INPT0,x; and #80; bne */
      };

      return (SEARCH_ANY(image, size, signature_0_0) || SEARCH_ANY(image, size, signature_0_2))
            && (SEARCH_ANY(image, size, signature_1_0) || SEARCH_ANY(image, size, signature_1_2));
   }
   else if (port == CONTROLLER_JACK_RIGHT)
   {
      /* check for INPT2 *AND* INPT3 access */
      static const uint8_t signature_0_0[6][3] = {
         { 0x24, 0x3a, 0x30 },  /* bit INPT2|$30; bmi */
         { 0xa5, 0x3a, 0x10 },  /* lda INPT2|$30; bpl */
         { 0xa4, 0x3a, 0x30 },  /* ldy INPT2|$30; bmi */
         { 0x24, 0x0a, 0x30 },  /* bit INPT2; bmi */
         { 0x24, 0x0a, 0x10 },  /* bit INPT2; bpl */
         { 0xa6, 0x0a, 0x30 }  /* ldx INPT2; bmi */
      };
      static const uint8_t signature_0_2[1][5] = {
         { 0xb5, 0x38, 0x29, 0x80, 0xd0 }  /* lda INPT2,x; and #80; bne */
      };
      static const uint8_t signature_1_0[6][3] = {
         { 0x24, 0x3b, 0x30 },  /* bit INPT3|$30; bmi */
         { 0xa5, 0x3b, 0x10 },  /* lda INPT3|$30; bpl */
         { 0xa4, 0x3b, 0x30 },  /* ldy INPT3|$30; bmi */
         { 0x24, 0x0b, 0x30 },  /* bit INPT3; bmi */
         { 0x24, 0x0b, 0x10 },  /* bit INPT3; bpl */
         { 0xa6, 0x0b, 0x30 }  /* ldx INPT3; bmi */
      };
      static const uint8_t signature_1_2[1][5] = {
         { 0xb5, 0x38, 0x29, 0x80, 0xd0 }  /* lda INPT2,x; and #80; bne */
      };

      return (SEARCH_ANY(image, size, signature_0_0) || SEARCH_ANY(image, size, signature_0_2))
            && (SEARCH_ANY(image, size, signature_1_0) || SEARCH_ANY(image, size, signature_1_2));
   }

   return false;
}

static bool uses_genesis_button(const uint8_t *image, size_t size,
                                enum controller_jack port)
{
   if (port == CONTROLLER_JACK_LEFT)
   {
      /* check for INPT1 access */
      static const uint8_t signature_0[19][3] = {
         { 0x24, 0x09, 0x10 },  /* bit INPT1; bpl (Genesis only) */
         { 0x24, 0x09, 0x30 },  /* bit INPT1; bmi (paddle ROMS too) */
         { 0xa5, 0x09, 0x10 },  /* lda INPT1; bpl (paddle ROMS too) */
         { 0xa5, 0x09, 0x30 },  /* lda INPT1; bmi (paddle ROMS too) */
         { 0xa4, 0x09, 0x30 },  /* ldy INPT1; bmi (Genesis only) */
         { 0xa6, 0x09, 0x30 },  /* ldx INPT1; bmi (Genesis only) */
         { 0x24, 0x39, 0x10 },  /* bit INPT1|$30; bpl (keyboard and paddle ROMS too) */
         { 0x24, 0x39, 0x30 },  /* bit INPT1|$30; bmi (keyboard and paddle ROMS too) */
         { 0xa5, 0x39, 0x10 },  /* lda INPT1|$30; bpl (keyboard ROMS too) */
         { 0xa5, 0x39, 0x30 },  /* lda INPT1|$30; bmi (keyboard and paddle ROMS too) */
         { 0xa4, 0x39, 0x30 },  /* ldy INPT1|$30; bmi (keyboard ROMS too) */
         { 0xa5, 0x39, 0x6a },  /* lda INPT1|$30; ror (Genesis only) */
         { 0xa6, 0x39, 0x8e },  /* ldx INPT1|$30; stx (Genesis only) */
         { 0xa6, 0x09, 0x8e },  /* ldx INPT1; stx (Genesis only) */
         { 0xa4, 0x39, 0x8c },  /* ldy INPT1|$30; sty (Genesis only, Scramble) */
         { 0xa5, 0x09, 0x8d },  /* lda INPT1; sta (Genesis only, Super Cobra Arcade) */
         { 0xa5, 0x09, 0x29 },  /* lda INPT1; and (Genesis only) */
         { 0x25, 0x39, 0x30 },  /* and INPT1|$30; bmi (Genesis only) */
         { 0x25, 0x09, 0x10 }  /* and INPT1; bpl (Genesis only) */
      };

      if (SEARCH_ANY(image, size, signature_0))
         return true;
   }
   else if (port == CONTROLLER_JACK_RIGHT)
   {
      /* check for INPT3 access */
      static const uint8_t signature_0[10][3] = {
         { 0x24, 0x0b, 0x10 },  /* bit INPT3; bpl */
         { 0x24, 0x0b, 0x30 },  /* bit INPT3; bmi */
         { 0xa5, 0x0b, 0x10 },  /* lda INPT3; bpl */
         { 0xa5, 0x0b, 0x30 },  /* lda INPT3; bmi */
         { 0x24, 0x3b, 0x10 },  /* bit INPT3|$30; bpl */
         { 0x24, 0x3b, 0x30 },  /* bit INPT3|$30; bmi */
         { 0xa5, 0x3b, 0x10 },  /* lda INPT3|$30; bpl */
         { 0xa5, 0x3b, 0x30 },  /* lda INPT3|$30; bmi */
         { 0xa6, 0x3b, 0x8e },  /* ldx INPT3|$30; stx */
         { 0x25, 0x0b, 0x10 }  /* and INPT3; bpl (Genesis only) */
      };

      if (SEARCH_ANY(image, size, signature_0))
         return true;
   }
   return false;
}

static bool uses_paddle(const uint8_t *image, size_t size,
                        enum controller_jack port)
{
   if (port == CONTROLLER_JACK_LEFT)
   {
      /* check for INPT0 access */
      static const uint8_t signature_0[12][3] = {
         /* { 0x24, 0x08, 0x10 }, // bit INPT0; bpl (many joystick games too!)
            { 0x24, 0x08, 0x30 }, // bit INPT0; bmi (joystick games: Spike's Peak, Sweat, Turbo!) */
         { 0xa5, 0x08, 0x10 },  /* lda INPT0; bpl (no joystick games) */
         { 0xa5, 0x08, 0x30 },  /* lda INPT0; bmi (no joystick games) */
         /* { 0xb5, 0x08, 0x10 }, // lda INPT0,x; bpl (Duck Attack (graphics)!, Toyshop Trouble (Easter Egg)) */
         { 0xb5, 0x08, 0x30 },  /* lda INPT0,x; bmi (no joystick games) */
         { 0x24, 0x38, 0x10 },  /* bit INPT0|$30; bpl (no joystick games) */
         { 0x24, 0x38, 0x30 },  /* bit INPT0|$30; bmi (no joystick games) */
         { 0xa5, 0x38, 0x10 },  /* lda INPT0|$30; bpl (no joystick games) */
         { 0xa5, 0x38, 0x30 },  /* lda INPT0|$30; bmi (no joystick games) */
         { 0xb5, 0x38, 0x10 },  /* lda INPT0|$30,x; bpl (Circus Atari, old code!) */
         { 0xb5, 0x38, 0x30 },  /* lda INPT0|$30,x; bmi (no joystick games) */
         { 0x68, 0x48, 0x10 },  /* pla; pha; bpl (i.a. Bachelor Party) */
         { 0xa5, 0x08, 0x4c },  /* lda INPT0; jmp (only Backgammon) */
         { 0xa4, 0x38, 0x30 }  /* ldy INPT0; bmi (no joystick games) */
      };
      static const uint8_t signature_1[4][4] = {
         { 0xb9, 0x08, 0x00, 0x30 },  /* lda INPT0,y; bmi (i.a. Encounter at L-5) */
         { 0xb9, 0x38, 0x00, 0x30 },  /* lda INPT0|$30,y; bmi (i.a. SW-Jedi Arena, Video Olympics) */
         { 0xb9, 0x08, 0x00, 0x10 },  /* lda INPT0,y; bpl (Drone Wars) */
         { 0x24, 0x08, 0x30, 0x02 }  /* bit INPT0; bmi +2 (Picnic) */
      };
      static const uint8_t signature_2[4][5] = {
         { 0xb5, 0x38, 0x29, 0x80, 0xd0 },  /* lda INPT0|$30,x; and #$80; bne (Basic Programming) */
         { 0x24, 0x38, 0x85, 0x08, 0x10 },  /* bit INPT0|$30; sta COLUPF, bpl (Fireball) */
         { 0xb5, 0x38, 0x49, 0xff, 0x0a },  /* lda INPT0|$30,x; eor #$ff; asl (Blackjack) */
         { 0xb1, 0xf2, 0x30, 0x02, 0xe6 }  /* lda ($f2),y; bmi...; inc (Warplock) */
      };

      if (SEARCH_ANY(image, size, signature_0))
         return true;

      if (SEARCH_ANY(image, size, signature_1))
         return true;

      if (SEARCH_ANY(image, size, signature_2))
         return true;
   }
   else if (port == CONTROLLER_JACK_RIGHT)
   {
      /* check for INPT2 and indexed INPT0 access */
      static const uint8_t signature_0[17][3] = {
         { 0x24, 0x0a, 0x10 },  /* bit INPT2; bpl (no joystick games) */
         { 0x24, 0x0a, 0x30 },  /* bit INPT2; bmi (no joystick games) */
         { 0xa5, 0x0a, 0x10 },  /* lda INPT2; bpl (no joystick games) */
         { 0xa5, 0x0a, 0x30 },  /* lda INPT2; bmi */
         /* { 0xb5, 0x0a, 0x10 }, // lda INPT2,x; bpl (no paddle games, but Maze Craze) */
         { 0xb5, 0x0a, 0x30 },  /* lda INPT2,x; bmi */
         { 0xb5, 0x08, 0x10 },  /* lda INPT0,x; bpl (no joystick games) */
         { 0xb5, 0x08, 0x30 },  /* lda INPT0,x; bmi (no joystick games) */
         { 0x24, 0x3a, 0x10 },  /* bit INPT2|$30; bpl */
         { 0x24, 0x3a, 0x30 },  /* bit INPT2|$30; bmi */
         { 0xa5, 0x3a, 0x10 },  /* lda INPT2|$30; bpl */
         { 0xa5, 0x3a, 0x30 },  /* lda INPT2|$30; bmi */
         { 0xb5, 0x3a, 0x10 },  /* lda INPT2|$30,x; bpl */
         { 0xb5, 0x3a, 0x30 },  /* lda INPT2|$30,x; bmi */
         { 0xb5, 0x38, 0x10 },  /* lda INPT0|$30,x; bpl  (Circus Atari, old code!) */
         { 0xb5, 0x38, 0x30 },  /* lda INPT0|$30,x; bmi (no joystick games, except G.I. Joe) */
         { 0xa4, 0x3a, 0x30 },  /* ldy INPT2|$30; bmi (no joystick games) */
         { 0xa5, 0x3b, 0x30 }  /* lda INPT3|$30; bmi (only Tac Scan, ports and paddles swapped) */
      };
      static const uint8_t signature_1[1][4] = {
         { 0xb9, 0x38, 0x00, 0x30 },  /* lda INPT0|$30,y; bmi (Video Olympics) */
      };
      static const uint8_t signature_2[3][5] = {
         { 0xb5, 0x38, 0x29, 0x80, 0xd0 },  /* lda INPT0|$30,x; and #$80; bne (Basic Programming) */
         { 0x24, 0x38, 0x85, 0x08, 0x10 },  /* bit INPT2|$30; sta COLUPF, bpl (Fireball, patched at runtime!) */
         { 0xb5, 0x38, 0x49, 0xff, 0x0a }  /* lda INPT0|$30,x; eor #$ff; asl (Blackjack) */
      };

      if (SEARCH_ANY(image, size, signature_0))
         return true;

      if (SEARCH_ANY(image, size, signature_1))
         return true;

      if (SEARCH_ANY(image, size, signature_2))
         return true;
   }

   return false;
}

static bool is_probably_trak_ball(const uint8_t *image, size_t size)
{
   /* check for TrakBall tables */
   static const uint8_t signature[3][6] = {
      { 0x0a, 0x08, 0x08, 0x0a, 0x02, 0x00 },  /* NextTrackTbl (T. Jentzsch) */
      { 0x00, 0x07, 0x87, 0x07, 0x88, 0x01 },  /* .MovementTab_1 (Omegamatrix, SMX7) */
      { 0x00, 0x01, 0x81, 0x01, 0x82, 0x03 }  /* .MovementTab_1 (Omegamatrix) */
   };  /* all pattern checked, only TrakBall matches */

   return SEARCH_ANY(image, size, signature);
}

static bool is_probably_atari_mouse(const uint8_t *image, size_t size)
{
   /* check for Atari Mouse tables */
   static const uint8_t signature[3][6] = {
      { 0x05, 0x07, 0x04, 0x06, 0x0d, 0x0f },  /* NextTrackTbl (T. Jentzsch) */
      { 0x00, 0x87, 0x07, 0x00, 0x08, 0x81 },  /* .MovementTab_1 (Omegamatrix, SMX7) */
      { 0x00, 0x81, 0x01, 0x00, 0x02, 0x83 }  /* .MovementTab_1 (Omegamatrix) */
   };  /* all pattern checked, only Atari Mouse matches */

   return SEARCH_ANY(image, size, signature);
}

static bool is_probably_amiga_mouse(const uint8_t *image, size_t size)
{
   /* check for Amiga Mouse tables */
   static const uint8_t signature[4][6] = {
      { 0x0c, 0x08, 0x04, 0x00, 0x0d, 0x09 },  /* NextTrackTbl (T. Jentzsch) */
      { 0x00, 0x88, 0x07, 0x01, 0x08, 0x00 },  /* .MovementTab_1 (Omegamatrix, SMX7) */
      { 0x00, 0x82, 0x01, 0x03, 0x02, 0x00 },  /* .MovementTab_1 (Omegamatrix) */
      { 0x04, 0x00, 0x00, 0x00, 0x05, 0x01}  /* NextTrackTbl (T. Jentzsch, MCTB) */
   };  /* all pattern checked, only Amiga Mouse matches */

   return SEARCH_ANY(image, size, signature);
}

static bool is_probably_save_key(const uint8_t *image, size_t size,
                                 enum controller_jack port)
{
   /* check for known SaveKey code, only supports right port */
   if (port == CONTROLLER_JACK_RIGHT)
   {
      static const uint8_t signature[4][9] = {
        {  /* from I2C_START (i2c.inc) */
            0xa9, 0x08,  /* lda #I2C_SCL_MASK */
            0x8d, 0x80, 0x02,  /* sta SWCHA */
            0xa9, 0x0c,  /* lda #I2C_SCL_MASK|I2C_SDA_MASK */
            0x8d, 0x81  /* sta SWACNT */
         },
         {  /* from I2C_START (i2c_v2.1..3.inc) */
            0xa9, 0x18,  /* #(I2C_SCL_MASK|I2C_SDA_MASK)*2 */
            0x8d, 0x80, 0x02,  /* sta SWCHA */
            0x4a,  /* lsr */
            0x8d, 0x81, 0x02  /* sta SWACNT */
         },
         {  /* from I2C_START (Strat-O-Gems) */
            0xa2, 0x08,  /* ldx #I2C_SCL_MASK */
            0x8e, 0x80, 0x02,  /* stx SWCHA */
            0xa2, 0x0c,  /* ldx #I2C_SCL_MASK|I2C_SDA_MASK */
            0x8e, 0x81  /* stx SWACNT */
         },
         {  /* from I2C_START (AStar, Fall Down, Go Fish!) */
            0xa9, 0x08,  /* lda #I2C_SCL_MASK */
            0x8d, 0x80, 0x02,  /* sta SWCHA */
            0xea,  /* nop */
            0xa9, 0x0c,  /* lda #I2C_SCL_MASK|I2C_SDA_MASK */
            0x8d  /* sta SWACNT */
         }
      };

      if (SEARCH_ANY(image, size, signature))
         return true;
   }

   return false;
}

static bool is_probably_light_gun(const uint8_t *image, size_t size,
                                  enum controller_jack port)
{
   if (port == CONTROLLER_JACK_LEFT)
   {
      /* check for INPT4 after NOPs access */
      static const uint8_t signature[2][6] = {
         { 0xea, 0xea, 0xea, 0x24, 0x0c, 0x10 },
         { 0xea, 0xea, 0xea, 0x24, 0x3c, 0x10 }
      };  /* all pattern checked, only 'Sentinel' and 'Shooting Arcade' match */

      return SEARCH_ANY(image, size, signature);
   }
   else if (port == CONTROLLER_JACK_RIGHT)
   {
      /* check for INPT5 after NOPs access */
      static const uint8_t signature[2][6] = {
         { 0xea, 0xea, 0xea, 0x24, 0x0d, 0x10 },
         { 0xea, 0xea, 0xea, 0x24, 0x3d, 0x10 }
      };  /* all pattern checked, only 'Bobby is Hungry' matches */

      if (SEARCH_ANY(image, size, signature))
         return true;
   }
   return false;
}

static bool is_probably_quad_tari(const uint8_t *image, size_t size,
                                  enum controller_jack port)
{
   {
      static const uint8_t signatureBoth[3][8] = {
         { 0x1B, 0x1F, 0x0B, 0x0E, 0x1E, 0x0B, 0x1C, 0x13 },  /* Champ Games */
         { 0x1c, 0x20, 0x0C, 0x0F, 0x1F, 0x0C, 0x1D, 0x14 },  /* RobotWar-2684 */
         { 'Q', 'U', 'A', 'D', 'T', 'A', 'R', 'I' }
      };  /* "QUADTARI" */

      if (SEARCH_ANY(image, size, signatureBoth))
         return true;
   }

   if (port == CONTROLLER_JACK_LEFT)
   {
      static const uint8_t signature[5] = { 'Q', 'U', 'A', 'D', 'L' };

      return search_for_bytes(image, size, signature, 5, 1);
   }
   else if (port == CONTROLLER_JACK_RIGHT)
   {
      static const uint8_t signature[5] = { 'Q', 'U', 'A', 'D', 'R' };

      return search_for_bytes(image, size, signature, 5, 1);
   }
   return false;
}

static bool is_probably_kid_vid(const uint8_t *image, size_t size,
                                enum controller_jack port)
{
   if (port == CONTROLLER_JACK_RIGHT)
   {
      static const uint8_t signature[5] = {0xA9, 0x03, 0x8D, 0x81, 0x02};

      return search_for_bytes(image, size, signature, 5, 1);
   }
   return false;
}

static enum controller_type detect_controller(const uint8_t *image, size_t size,
                                              enum controller_jack port,
                                              bool is_quad_tari)
{
   if (is_probably_save_key(image, size, port))
      return CONTROLLER_SAVE_KEY;
   if (!is_quad_tari && is_probably_quad_tari(image, size, port))
      return CONTROLLER_QUAD_TARI;

   if (uses_joystick_button(image, size, port))
   {
      if (is_probably_trak_ball(image, size))
         return CONTROLLER_TRAK_BALL;
      if (is_probably_atari_mouse(image, size))
         return CONTROLLER_ATARI_MOUSE;
      if (is_probably_amiga_mouse(image, size))
         return CONTROLLER_AMIGA_MOUSE;
      if (uses_keyboard(image, size, port))  /* must be detected before Genesis! */
         return uses_joystick_directions(image, size)
              ? CONTROLLER_JOY_2B_PLUS : CONTROLLER_KEYBOARD;
      if (uses_genesis_button(image, size, port))
         return CONTROLLER_GENESIS;
      if (is_probably_light_gun(image, size, port))
         return CONTROLLER_LIGHTGUN;
      /* games which support joystick and paddles: prefer paddles here */
      if (uses_paddle(image, size, port))
         return CONTROLLER_PADDLES;
   }
   else
   {
      if (uses_paddle(image, size, port))
         return CONTROLLER_PADDLES;
      if (is_probably_kid_vid(image, size, port))
         return CONTROLLER_KID_VID;
      if (is_quad_tari)  /* currently most likely assumption */
         return CONTROLLER_PADDLES;
   }

   /* TODO: BOOSTERGRIP, DRIVING, COMPUMATE, MINDLINK, ATARIVOX
      not detectable: PADDLES_IAXIS, PADDLES_IAXDR */
   return CONTROLLER_JOYSTICK;
}

enum controller_type rom_detect_controller(const uint8_t *image, size_t size,
                                           enum controller_type type,
                                           enum controller_jack port,
                                           bool always, bool is_quad_tari)
{
   char text[96];
   enum controller_type detected;

   if (type != CONTROLLER_UNKNOWN && !always)
      return type;

   detected = detect_controller(image, size, port, is_quad_tari);
   if (type != CONTROLLER_UNKNOWN && type != detected)
      fprintf(stderr, "Controller auto-detection not consistent: %s, %s\n",
              controller_list[type].name, controller_list[detected].name);

   snprintf(text, sizeof(text), "'%s' detected for %s port",
            controller_list[detected].name,
            port == CONTROLLER_JACK_LEFT ? "left" : "right");
   logger_debug(text);

   return detected;
}
