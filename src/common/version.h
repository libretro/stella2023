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

#ifndef STELLA_VERSION_H
#define STELLA_VERSION_H

#define STELLA_VERSION "7.0_pre"
#define STELLA_BUILD "7293"

/* What it was compiled for */
#if defined(__i386__) || defined(_M_IX86)
#define STELLA_PROCESSOR "i386"
#elif defined(__x86_64__) || defined(_WIN64)
#define STELLA_PROCESSOR "x86_64"
#elif defined(__powerpc__) || defined(__ppc__)
#define STELLA_PROCESSOR "ppc"
#elif defined(__arm__) || defined(__thumb__)
#define STELLA_PROCESSOR "arm32"
#elif defined(__aarch64__)
#define STELLA_PROCESSOR "arm64"
#else
#define STELLA_PROCESSOR "NOARCH"
#endif

#endif
