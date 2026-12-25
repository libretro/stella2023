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

#include <lrc_hash.h>

#include "md5_text.h"

void md5_text(const uint8_t *data, size_t size, char text[MD5_TEXT_SIZE])
{
   static const char digits[] = "0123456789abcdef";
   unsigned char digest[16];
   MD5_CTX ctx;
   int i;

   MD5_Init(&ctx);
   MD5_Update(&ctx, data, (unsigned long)size);
   MD5_Final(digest, &ctx);

   for (i = 0; i < 16; i++)
   {
      text[2 * i]     = digits[digest[i] >> 4];
      text[2 * i + 1] = digits[digest[i] & 15];
   }
   text[32] = '\0';
}
