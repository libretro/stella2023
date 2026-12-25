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

#ifndef RNG_H
#define RNG_H

#include <stdint.h>

/**
  A quick-and-dirty random number generator, based on information in
  Chapter 7 of "Numerical Recipes in C". It's a simple linear congruential
  generator; its state is the last number it has answered.

  @author  Bradford W. Mott
*/
typedef struct rng
{
   uint32_t value;
} rng_t;

/* Start a different sequence of random numbers. */
#define rng_seed(r, seed) ((void)((r)->value = (uint32_t)(seed)))

/* Answer the next random number. */
#define rng_next(r) ((r)->value = ((r)->value * 2416 + 374441) % 1771875)

#endif
