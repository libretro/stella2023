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

#ifndef HIGH_SCORES_H
#define HIGH_SCORES_H

#include <stddef.h>
#include <stdint.h>

#include <boolean.h>
#include <retro_common_api.h>

#include "console.h"
#include "md5_text.h"
#include "store.h"

RETRO_BEGIN_DECLS

/**
  High scores for games that can't save them. Where a game has its score, the
  variation that is played, and maybe one more value (as the round that was
  reached) is in its property PROP_CART_HIGHSCORE, a JSON object.
*/

#define HIGH_SCORE_RANKS           10
#define HIGH_SCORE_MAX_DIGITS      8
#define HIGH_SCORE_MAX_ADDRESSES   4      /* with two digits each */
#define HIGH_SCORE_MAX_VARIATIONS  256
#define HIGH_SCORE_NO_VALUE        (-1)

typedef struct high_score_props
{
   uint32_t num_variations;
   uint32_t digits;
   uint32_t trailing_zeroes;  /* that the game shows, but doesn't have */
   uint16_t addresses[HIGH_SCORE_MAX_ADDRESSES];      /* from the highest digits on */
   uint16_t variation_address;                        /* 0 if there is none */
   uint16_t special_address;
   bool is_bcd;
   bool is_inverted;          /* the lowest one is the best */
   bool is_variation_bcd;
   bool is_variation_zero_based;
   bool is_special_bcd;
   bool is_special_zero_based;
   const char *special;       /* what the other value is */
   const char *notes;
   char *memory;              /* of these two; NULL if they are lent */
} high_score_props_t;

/* What isn't in 'text' gets its default. False if there are no addresses for the
   score. To be freed in any case. */
bool high_score_props_read(high_score_props_t *props, const char *text);
void high_score_props_free(high_score_props_t *props);
/* To be freed; NULL if there is no memory */
char *high_score_props_write(const high_score_props_t *props);
/* Different ones have other scores. */
void high_score_props_md5(const high_score_props_t *props, char text[MD5_TEXT_SIZE]);

/* The addresses that this many digits need */
#define high_score_num_addresses(digits, trailing_zeroes) \
   ((digits) > (trailing_zeroes) ? ((digits) - (trailing_zeroes) + 1) / 2 : 0)

/* What the game has now; all are HIGH_SCORE_NO_VALUE if that can't be told. The
   console may be NULL. */
int high_score_peek(const console_t *console, uint16_t address);
int32_t high_score_now(const console_t *console, const high_score_props_t *props);
int high_score_variation(const console_t *console, const high_score_props_t *props);
int high_score_special(const console_t *console, const high_score_props_t *props);
/* 'value' as one of up to 'max' */
int high_score_convert(int value, unsigned max, bool is_bcd, bool is_zero_based);

#define HIGH_SCORE_TEXT_SIZE 32
/* With leading spaces for a 'width' */
void high_score_format(const high_score_props_t *props, int32_t score, int width,
      char text[HIGH_SCORE_TEXT_SIZE]);

typedef struct high_score
{
   int32_t score;             /* 0 if there is none */
   int32_t special;
   char name[64];
   char date[24];
} high_score_t;

typedef struct high_scores
{
   high_score_t ranks[HIGH_SCORE_RANKS];
} high_scores_t;

enum high_scores_status
{
   HIGH_SCORES_OK,            /* also if there are none yet */
   HIGH_SCORES_INCOMPATIBLE,  /* from another version of Stella */
   HIGH_SCORES_INVALID
};

/* For a variation of a ROM; 'store' may be NULL. There are none if they can't be
   used. */
enum high_scores_status high_scores_load(high_scores_t *scores, const store_t *store,
      const char *md5, int variation, const high_score_props_t *props);
void high_scores_save(const high_scores_t *scores, const store_t *store, const char *md5,
      int variation, const high_score_props_t *props);

/* The rank is free after that, or gone. */
void high_scores_insert(high_scores_t *scores, int rank);
void high_scores_remove(high_scores_t *scores, int rank);
/* The rank of a new one, or -1 */
int high_scores_find_rank(const high_scores_t *scores, int32_t score, int32_t special,
      bool is_inverted);

RETRO_END_DECLS

#endif /* HIGH_SCORES_H */
