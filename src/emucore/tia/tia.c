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
#include <stdlib.h>
#include <string.h>

#include <compat/intrinsics.h>
#include <retro_inline.h>
#include <string/stdstring.h>

#include "tia.h"
#include "controller.h"
#include "m6502.h"
#include "m6532.h"
#include "draw_counter_decodes.h"

#if defined(__GNUC__)
#define TIA_INLINE static __inline__ __attribute__((always_inline))
#elif defined(_MSC_VER)
#define TIA_INLINE static __forceinline
#else
#define TIA_INLINE static INLINE
#endif

/* Colour clocks a write takes to have its effect. */
#define DELAY_HMOVE          6
#define DELAY_PF             2
#define DELAY_GRP            1
#define DELAY_SHUFFLE_PLAYER 1
#define DELAY_SHUFFLE_BALL   1
#define DELAY_HMP            2
#define DELAY_HMM            2
#define DELAY_HMBL           2
#define DELAY_HMCLR          2
#define DELAY_REFP           1
#define DELAY_ENABL          1
#define DELAY_ENAM           1
#define DELAY_VBLANK         1

/* What a position counter is set to by a RESxx strobe. */
#define RESX_COUNTER_HBLANK      159
#define RESX_COUNTER_LATE_HBLANK 158
#define RESX_COUNTER_FRAME       157

#define RESX_LATE_HBLANK_THRESHOLD (TIA_H_CYCLES - 3)

/* Colour clocks from the start of a copy to its first pixel. */
#define MISSILE_RENDER_COUNTER_OFFSET (-4)
#define BALL_RENDER_COUNTER_OFFSET    (-4)
#define PLAYER_RENDER_COUNTER_OFFSET  (-5)

#define is_on(object) (((object)->collision & 0x8000) != 0)

#define schedule_collision_update(tia) ((void)((tia)->collision_update_scheduled = true))

static const uint8_t object_widths[4] = { 1, 2, 4, 8 };

static uint8_t load_width(serializer_t *in)
{
   const uint8_t width = serializer_get_byte(in);
   return width >= 8 ? 8 : width >= 4 ? 4 : width >= 2 ? 2 : 1;
}

/* Odd colours are what a PAL television shows without colour. */
#define apply_color_loss_to(tia, value) \
   ((tia)->color_loss_active ? ((value) |= 0x01) : ((value) &= 0xfe))

/* ---------------------------------------------------------------------- */
/* Background                                                             */
/* ---------------------------------------------------------------------- */

static void background_reset(tia_background_t *bk)
{
   bk->color         = 0;
   bk->object_color  = 0;
   bk->debug_color   = 0;
   bk->debug_enabled = false;
}

static void background_apply_colors(const tia_t *tia, tia_background_t *bk)
{
   if (!bk->debug_enabled)
   {
      apply_color_loss_to(tia, bk->object_color);
      bk->color = bk->object_color;
   }
   else
      bk->color = bk->debug_color;
}

static void background_set_color(tia_t *tia, tia_background_t *bk, uint8_t color)
{
   if (color != bk->object_color)
      tia_flush_line_cache(tia);

   bk->object_color = color;
   background_apply_colors(tia, bk);
}

static void background_set_debug_color(tia_t *tia, tia_background_t *bk, uint8_t color)
{
   tia_flush_line_cache(tia);
   bk->debug_color = color;
   background_apply_colors(tia, bk);
}

static void background_enable_debug_colors(tia_t *tia, tia_background_t *bk, bool enabled)
{
   tia_flush_line_cache(tia);
   bk->debug_enabled = enabled;
   background_apply_colors(tia, bk);
}

static void background_apply_color_loss(tia_t *tia, tia_background_t *bk)
{
   tia_flush_line_cache(tia);
   background_apply_colors(tia, bk);
}

static void background_save(const tia_background_t *bk, serializer_t *out)
{
   serializer_put_byte(out, bk->color);
   serializer_put_byte(out, bk->object_color);
   serializer_put_byte(out, bk->debug_color);
   serializer_put_bool(out, bk->debug_enabled);
}

static void background_load(const tia_t *tia, tia_background_t *bk, serializer_t *in)
{
   bk->color         = serializer_get_byte(in);
   bk->object_color  = serializer_get_byte(in);
   bk->debug_color   = serializer_get_byte(in);
   bk->debug_enabled = serializer_get_bool(in);

   background_apply_colors(tia, bk);
}

/* ---------------------------------------------------------------------- */
/* Playfield                                                              */
/* ---------------------------------------------------------------------- */

/* They never change */
#define skip_collision_masks(in) \
   ((void)serializer_get_int(in), (void)serializer_get_int(in))

#define playfield_update_pattern(pf) \
   ((void)((pf)->effective_pattern = (pf)->is_suppressed ? 0 : (pf)->pattern))

#define playfield_update_score_haste(pf) \
   ((void)((pf)->score_haste = ((pf)->score_mode && (pf)->score_glitch) ? 1 : 0))

static void playfield_reset(tia_playfield_t *pf)
{
   pf->pattern   = 0;
   pf->reflected = false;
   pf->refp      = false;

   pf->pf0 = 0;
   pf->pf1 = 0;
   pf->pf2 = 0;

   pf->x = 0;

   pf->object_color  = 0;
   pf->debug_color   = 0;
   pf->color_left    = 0;
   pf->color_right   = 0;
   pf->color_p0      = 0;
   pf->color_p1      = 0;
   pf->score_mode    = false;
   pf->score_glitch  = false;
   pf->score_haste   = 0;
   pf->debug_enabled = false;

   pf->collision = 0;

   playfield_update_pattern(pf);
}

static void playfield_apply_colors(const tia_t *tia, tia_playfield_t *pf)
{
   if (pf->debug_enabled)
      pf->color_left = pf->color_right = pf->debug_color;
   else if (!pf->score_mode)
   {
      apply_color_loss_to(tia, pf->object_color);
      pf->color_left = pf->color_right = pf->object_color;
   }
   else
   {
      apply_color_loss_to(tia, pf->color_p0);
      apply_color_loss_to(tia, pf->color_p1);
      pf->color_left  = pf->color_p0;
      pf->color_right = pf->color_p1;
   }
}

static void playfield_pf0(tia_t *tia, tia_playfield_t *pf, uint8_t value)
{
   if (pf->pf0 == value >> 4)
      return;

   tia_flush_line_cache(tia);

   pf->pattern = (pf->pattern & 0x000FFFF0) | (value >> 4);
   pf->pf0     = value >> 4;

   playfield_update_pattern(pf);
}

static void playfield_pf1(tia_t *tia, tia_playfield_t *pf, uint8_t value)
{
   if (pf->pf1 == value)
      return;

   tia_flush_line_cache(tia);

   pf->pattern = (pf->pattern & 0x000FF00F)
      | ((value & 0x80) >> 3)
      | ((value & 0x40) >> 1)
      | ((value & 0x20) << 1)
      | ((value & 0x10) << 3)
      | ((value & 0x08) << 5)
      | ((value & 0x04) << 7)
      | ((value & 0x02) << 9)
      | ((value & 0x01) << 11);

   pf->pf1 = value;
   playfield_update_pattern(pf);
}

static void playfield_pf2(tia_t *tia, tia_playfield_t *pf, uint8_t value)
{
   if (pf->pf2 == value)
      return;

   tia_flush_line_cache(tia);

   pf->pattern = (pf->pattern & 0x00000FFF) | ((uint32_t)value << 12);
   pf->pf2     = value;

   playfield_update_pattern(pf);
}

static void playfield_ctrlpf(tia_t *tia, tia_playfield_t *pf, uint8_t value)
{
   const bool reflected  = (value & 0x01) != 0;
   const bool score_mode = (value & 0x06) == 0x02;

   if (pf->reflected == reflected && pf->score_mode == score_mode)
      return;

   tia_flush_line_cache(tia);

   pf->reflected  = reflected;
   pf->score_mode = score_mode;
   playfield_update_score_haste(pf);
   playfield_apply_colors(tia, pf);
}

static void playfield_set_color(tia_t *tia, tia_playfield_t *pf, uint8_t color)
{
   if (color != pf->object_color && !pf->score_mode)
      tia_flush_line_cache(tia);

   pf->object_color = color;
   playfield_apply_colors(tia, pf);
}

static void playfield_set_color_p0(tia_t *tia, tia_playfield_t *pf, uint8_t color)
{
   if (color != pf->color_p0 && pf->score_mode)
      tia_flush_line_cache(tia);

   pf->color_p0 = color;
   playfield_apply_colors(tia, pf);
}

static void playfield_set_color_p1(tia_t *tia, tia_playfield_t *pf, uint8_t color)
{
   if (color != pf->color_p1 && pf->score_mode)
      tia_flush_line_cache(tia);

   pf->color_p1 = color;
   playfield_apply_colors(tia, pf);
}

static void playfield_set_score_glitch(tia_playfield_t *pf, bool enable)
{
   pf->score_glitch = enable;
   playfield_update_score_haste(pf);
}

static void playfield_set_debug_color(tia_t *tia, tia_playfield_t *pf, uint8_t color)
{
   tia_flush_line_cache(tia);
   /* The three registers are told apart by brightness, keep room for that. */
   if ((color & 0xe) == 0xe)
      color -= 2;
   if ((color & 0xe) == 0x0)
      color += 2;
   pf->debug_color = color;
   playfield_apply_colors(tia, pf);
}

static void playfield_enable_debug_colors(tia_t *tia, tia_playfield_t *pf, bool enabled)
{
   tia_flush_line_cache(tia);
   pf->debug_enabled = enabled;
   playfield_apply_colors(tia, pf);
}

static void playfield_apply_color_loss(tia_t *tia, tia_playfield_t *pf)
{
   tia_flush_line_cache(tia);
   playfield_apply_colors(tia, pf);
}

static uint8_t playfield_color(const tia_playfield_t *pf)
{
   const bool left = pf->x < (uint16_t)(TIA_H_PIXEL / 2 - pf->score_haste);

   if (!pf->debug_enabled)
      return left ? pf->color_left : pf->color_right;

   if (left)
   {
      if (pf->x < 16)
         return pf->debug_color - 2;    /* PF0 */
      if (pf->x < 48)
         return pf->debug_color;        /* PF1 */
   }
   else if (!pf->reflected)
   {
      if (pf->x < TIA_H_PIXEL / 2 + 16)
         return pf->debug_color - 2;    /* PF0 */
      if (pf->x < TIA_H_PIXEL / 2 + 48)
         return pf->debug_color;        /* PF1 */
   }
   else
   {
      if (pf->x < TIA_H_PIXEL / 2 + 32)
         return pf->debug_color - 2;    /* PF2 */
      if (pf->x < TIA_H_PIXEL / 2 + 64)
         return pf->debug_color;        /* PF1 */
   }

   return pf->debug_color + 2;          /* PF2/PF0 */
}

TIA_INLINE void playfield_tick(tia_playfield_t *pf, uint32_t x)
{
   uint32_t current_pixel;

   pf->x = x;

   /* Reflected is only evaluated at x = 0 and at the centre. */
   if (x == TIA_H_PIXEL / 2 - 1 || x == 0)
      pf->refp = pf->reflected;

   if (x & 0x03)
      return;

   if (pf->effective_pattern == 0)
      current_pixel = 0;
   else if (x < TIA_H_PIXEL / 2 - 1)
      current_pixel = pf->effective_pattern & (1 << (x >> 2));
   /* 'x' is beyond the line when the counter hasn't got to its start yet */
   else if (pf->refp)
      current_pixel = pf->effective_pattern & (1U << ((39 - (x >> 2)) & 31));
   else
      current_pixel = pf->effective_pattern & (1U << (((x >> 2) - 20) & 31));

   pf->collision = current_pixel ? pf->collision_mask_enabled : pf->collision_mask_disabled;
}

static void playfield_save(const tia_playfield_t *pf, serializer_t *out)
{
   serializer_put_int(out, pf->collision);
   serializer_put_int(out, pf->collision_mask_disabled);
   serializer_put_int(out, pf->collision_mask_enabled);

   serializer_put_bool(out, pf->is_suppressed);

   serializer_put_byte(out, pf->color_left);
   serializer_put_byte(out, pf->color_right);
   serializer_put_byte(out, pf->color_p0);
   serializer_put_byte(out, pf->color_p1);
   serializer_put_byte(out, pf->object_color);
   serializer_put_byte(out, pf->debug_color);
   serializer_put_bool(out, pf->debug_enabled);

   serializer_put_byte(out, pf->score_mode ? 1 : 0);
   serializer_put_bool(out, pf->score_glitch);

   serializer_put_int(out, pf->pattern);
   serializer_put_int(out, pf->effective_pattern);
   serializer_put_bool(out, pf->refp);
   serializer_put_bool(out, pf->reflected);

   serializer_put_byte(out, pf->pf0);
   serializer_put_byte(out, pf->pf1);
   serializer_put_byte(out, pf->pf2);

   serializer_put_int(out, pf->x);
}

static void playfield_load(const tia_t *tia, tia_playfield_t *pf, serializer_t *in)
{
   pf->collision               = serializer_get_int(in);
   skip_collision_masks(in);

   pf->is_suppressed = serializer_get_bool(in);

   pf->color_left    = serializer_get_byte(in);
   pf->color_right   = serializer_get_byte(in);
   pf->color_p0      = serializer_get_byte(in);
   pf->color_p1      = serializer_get_byte(in);
   pf->object_color  = serializer_get_byte(in);
   pf->debug_color   = serializer_get_byte(in);
   pf->debug_enabled = serializer_get_bool(in);

   pf->score_mode   = serializer_get_byte(in) == 1;
   pf->score_glitch = serializer_get_bool(in);
   playfield_update_score_haste(pf);

   pf->pattern           = serializer_get_int(in);
   pf->effective_pattern = serializer_get_int(in);
   pf->refp              = serializer_get_bool(in);
   pf->reflected         = serializer_get_bool(in);

   pf->pf0 = serializer_get_byte(in);
   pf->pf1 = serializer_get_byte(in);
   pf->pf2 = serializer_get_byte(in);

   pf->x = serializer_get_int(in);

   playfield_apply_colors(tia, pf);
   playfield_update_pattern(pf);
}

/* ---------------------------------------------------------------------- */
/* Missiles                                                               */
/* ---------------------------------------------------------------------- */

#define missile_update_collision(ms) \
   ((void)((ms)->collision = ((ms)->is_visible && (ms)->is_enabled) \
      ? (ms)->collision_mask_enabled : (ms)->collision_mask_disabled))

static void missile_reset(tia_missile_t *ms)
{
   ms->decodes                  = draw_counter_decodes[ms->decodes_offset];
   ms->is_enabled               = false;
   ms->enam                     = false;
   ms->resmp                    = 0;
   ms->hmm_clocks               = 0;
   ms->counter                  = 0;
   ms->is_moving                = false;
   ms->width                    = 1;
   ms->effective_width          = 1;
   ms->is_rendering             = false;
   ms->is_visible               = false;
   ms->render_counter           = 0;
   ms->copy                     = 1;
   ms->color                    = 0;
   ms->object_color             = 0;
   ms->debug_color              = 0;
   ms->debug_enabled            = false;
   ms->collision                = ms->collision_mask_disabled;
   ms->inverted_phase_clock     = false;
   ms->use_inverted_phase_clock = false;
}

static void missile_update_enabled(tia_t *tia, tia_missile_t *ms)
{
   ms->is_enabled = !ms->is_suppressed && ms->enam && !ms->resmp;

   missile_update_collision(ms);
   schedule_collision_update(tia);
}

static void missile_apply_colors(const tia_t *tia, tia_missile_t *ms)
{
   if (!ms->debug_enabled)
   {
      apply_color_loss_to(tia, ms->object_color);
      ms->color = ms->object_color;
   }
   else
      ms->color = ms->debug_color;
}

static void missile_enam(tia_t *tia, tia_missile_t *ms, uint8_t value)
{
   const bool old_enam = ms->enam;

   ms->enam = (value & 0x02) != 0;

   if (old_enam != ms->enam)
   {
      tia_flush_line_cache(tia);

      missile_update_enabled(tia, ms);
   }
}

#define missile_hmm(ms, value) ((void)((ms)->hmm_clocks = ((value) >> 4) ^ 0x08))

static void missile_resm(tia_missile_t *ms, uint8_t counter, bool hblank)
{
   ms->counter = counter;

   if (!ms->is_rendering)
      return;

   if (ms->render_counter < 0)
   {
      ms->render_counter = MISSILE_RENDER_COUNTER_OFFSET + (counter - 157);
      return;
   }

   /* The copy being drawn is cut short or moves with the strobe. */
   switch (ms->width)
   {
      case 8:
         ms->render_counter = (counter - 157) + ((ms->render_counter >= 4) ? 4 : 0);
         break;

      case 4:
         ms->render_counter = (counter - 157);
         break;

      case 2:
         if (hblank)
            ms->is_rendering = ms->render_counter > 1;
         else if (ms->render_counter == 0)
            ++ms->render_counter;
         break;

      default:
         if (hblank)
            ms->is_rendering = ms->render_counter > 0;
         break;
   }
}

/* Where a missile locked to its player (RESMP) is released. */
static uint8_t player_resp_clock(const tia_player_t *pl)
{
   switch (pl->divider)
   {
      case 2:
         return (pl->counter + TIA_H_PIXEL - 8) % TIA_H_PIXEL;

      case 4:
         return (pl->counter + TIA_H_PIXEL - 12) % TIA_H_PIXEL;

      default:
         return (pl->counter + TIA_H_PIXEL - 5) % TIA_H_PIXEL;
   }
}

static void missile_resmp(tia_t *tia, tia_missile_t *ms, uint8_t value,
                          const tia_player_t *player)
{
   const uint8_t resmp = value & 0x02;

   if (resmp == ms->resmp)
      return;

   tia_flush_line_cache(tia);

   ms->resmp = resmp;

   if (!ms->resmp)
      ms->counter = player_resp_clock(player);

   missile_update_enabled(tia, ms);
}

static void missile_nusiz(tia_missile_t *ms, uint8_t value)
{
   ms->decodes_offset = value & 0x07;
   ms->width          = object_widths[(value & 0x30) >> 4];
   ms->decodes        = draw_counter_decodes[ms->decodes_offset];

   if (ms->is_rendering && ms->render_counter >= ms->width)
      ms->is_rendering = false;
}

static void missile_next_line(tia_missile_t *ms)
{
   ms->is_visible = ms->is_rendering && (ms->render_counter >= 0);
   missile_update_collision(ms);
}

static void missile_set_color(tia_t *tia, tia_missile_t *ms, uint8_t color)
{
   if (color != ms->object_color && ms->is_enabled)
      tia_flush_line_cache(tia);

   ms->object_color = color;
   missile_apply_colors(tia, ms);
}

static void missile_set_debug_color(tia_t *tia, tia_missile_t *ms, uint8_t color)
{
   tia_flush_line_cache(tia);
   ms->debug_color = color;
   missile_apply_colors(tia, ms);
}

static void missile_enable_debug_colors(tia_t *tia, tia_missile_t *ms, bool enabled)
{
   tia_flush_line_cache(tia);
   ms->debug_enabled = enabled;
   missile_apply_colors(tia, ms);
}

static void missile_apply_color_loss(tia_t *tia, tia_missile_t *ms)
{
   tia_flush_line_cache(tia);
   missile_apply_colors(tia, ms);
}

/* With fixed colours, the copies of an object differ in brightness. */
#define copy_color(object) \
   ((uint8_t)(!(object)->debug_enabled ? (object)->color \
      : (object)->copy == 2 ? (object)->color - 2 \
      : (object)->copy == 3 ? (object)->color + 2 : (object)->color))

TIA_INLINE void missile_tick(tia_missile_t *ms, uint8_t hclock, bool is_receiving_mclock)
{
   if (ms->use_inverted_phase_clock && ms->inverted_phase_clock)
   {
      ms->inverted_phase_clock = false;
      return;
   }

   ms->is_visible =
      ms->is_rendering &&
      (ms->render_counter >= 0 || (ms->is_moving && is_receiving_mclock &&
         ms->render_counter == -1 && ms->width < 4 && ((hclock + 1) % 4 == 3)));

   missile_update_collision(ms);

   if (ms->decodes[ms->counter] && !ms->resmp)
   {
      ms->is_rendering   = true;
      ms->render_counter = MISSILE_RENDER_COUNTER_OFFSET;
      ms->copy           = ms->decodes[ms->counter];
   }
   else if (ms->is_rendering)
   {
      if (ms->render_counter == -1)
      {
         if (ms->is_moving && is_receiving_mclock)
         {
            /* Movement pulses that arrive while the copy starts widen or
               swallow it: the starfield effect. */
            switch ((hclock + 1) % 4)
            {
               case 3:
                  ms->effective_width = ms->width == 1 ? 2 : ms->width;
                  if (ms->width < 4)
                     ++ms->render_counter;
                  break;

               case 2:
                  ms->effective_width = 0;
                  break;

               default:
                  ms->effective_width = ms->width;
                  break;
            }
         }
         else
            ms->effective_width = ms->width;
      }

      if (++ms->render_counter >= (ms->is_moving ? ms->effective_width : ms->width))
         ms->is_rendering = false;
   }

   if (++ms->counter >= TIA_H_PIXEL)
      ms->counter = 0;
}

TIA_INLINE void missile_movement_tick(tia_missile_t *ms, uint8_t clock, uint8_t hclock,
                                      bool hblank)
{
   if (!ms->is_moving)
      return;

   if (clock == ms->hmm_clocks)
      ms->is_moving = false;
   else
   {
      if (hblank)
         missile_tick(ms, hclock, false);
      ms->inverted_phase_clock = !hblank;
   }
}

uint8_t tia_missile_position(const tia_t *tia, const tia_missile_t *ms)
{
   /* The position is where the counter wraps, relative to the beam. */
   return (317 - ms->counter - MISSILE_RENDER_COUNTER_OFFSET + tia_position(tia)) % TIA_H_PIXEL;
}

static void missile_save(const tia_missile_t *ms, serializer_t *out)
{
   serializer_put_int(out, ms->collision);
   serializer_put_int(out, ms->collision_mask_disabled);
   serializer_put_int(out, ms->collision_mask_enabled);

   serializer_put_bool(out, ms->is_enabled);
   serializer_put_bool(out, ms->is_suppressed);
   serializer_put_bool(out, ms->enam);
   serializer_put_byte(out, ms->resmp);

   serializer_put_byte(out, ms->hmm_clocks);
   serializer_put_byte(out, ms->counter);
   serializer_put_bool(out, ms->is_moving);
   serializer_put_byte(out, ms->width);
   serializer_put_byte(out, ms->effective_width);

   serializer_put_bool(out, ms->is_visible);
   serializer_put_bool(out, ms->is_rendering);
   serializer_put_byte(out, (uint8_t)ms->render_counter);
   serializer_put_byte(out, (uint8_t)ms->copy);

   serializer_put_byte(out, ms->decodes_offset);

   serializer_put_byte(out, ms->color);
   serializer_put_byte(out, ms->object_color);
   serializer_put_byte(out, ms->debug_color);
   serializer_put_bool(out, ms->debug_enabled);
   serializer_put_bool(out, ms->inverted_phase_clock);
}

static void missile_load(const tia_t *tia, tia_missile_t *ms, serializer_t *in)
{
   ms->collision               = serializer_get_int(in);
   skip_collision_masks(in);

   ms->is_enabled    = serializer_get_bool(in);
   ms->is_suppressed = serializer_get_bool(in);
   ms->enam          = serializer_get_bool(in);
   ms->resmp         = serializer_get_byte(in);

   ms->hmm_clocks      = serializer_get_byte(in);
   ms->counter         = serializer_get_byte(in) % TIA_H_PIXEL;
   ms->is_moving       = serializer_get_bool(in);
   ms->width           = load_width(in);
   ms->effective_width = serializer_get_byte(in);

   ms->is_visible     = serializer_get_bool(in);
   ms->is_rendering   = serializer_get_bool(in);
   ms->render_counter = (int8_t)serializer_get_byte(in);
   ms->copy           = (int8_t)serializer_get_byte(in);

   ms->decodes_offset = serializer_get_byte(in) & 0x07;
   ms->decodes        = draw_counter_decodes[ms->decodes_offset];

   ms->color                = serializer_get_byte(in);
   ms->object_color         = serializer_get_byte(in);
   ms->debug_color          = serializer_get_byte(in);
   ms->debug_enabled        = serializer_get_bool(in);
   ms->inverted_phase_clock = serializer_get_bool(in);

   missile_apply_colors(tia, ms);
}

/* ---------------------------------------------------------------------- */
/* Ball                                                                   */
/* ---------------------------------------------------------------------- */

#define ball_update_collision(bl) \
   ((void)((bl)->collision = ((bl)->signal_active && (bl)->is_enabled) \
      ? (bl)->collision_mask_enabled : (bl)->collision_mask_disabled))

static void ball_reset(tia_ball_t *bl)
{
   bl->color                    = 0;
   bl->object_color             = 0;
   bl->debug_color              = 0;
   bl->collision                = bl->collision_mask_disabled;
   bl->is_enabled_old           = false;
   bl->is_enabled_new           = false;
   bl->is_enabled               = false;
   bl->is_delaying              = false;
   bl->signal_active            = false;
   bl->hmm_clocks               = 0;
   bl->counter                  = 0;
   bl->is_moving                = false;
   bl->effective_width          = 1;
   bl->last_movement_tick       = 0;
   bl->width                    = 1;
   bl->is_rendering             = false;
   bl->debug_enabled            = false;
   bl->render_counter           = 0;
   bl->inverted_phase_clock     = false;
   bl->use_inverted_phase_clock = false;
}

static void ball_update_enabled(tia_t *tia, tia_ball_t *bl)
{
   bl->is_enabled = !bl->is_suppressed &&
      (bl->is_delaying ? bl->is_enabled_old : bl->is_enabled_new);

   ball_update_collision(bl);
   schedule_collision_update(tia);
}

static void ball_apply_colors(const tia_t *tia, tia_ball_t *bl)
{
   if (!bl->debug_enabled)
   {
      apply_color_loss_to(tia, bl->object_color);
      bl->color = bl->object_color;
   }
   else
      bl->color = bl->debug_color;
}

static void ball_enabl(tia_t *tia, tia_ball_t *bl, uint8_t value)
{
   const bool enabled_new_old_value = bl->is_enabled_new;

   bl->is_enabled_new = (value & 0x02) != 0;

   if (bl->is_enabled_new != enabled_new_old_value && !bl->is_delaying)
   {
      tia_flush_line_cache(tia);

      ball_update_enabled(tia, bl);
   }
}

#define ball_hmbl(bl, value) ((void)((bl)->hmm_clocks = ((value) >> 4) ^ 0x08))

static void ball_resbl(tia_ball_t *bl, uint8_t counter)
{
   bl->counter = counter;

   bl->is_rendering   = true;
   bl->render_counter = BALL_RENDER_COUNTER_OFFSET + (counter - 157);
}

static void ball_ctrlpf(tia_t *tia, tia_ball_t *bl, uint8_t value)
{
   const uint8_t new_width = object_widths[(value & 0x30) >> 4];

   if (new_width != bl->width)
   {
      tia_flush_line_cache(tia);
      bl->width = new_width;
   }
}

static void ball_vdelbl(tia_t *tia, tia_ball_t *bl, uint8_t value)
{
   const bool old_is_delaying = bl->is_delaying;

   bl->is_delaying = (value & 0x01) != 0;

   if (old_is_delaying != bl->is_delaying)
   {
      tia_flush_line_cache(tia);
      ball_update_enabled(tia, bl);
   }
}

static void ball_set_color(tia_t *tia, tia_ball_t *bl, uint8_t color)
{
   if (color != bl->object_color && bl->is_enabled)
      tia_flush_line_cache(tia);

   bl->object_color = color;
   ball_apply_colors(tia, bl);
}

static void ball_set_debug_color(tia_t *tia, tia_ball_t *bl, uint8_t color)
{
   tia_flush_line_cache(tia);
   bl->debug_color = color;
   ball_apply_colors(tia, bl);
}

static void ball_enable_debug_colors(tia_t *tia, tia_ball_t *bl, bool enabled)
{
   tia_flush_line_cache(tia);
   bl->debug_enabled = enabled;
   ball_apply_colors(tia, bl);
}

static void ball_apply_color_loss(tia_t *tia, tia_ball_t *bl)
{
   tia_flush_line_cache(tia);
   ball_apply_colors(tia, bl);
}

static void ball_next_line(tia_ball_t *bl)
{
   bl->signal_active = bl->is_rendering && bl->render_counter >= 0;
   ball_update_collision(bl);
}

/* GRP1 was written: the delayed copy of ENABL takes the new value. */
static void ball_shuffle_status(tia_t *tia, tia_ball_t *bl)
{
   const bool old_is_enabled_old = bl->is_enabled_old;

   bl->is_enabled_old = bl->is_enabled_new;

   if (bl->is_enabled_old != old_is_enabled_old && bl->is_delaying)
   {
      tia_flush_line_cache(tia);
      ball_update_enabled(tia, bl);
   }
}

TIA_INLINE void ball_tick(tia_ball_t *bl, bool is_receiving_regular_clock)
{
   bool starfield_effect;

   if (bl->use_inverted_phase_clock && bl->inverted_phase_clock)
   {
      bl->inverted_phase_clock = false;
      return;
   }

   bl->signal_active = bl->is_rendering && bl->render_counter >= 0;

   ball_update_collision(bl);

   /* Regular clock and movement pulses arrive together. */
   starfield_effect = bl->is_moving && is_receiving_regular_clock;

   if (bl->counter == 156)
   {
      const uint8_t starfield_delta =
         (bl->counter + TIA_H_PIXEL - bl->last_movement_tick) % 4;

      bl->is_rendering   = true;
      bl->render_counter = BALL_RENDER_COUNTER_OFFSET;

      if (starfield_effect && starfield_delta == 3 && bl->width < 4)
         ++bl->render_counter;

      switch (starfield_delta)
      {
         case 3:
            bl->effective_width = bl->width == 1 ? 2 : bl->width;
            break;

         case 2:
            bl->effective_width = 0;
            break;

         default:
            bl->effective_width = bl->width;
            break;
      }
   }
   else if (bl->is_rendering &&
            ++bl->render_counter >= (starfield_effect ? bl->effective_width : bl->width))
      bl->is_rendering = false;

   if (++bl->counter >= TIA_H_PIXEL)
      bl->counter = 0;
}

TIA_INLINE void ball_movement_tick(tia_ball_t *bl, uint32_t clock, bool hblank)
{
   bl->last_movement_tick = bl->counter;

   if (!bl->is_moving)
      return;

   if (clock == bl->hmm_clocks)
      bl->is_moving = false;
   else
   {
      if (hblank)
         ball_tick(bl, false);
      bl->inverted_phase_clock = !hblank;
   }
}

uint8_t tia_ball_position(const tia_t *tia, const tia_ball_t *bl)
{
   return (317 - bl->counter - BALL_RENDER_COUNTER_OFFSET + tia_position(tia)) % TIA_H_PIXEL;
}

static void ball_save(const tia_ball_t *bl, serializer_t *out)
{
   serializer_put_int(out, bl->collision);
   serializer_put_int(out, bl->collision_mask_disabled);
   serializer_put_int(out, bl->collision_mask_enabled);

   serializer_put_byte(out, bl->color);
   serializer_put_byte(out, bl->object_color);
   serializer_put_byte(out, bl->debug_color);
   serializer_put_bool(out, bl->debug_enabled);

   serializer_put_bool(out, bl->is_enabled_old);
   serializer_put_bool(out, bl->is_enabled_new);
   serializer_put_bool(out, bl->is_enabled);
   serializer_put_bool(out, bl->is_suppressed);
   serializer_put_bool(out, bl->is_delaying);
   serializer_put_bool(out, bl->signal_active);

   serializer_put_byte(out, bl->hmm_clocks);
   serializer_put_byte(out, bl->counter);
   serializer_put_bool(out, bl->is_moving);
   serializer_put_byte(out, bl->width);
   serializer_put_byte(out, bl->effective_width);
   serializer_put_byte(out, bl->last_movement_tick);

   serializer_put_bool(out, bl->is_rendering);
   serializer_put_byte(out, (uint8_t)bl->render_counter);
   serializer_put_bool(out, bl->inverted_phase_clock);
}

static void ball_load(const tia_t *tia, tia_ball_t *bl, serializer_t *in)
{
   bl->collision               = serializer_get_int(in);
   skip_collision_masks(in);

   bl->color         = serializer_get_byte(in);
   bl->object_color  = serializer_get_byte(in);
   bl->debug_color   = serializer_get_byte(in);
   bl->debug_enabled = serializer_get_bool(in);

   bl->is_enabled_old = serializer_get_bool(in);
   bl->is_enabled_new = serializer_get_bool(in);
   bl->is_enabled     = serializer_get_bool(in);
   bl->is_suppressed  = serializer_get_bool(in);
   bl->is_delaying    = serializer_get_bool(in);
   bl->signal_active  = serializer_get_bool(in);

   bl->hmm_clocks         = serializer_get_byte(in);
   bl->counter            = serializer_get_byte(in) % TIA_H_PIXEL;
   bl->is_moving          = serializer_get_bool(in);
   bl->width              = load_width(in);
   bl->effective_width    = serializer_get_byte(in);
   bl->last_movement_tick = serializer_get_byte(in);

   bl->is_rendering         = serializer_get_bool(in);
   bl->render_counter       = (int8_t)serializer_get_byte(in);
   bl->inverted_phase_clock = serializer_get_bool(in);

   ball_apply_colors(tia, bl);
}

/* ---------------------------------------------------------------------- */
/* Players                                                                */
/* ---------------------------------------------------------------------- */

/* The pixel being drawn decides; before the first one there is none. */
#define player_update_collision(pl) \
   ((void)((pl)->collision = \
      (!(pl)->is_rendering || (pl)->render_counter < (pl)->render_counter_trip_point) \
         ? (pl)->collision_mask_disabled \
         : ((pl)->pattern & (1 << (pl)->sample_counter)) \
            ? (pl)->collision_mask_enabled : (pl)->collision_mask_disabled))

/* Pixels are 1, 2 or 4 colour clocks wide. */
#define player_set_divider(pl, value) \
   ((void)((pl)->divider = (value), \
           (pl)->render_counter_trip_point = (pl)->divider == 1 ? 0 : 1))

static void player_reset(tia_player_t *pl)
{
   pl->decodes                  = draw_counter_decodes[pl->decodes_offset];
   pl->hmm_clocks               = 0;
   pl->counter                  = 0;
   pl->is_moving                = false;
   pl->is_rendering             = false;
   pl->render_counter           = 0;
   pl->copy                     = 1;
   pl->pattern_old              = 0;
   pl->pattern_new              = 0;
   pl->is_reflected             = false;
   pl->is_delaying              = false;
   pl->color                    = 0;
   pl->object_color             = 0;
   pl->debug_color              = 0;
   pl->debug_enabled            = false;
   pl->collision                = pl->collision_mask_disabled;
   pl->sample_counter           = 0;
   pl->divider_pending          = 0;
   pl->divider_change_counter   = -1;
   pl->inverted_phase_clock     = false;
   pl->use_inverted_phase_clock = false;
   pl->pattern                  = 0;

   player_set_divider(pl, 1);
}

static void player_update_pattern(tia_t *tia, tia_player_t *pl)
{
   if (pl->is_suppressed)
   {
      pl->pattern = 0;
      return;
   }

   pl->pattern = pl->is_delaying ? pl->pattern_old : pl->pattern_new;

   /* Drawn from bit 0 up, so the pattern as written is the mirrored one. */
   if (!pl->is_reflected)
      pl->pattern = (
         ((pl->pattern & 0x01) << 7) |
         ((pl->pattern & 0x02) << 5) |
         ((pl->pattern & 0x04) << 3) |
         ((pl->pattern & 0x08) << 1) |
         ((pl->pattern & 0x10) >> 1) |
         ((pl->pattern & 0x20) >> 3) |
         ((pl->pattern & 0x40) >> 5) |
         ((pl->pattern & 0x80) >> 7)
      );

   if (pl->is_rendering && pl->render_counter >= pl->render_counter_trip_point)
   {
      pl->collision = (pl->pattern & (1 << pl->sample_counter))
         ? pl->collision_mask_enabled : pl->collision_mask_disabled;
      schedule_collision_update(tia);
   }
}

static void player_apply_colors(const tia_t *tia, tia_player_t *pl)
{
   if (!pl->debug_enabled)
   {
      apply_color_loss_to(tia, pl->object_color);
      pl->color = pl->object_color;
   }
   else
      pl->color = pl->debug_color;
}

static void player_grp(tia_t *tia, tia_player_t *pl, uint8_t pattern)
{
   const uint8_t old_pattern_new = pl->pattern_new;

   pl->pattern_new = pattern;

   if (!pl->is_delaying && pl->pattern_new != old_pattern_new)
   {
      tia_flush_line_cache(tia);
      player_update_pattern(tia, pl);
   }
}

#define player_hmp(pl, value) ((void)((pl)->hmm_clocks = ((value) >> 4) ^ 0x08))

static void player_nusiz(tia_player_t *pl, uint8_t value, bool hblank)
{
   const uint8_t *old_decodes = pl->decodes;

   pl->decodes_offset = value & 0x07;

   switch (pl->decodes_offset)
   {
      case 5:
         pl->divider_pending = 2;
         break;

      case 7:
         pl->divider_pending = 4;
         break;

      default:
         pl->divider_pending = 1;
         break;
   }

   pl->decodes = draw_counter_decodes[pl->decodes_offset];

   /* Changing NUSIZ latches the start signal of a copy the counter has
      just passed. */
   if (!pl->is_rendering && pl->decodes[(pl->counter + TIA_H_PIXEL - 1) % TIA_H_PIXEL])
   {
      pl->is_rendering   = true;
      pl->sample_counter = 0;
      pl->render_counter = PLAYER_RENDER_COUNTER_OFFSET;
      pl->copy           = pl->decodes[(pl->counter + TIA_H_PIXEL - 1) % TIA_H_PIXEL];
   }

   /* And it can still cancel a copy during its first two clocks. */
   if (pl->decodes != old_decodes &&
       pl->is_rendering &&
       (pl->render_counter - PLAYER_RENDER_COUNTER_OFFSET) < 2 &&
       !pl->decodes[(pl->counter - pl->render_counter + PLAYER_RENDER_COUNTER_OFFSET
                     + TIA_H_PIXEL - 1) % TIA_H_PIXEL])
      pl->is_rendering = false;

   if (pl->divider_pending == pl->divider)
      return;

   /* The width changes at once, or a few clocks into the copy being drawn,
      depending on how far that one is. */
   if (pl->is_rendering)
   {
      const int8_t delta = pl->render_counter - PLAYER_RENDER_COUNTER_OFFSET;

      switch ((pl->divider << 4) | pl->divider_pending)
      {
         case 0x12:
         case 0x14:
            if (hblank)
            {
               if (delta < 4)
                  player_set_divider(pl, pl->divider_pending);
               else
                  pl->divider_change_counter = (delta < 5 ? 1 : 0);
            }
            else
            {
               if (delta < 3)
                  player_set_divider(pl, pl->divider_pending);
               else
                  pl->divider_change_counter = 1;
            }
            break;

         case 0x21:
         case 0x41:
            if (delta < (hblank ? 4 : 3))
               player_set_divider(pl, pl->divider_pending);
            else if (delta < (hblank ? 6 : 5))
            {
               player_set_divider(pl, pl->divider_pending);
               --pl->render_counter;
            }
            else
               pl->divider_change_counter = (hblank ? 0 : 1);
            break;

         case 0x42:
         case 0x24:
            if (pl->render_counter < 1 || (hblank && (pl->render_counter % pl->divider == 1)))
               player_set_divider(pl, pl->divider_pending);
            else
               pl->divider_change_counter =
                  (pl->divider - (pl->render_counter - 1) % pl->divider);
            break;

         default:
            player_set_divider(pl, pl->divider_pending);
            break;
      }
   }
   else
      player_set_divider(pl, pl->divider_pending);
}

static void player_resp(tia_player_t *pl, uint8_t counter)
{
   pl->counter = counter;

   /* A copy that just started moves with the counter. */
   if (pl->is_rendering && (pl->render_counter - PLAYER_RENDER_COUNTER_OFFSET) < 4)
      pl->render_counter = PLAYER_RENDER_COUNTER_OFFSET + (counter - 157);
}

static void player_refp(tia_t *tia, tia_player_t *pl, uint8_t value)
{
   const bool old_is_reflected = pl->is_reflected;

   pl->is_reflected = (value & 0x08) != 0;

   if (old_is_reflected != pl->is_reflected)
   {
      tia_flush_line_cache(tia);
      player_update_pattern(tia, pl);
   }
}

static void player_vdelp(tia_t *tia, tia_player_t *pl, uint8_t value)
{
   const bool old_is_delaying = pl->is_delaying;

   pl->is_delaying = (value & 0x01) != 0;

   if (old_is_delaying != pl->is_delaying)
   {
      tia_flush_line_cache(tia);
      player_update_pattern(tia, pl);
   }
}

static void player_set_color(tia_t *tia, tia_player_t *pl, uint8_t color)
{
   if (color != pl->object_color && pl->pattern)
      tia_flush_line_cache(tia);

   pl->object_color = color;
   player_apply_colors(tia, pl);
}

static void player_set_debug_color(tia_t *tia, tia_player_t *pl, uint8_t color)
{
   tia_flush_line_cache(tia);
   pl->debug_color = color;
   player_apply_colors(tia, pl);
}

static void player_enable_debug_colors(tia_t *tia, tia_player_t *pl, bool enabled)
{
   tia_flush_line_cache(tia);
   pl->debug_enabled = enabled;
   player_apply_colors(tia, pl);
}

static void player_apply_color_loss(tia_t *tia, tia_player_t *pl)
{
   tia_flush_line_cache(tia);
   player_apply_colors(tia, pl);
}

/* The other GRP was written: the delayed copy takes the new pattern. */
static void player_shuffle_patterns(tia_t *tia, tia_player_t *pl)
{
   const uint8_t old_pattern_old = pl->pattern_old;

   pl->pattern_old = pl->pattern_new;

   if (pl->is_delaying && pl->pattern_old != old_pattern_old)
   {
      tia_flush_line_cache(tia);
      player_update_pattern(tia, pl);
   }
}

TIA_INLINE void player_tick(tia_player_t *pl)
{
   if (pl->use_inverted_phase_clock && pl->inverted_phase_clock)
   {
      pl->inverted_phase_clock = false;
      return;
   }

   player_update_collision(pl);

   if (pl->decodes[pl->counter])
   {
      pl->is_rendering   = true;
      pl->sample_counter = 0;
      pl->render_counter = PLAYER_RENDER_COUNTER_OFFSET;
      pl->copy           = pl->decodes[pl->counter];
   }
   else if (pl->is_rendering)
   {
      ++pl->render_counter;

      switch (pl->divider)
      {
         case 1:
            if (pl->render_counter > 0)
               ++pl->sample_counter;

            if (pl->render_counter >= 0 && pl->divider_change_counter >= 0 &&
                pl->divider_change_counter-- == 0)
               player_set_divider(pl, pl->divider_pending);
            break;

         default:
            if (pl->render_counter > 1 && (((pl->render_counter - 1) % pl->divider) == 0))
               ++pl->sample_counter;

            if (pl->render_counter > 0 && pl->divider_change_counter >= 0 &&
                pl->divider_change_counter-- == 0)
               player_set_divider(pl, pl->divider_pending);
            break;
      }

      if (pl->sample_counter > 7)
         pl->is_rendering = false;
   }

   if (++pl->counter >= TIA_H_PIXEL)
      pl->counter = 0;
}

TIA_INLINE void player_movement_tick(tia_player_t *pl, uint32_t clock, bool hblank)
{
   if (!pl->is_moving)
      return;

   if (clock == pl->hmm_clocks)
      pl->is_moving = false;
   else
   {
      if (hblank)
         player_tick(pl);
      pl->inverted_phase_clock = !hblank;
   }
}

uint8_t tia_player_position(const tia_t *tia, const tia_player_t *pl)
{
   /* Wide players are shifted by one pixel. */
   const uint8_t shift = pl->divider == 1 ? 0 : 1;

   return (317 - pl->counter - PLAYER_RENDER_COUNTER_OFFSET + shift + tia_position(tia))
      % TIA_H_PIXEL;
}

static void player_save(const tia_player_t *pl, serializer_t *out)
{
   serializer_put_int(out, pl->collision);
   serializer_put_int(out, pl->collision_mask_disabled);
   serializer_put_int(out, pl->collision_mask_enabled);

   serializer_put_byte(out, pl->color);
   serializer_put_byte(out, pl->object_color);
   serializer_put_byte(out, pl->debug_color);
   serializer_put_bool(out, pl->debug_enabled);

   serializer_put_bool(out, pl->is_suppressed);

   serializer_put_byte(out, pl->hmm_clocks);
   serializer_put_byte(out, pl->counter);
   serializer_put_bool(out, pl->is_moving);

   serializer_put_bool(out, pl->is_rendering);
   serializer_put_byte(out, (uint8_t)pl->render_counter);
   serializer_put_byte(out, (uint8_t)pl->render_counter_trip_point);
   serializer_put_byte(out, (uint8_t)pl->copy);
   serializer_put_byte(out, pl->divider);
   serializer_put_byte(out, pl->divider_pending);
   serializer_put_byte(out, pl->sample_counter);
   serializer_put_byte(out, (uint8_t)pl->divider_change_counter);

   serializer_put_byte(out, pl->decodes_offset);

   serializer_put_byte(out, pl->pattern_old);
   serializer_put_byte(out, pl->pattern_new);
   serializer_put_byte(out, pl->pattern);

   serializer_put_bool(out, pl->is_reflected);
   serializer_put_bool(out, pl->is_delaying);
   serializer_put_bool(out, pl->inverted_phase_clock);
}

static void player_load(const tia_t *tia, tia_player_t *pl, serializer_t *in)
{
   pl->collision               = serializer_get_int(in);
   skip_collision_masks(in);

   pl->color         = serializer_get_byte(in);
   pl->object_color  = serializer_get_byte(in);
   pl->debug_color   = serializer_get_byte(in);
   pl->debug_enabled = serializer_get_bool(in);

   pl->is_suppressed = serializer_get_bool(in);

   pl->hmm_clocks = serializer_get_byte(in);
   pl->counter    = serializer_get_byte(in) % TIA_H_PIXEL;
   pl->is_moving  = serializer_get_bool(in);

   pl->is_rendering              = serializer_get_bool(in);
   pl->render_counter            = (int8_t)serializer_get_byte(in);
   pl->render_counter_trip_point = (int8_t)serializer_get_byte(in);
   pl->copy                      = (int8_t)serializer_get_byte(in);
   pl->divider                   = serializer_get_byte(in);
   pl->divider_pending           = serializer_get_byte(in);
   pl->sample_counter            = serializer_get_byte(in);
   pl->divider_change_counter    = (int8_t)serializer_get_byte(in);
   if (pl->divider_pending != 2 && pl->divider_pending != 4
         && (pl->divider_pending || pl->divider_change_counter >= 0))
      pl->divider_pending = 1;
   if (pl->divider != 2 && pl->divider != 4)
      pl->divider = 1;
   if (pl->sample_counter > 8)
      pl->sample_counter = 8;

   pl->decodes_offset = serializer_get_byte(in) & 0x07;
   pl->decodes        = draw_counter_decodes[pl->decodes_offset];

   pl->pattern_old = serializer_get_byte(in);
   pl->pattern_new = serializer_get_byte(in);
   pl->pattern     = serializer_get_byte(in);

   pl->is_reflected         = serializer_get_bool(in);
   pl->is_delaying          = serializer_get_bool(in);
   pl->inverted_phase_clock = serializer_get_bool(in);

   player_apply_colors(tia, pl);
}

/* ---------------------------------------------------------------------- */
/* The chip                                                               */
/* ---------------------------------------------------------------------- */

uint8_t tia_position(const tia_t *tia)
{
   const uint8_t real_hctr = (uint8_t)(tia->hctr - tia->hctr_delta);

   return (real_hctr < TIA_H_BLANK_CLOCKS) ? 0 : (real_hctr - TIA_H_BLANK_CLOCKS);
}

static void apply_color_loss(tia_t *tia)
{
   missile_apply_color_loss(tia, &tia->missile0);
   missile_apply_color_loss(tia, &tia->missile1);
   player_apply_color_loss(tia, &tia->player0);
   player_apply_color_loss(tia, &tia->player1);
   ball_apply_color_loss(tia, &tia->ball);
   playfield_apply_color_loss(tia, &tia->playfield);
   background_apply_color_loss(tia, &tia->background);
}

bool tia_enable_color_loss(tia_t *tia, bool enabled)
{
   const bool allow_color_loss = tia->system->timing == CONSOLE_PAL;

   if (allow_color_loss && enabled)
   {
      tia->color_loss_enabled = true;
      tia->color_loss_active  = (tia->frame_manager->current_frame_final_lines & 0x1) != 0;
   }
   else
   {
      tia->color_loss_enabled = false;
      tia->color_loss_active  = false;

      apply_color_loss(tia);
   }

   return allow_color_loss;
}

void tia_enable_auto_phosphor(tia_t *tia, bool enabled, bool auto_on)
{
   tia->auto_phosphor_enabled = enabled;
   tia->auto_phosphor_auto_on = auto_on;
   tia->auto_phosphor_active  = false;
   tia->watches_flicker       = enabled;
   tia->flicker_count         = 0;
}

void tia_watch_flicker(tia_t *tia, bool shown)
{
   tia->watches_flicker = tia->auto_phosphor_enabled && shown;
}

void tia_set_pf_bits_delay(tia_t *tia, bool delayed)
{
   tia->pf_bits_delay = delayed ? DELAY_PF + 1 : DELAY_PF;
}

void tia_set_pf_color_delay(tia_t *tia, bool delayed)
{
   tia->pf_color_delay = delayed ? 1 : 0;
}

void tia_set_pf_score_glitch(tia_t *tia, bool enable)
{
   playfield_set_score_glitch(&tia->playfield, enable);
}

void tia_set_bk_color_delay(tia_t *tia, bool delayed)
{
   tia->bk_color_delay = delayed ? 1 : 0;
}

void tia_set_pl_swap_delay(tia_t *tia, bool delayed)
{
   tia->pl_swap_delay = delayed ? DELAY_SHUFFLE_PLAYER + 1 : DELAY_SHUFFLE_PLAYER;
}

void tia_set_bl_swap_delay(tia_t *tia, bool delayed)
{
   tia->bl_swap_delay = delayed ? DELAY_SHUFFLE_BALL + 1 : DELAY_SHUFFLE_BALL;
}

void tia_set_pl_inverted_phase_clock(tia_t *tia, bool enable)
{
   tia->player0.use_inverted_phase_clock = enable;
   tia->player1.use_inverted_phase_clock = enable;
}

void tia_set_ms_inverted_phase_clock(tia_t *tia, bool enable)
{
   tia->missile0.use_inverted_phase_clock = enable;
   tia->missile1.use_inverted_phase_clock = enable;
}

void tia_set_bl_inverted_phase_clock(tia_t *tia, bool enable)
{
   tia->ball.use_inverted_phase_clock = enable;
}

/* Each kind of TIA differs from the standard one in a single way, and the
   custom kind has a switch for each of these ways. */
static bool differs(const settings_t *settings, const char *type,
                    const char *kind, const char *custom)
{
   if (string_is_equal_noncase(type, "custom"))
      return settings_get_bool(settings, custom);
   return kind && string_is_equal_noncase(type, kind);
}

void tia_apply_settings(tia_t *tia)
{
   const settings_t *settings = tia->system->host.settings;
   const bool developer       = settings_developer(settings);
   const char *type           = developer ? settings_get(settings, "dev.tia.type") : "standard";

   tia_set_pl_inverted_phase_clock(tia,
         differs(settings, type, "koolaidman", "dev.tia.plinvphase"));
   tia_set_ms_inverted_phase_clock(tia,
         differs(settings, type, "cosmicark", "dev.tia.msinvphase"));
   tia_set_bl_inverted_phase_clock(tia,
         differs(settings, type, NULL, "dev.tia.blinvphase"));
   tia_set_pf_bits_delay(tia,
         differs(settings, type, "pesco", "dev.tia.delaypfbits"));
   tia_set_pf_color_delay(tia,
         differs(settings, type, "quickstep", "dev.tia.delaypfcolor"));
   tia_set_pf_score_glitch(tia,
         differs(settings, type, "matchie", "dev.tia.pfscoreglitch"));
   tia_set_bk_color_delay(tia,
         differs(settings, type, "indy500", "dev.tia.delaybkcolor"));
   tia_set_pl_swap_delay(tia,
         differs(settings, type, "heman", "dev.tia.delayplswap"));
   tia_set_bl_swap_delay(tia,
         differs(settings, type, NULL, "dev.tia.delayblswap"));

   tia->randomize   = settings_mode_get_bool(settings, "tiarandom");
   tia->pins_driven = developer && settings_get_bool(settings, "dev.tiadriven");

   tia->enable_jitter      = settings_mode_get_bool(settings, "tv.jitter");
   tia->jitter_sensitivity = (uint8_t)settings_mode_get_int(settings, "tv.jitter_sense");
   tia->jitter_recovery    = (uint8_t)settings_mode_get_int(settings, "tv.jitter_recovery");

   if (tia->frame_manager)
      tia_enable_color_loss(tia, settings_mode_get_bool(settings, "colorloss"));
}

bool tia_enable_fixed_colors(tia_t *tia, bool enable)
{
   const uint8_t *palette = tia->fixed_color_palette[tia->system->timing];

   missile_set_debug_color(tia, &tia->missile0, palette[TIA_FIXED_M0]);
   missile_set_debug_color(tia, &tia->missile1, palette[TIA_FIXED_M1]);
   player_set_debug_color(tia, &tia->player0, palette[TIA_FIXED_P0]);
   player_set_debug_color(tia, &tia->player1, palette[TIA_FIXED_P1]);
   ball_set_debug_color(tia, &tia->ball, palette[TIA_FIXED_BL]);
   playfield_set_debug_color(tia, &tia->playfield, palette[TIA_FIXED_PF]);
   background_set_debug_color(tia, &tia->background, palette[TIA_FIXED_BK]);

   missile_enable_debug_colors(tia, &tia->missile0, enable);
   missile_enable_debug_colors(tia, &tia->missile1, enable);
   player_enable_debug_colors(tia, &tia->player0, enable);
   player_enable_debug_colors(tia, &tia->player1, enable);
   ball_enable_debug_colors(tia, &tia->ball, enable);
   playfield_enable_debug_colors(tia, &tia->playfield, enable);
   background_enable_debug_colors(tia, &tia->background, enable);
   tia->color_hblank = enable ? TIA_HBLANK_WHITE : 0x00;

   return enable;
}

void tia_set_fixed_color_palette(tia_t *tia, const char *letters)
{
   unsigned i;

   for (i = 0; i < TIA_FIXED_BK && letters[i]; ++i)
   {
      switch (letters[i])
      {
         case 'r':
            tia->fixed_color_palette[0][i] = TIA_NTSC_RED;
            tia->fixed_color_palette[1][i] = TIA_PAL_RED;
            tia->fixed_color_palette[2][i] = TIA_SECAM_RED;
            tia->fixed_color_names[i]      = "Red   ";
            break;
         case 'o':
            tia->fixed_color_palette[0][i] = TIA_NTSC_ORANGE;
            tia->fixed_color_palette[1][i] = TIA_PAL_ORANGE;
            tia->fixed_color_palette[2][i] = TIA_SECAM_ORANGE;
            tia->fixed_color_names[i]      = "Orange";
            break;
         case 'y':
            tia->fixed_color_palette[0][i] = TIA_NTSC_YELLOW;
            tia->fixed_color_palette[1][i] = TIA_PAL_YELLOW;
            tia->fixed_color_palette[2][i] = TIA_SECAM_YELLOW;
            tia->fixed_color_names[i]      = "Yellow";
            break;
         case 'g':
            tia->fixed_color_palette[0][i] = TIA_NTSC_GREEN;
            tia->fixed_color_palette[1][i] = TIA_PAL_GREEN;
            tia->fixed_color_palette[2][i] = TIA_SECAM_GREEN;
            tia->fixed_color_names[i]      = "Green ";
            break;
         case 'b':
            tia->fixed_color_palette[0][i] = TIA_NTSC_BLUE;
            tia->fixed_color_palette[1][i] = TIA_PAL_BLUE;
            tia->fixed_color_palette[2][i] = TIA_SECAM_BLUE;
            tia->fixed_color_names[i]      = "Blue  ";
            break;
         case 'p':
            tia->fixed_color_palette[0][i] = TIA_NTSC_PURPLE;
            tia->fixed_color_palette[1][i] = TIA_PAL_PURPLE;
            tia->fixed_color_palette[2][i] = TIA_SECAM_PURPLE;
            tia->fixed_color_names[i]      = "Purple";
            break;
         default:
            break;
      }
   }
   tia->fixed_color_palette[0][TIA_FIXED_BK] = TIA_NTSC_GREY;
   tia->fixed_color_palette[1][TIA_FIXED_BK] = TIA_PAL_GREY;
   tia->fixed_color_palette[2][TIA_FIXED_BK] = TIA_SECAM_GREY;

   /* Have the objects take the new colours. */
   if (tia_using_fixed_colors(tia))
      tia_enable_fixed_colors(tia, true);
}

static void initialize(tia_t *tia)
{
   unsigned i;
   const char *phosphor;
   const settings_t *settings = tia->system->host.settings;

   tia->hctr                 = 0;
   tia->movement_in_progress = false;
   tia->extended_hblank      = false;
   tia->movement_clock       = 0;
   tia->priority             = TIA_PRIORITY_NORMAL;
   tia->hstate               = TIA_HSTATE_BLANK;
   tia->collision_mask       = 0;
   tia->lines_since_change   = 0;
   tia->collision_update_required  = false;
   tia->collision_update_scheduled = false;
   tia->color_loss_enabled   = false;
   tia->color_loss_active    = false;
   tia->color_hblank         = 0;
   tia->last_cycle           = 0;
   tia->dump_ports_cycles    = 0;
   tia->are_ports_dumped     = false;
   tia->sub_clock            = 0;
   tia->hctr_delta           = 0;
   tia->x_at_rendering_start = 0;

   memset(tia->shadow_registers, 0, sizeof(tia->shadow_registers));

   background_reset(&tia->background);
   playfield_reset(&tia->playfield);
   missile_reset(&tia->missile0);
   missile_reset(&tia->missile1);
   player_reset(&tia->player0);
   player_reset(&tia->player1);
   ball_reset(&tia->ball);

   memset(&tia->input0, 0, sizeof(tia->input0));
   memset(&tia->input1, 0, sizeof(tia->input1));

   tia_audio_reset(&tia->audio);

   tia->timestamp = 0;
   for (i = 0; i < 4; ++i)
      analog_readout_reset(&tia->analog_readouts[i], tia->timestamp);

   delay_queue_reset(&tia->delay_queue);


   if (tia->frame_manager)
      frame_manager_reset(tia->frame_manager);

   tia->front_buffer_scanlines = 0;
   tia->frame_buffer_scanlines = 0;

   tia->frames_since_last_render = 0;

   memset(tia->back_buffer, 0, sizeof(tia->back_buffer));

   memset(tia->pos_p0, 0, sizeof(tia->pos_p0));
   memset(tia->pos_p1, 0, sizeof(tia->pos_p1));
   memset(tia->pos_m0, 0, sizeof(tia->pos_m0));
   memset(tia->pos_m1, 0, sizeof(tia->pos_m1));
   memset(tia->pos_bl, 0, sizeof(tia->pos_bl));
   memset(tia->pat_pf, 0, sizeof(tia->pat_pf));
   tia->frame_end = 0;

   tia_apply_settings(tia);

   tia_set_fixed_color_palette(tia, settings_get(settings, "tia.dbgcolors"));
   tia_enable_fixed_colors(tia, settings_mode_get_bool(settings, "debugcolors"));
   phosphor                   = settings_get(settings, "tv.phosphor");
   tia->auto_phosphor_auto_on = !strcmp(phosphor, "autoon");
   tia->auto_phosphor_enabled = tia->auto_phosphor_auto_on || !strcmp(phosphor, "auto");
   tia->watches_flicker       = tia->auto_phosphor_enabled;
   tia->auto_phosphor_active  = false;
   tia->flicker_count         = 0;
}

void tia_init(tia_t *tia, system_t *system)
{
   unsigned i;

   memset(tia, 0, sizeof(*tia));
   tia->system = system;

   tia->playfield.collision_mask_disabled = ~TIA_COLLISION_PLAYFIELD & 0x7FFF;
   tia->missile0.collision_mask_disabled  = ~TIA_COLLISION_MISSILE0 & 0x7FFF;
   tia->missile1.collision_mask_disabled  = ~TIA_COLLISION_MISSILE1 & 0x7FFF;
   tia->player0.collision_mask_disabled   = ~TIA_COLLISION_PLAYER0 & 0x7FFF;
   tia->player1.collision_mask_disabled   = ~TIA_COLLISION_PLAYER1 & 0x7FFF;
   tia->ball.collision_mask_disabled      = ~TIA_COLLISION_BALL & 0x7FFF;

   tia->playfield.collision_mask_enabled = 0xFFFF;
   tia->missile0.collision_mask_enabled  = 0xFFFF;
   tia->missile1.collision_mask_enabled  = 0xFFFF;
   tia->player0.collision_mask_enabled   = 0xFFFF;
   tia->player1.collision_mask_enabled   = 0xFFFF;
   tia->ball.collision_mask_enabled      = 0xFFFF;

   tia->sprite_enabled_bits     = 0xFF;
   tia->collisions_enabled_bits = 0xFF;

   for (i = 0; i < TIA_FIXED_OBJECTS; ++i)
      tia->fixed_color_names[i] = "";

   tia_audio_init(&tia->audio);
   for (i = 0; i < 4; ++i)
      analog_readout_init(&tia->analog_readouts[i]);

   initialize(tia);
}

/* ---------------------------------------------------------------------- */
/* Drawing                                                                */
/* ---------------------------------------------------------------------- */

static void tick_hblank(tia_t *tia)
{
   switch (tia->hctr)
   {
      case 0:
         tia->extended_hblank = false;
         break;

      case TIA_H_BLANK_CLOCKS - 1:
         if (!tia->extended_hblank)
            tia->hstate = TIA_HSTATE_FRAME;
         break;

      case TIA_H_BLANK_CLOCKS + 7:
         if (tia->extended_hblank)
            tia->hstate = TIA_HSTATE_FRAME;
         break;

      default:
         break;
   }

   if (tia->extended_hblank && tia->hctr > TIA_H_BLANK_CLOCKS - 1)
      playfield_tick(&tia->playfield, tia->hctr - TIA_H_BLANK_CLOCKS - tia->hctr_delta);
}

TIA_INLINE uint8_t pixel_color(const tia_t *tia)
{
   switch (tia->priority)
   {
      case TIA_PRIORITY_PFP:    /* CTRLPF D2=1, D1=ignored */
         /* Playfield has priority, so ScoreBit isn't used. Priority from
            highest to lowest: PF/BL => P0/M0 => P1/M1 => BK */
         if (is_on(&tia->playfield))   return playfield_color(&tia->playfield);
         if (is_on(&tia->ball))        return tia->ball.color;
         if (is_on(&tia->player0))     return copy_color(&tia->player0);
         if (is_on(&tia->missile0))    return copy_color(&tia->missile0);
         if (is_on(&tia->player1))     return copy_color(&tia->player1);
         if (is_on(&tia->missile1))    return copy_color(&tia->missile1);
         break;

      case TIA_PRIORITY_SCORE:  /* CTRLPF D2=0, D1=1 */
         /* Formally we have (priority from highest to lowest)
            PF/P0/M0 => P1/M1 => BL => BK
            for the first half and
            P0/M0 => PF/P1/M1 => BL => BK
            for the second half. However, the first ordering is
            equivalent to the second (PF has the same color as P0/M0),
            so we can just write */
         if (is_on(&tia->player0))     return copy_color(&tia->player0);
         if (is_on(&tia->missile0))    return copy_color(&tia->missile0);
         if (is_on(&tia->playfield))   return playfield_color(&tia->playfield);
         if (is_on(&tia->player1))     return copy_color(&tia->player1);
         if (is_on(&tia->missile1))    return copy_color(&tia->missile1);
         if (is_on(&tia->ball))        return tia->ball.color;
         break;

      default:                  /* CTRLPF D2=0, D1=0 */
         /* Priority from highest to lowest:
            P0/M0 => P1/M1 => PF/BL => BK */
         if (is_on(&tia->player0))     return copy_color(&tia->player0);
         if (is_on(&tia->missile0))    return copy_color(&tia->missile0);
         if (is_on(&tia->player1))     return copy_color(&tia->player1);
         if (is_on(&tia->missile1))    return copy_color(&tia->missile1);
         if (is_on(&tia->playfield))   return playfield_color(&tia->playfield);
         if (is_on(&tia->ball))        return tia->ball.color;
         break;
   }

   return tia->background.color;
}

TIA_INLINE void render_pixel(tia_t *tia, uint32_t x, uint32_t y)
{
   uint8_t color;

   if (x >= TIA_H_PIXEL)
      return;

   color = tia->frame_manager->vblank ? 0 : pixel_color(tia);
   tia->back_buffer[y * TIA_H_PIXEL + x] = color;
   if (tia->is_layout_detector)
      frame_manager_pixel_color(tia->frame_manager, color);
}

static void tick_hframe(tia_t *tia)
{
   const uint32_t y = tia->frame_manager->y;
   const uint32_t x = tia->hctr - TIA_H_BLANK_CLOCKS - tia->hctr_delta;

   tia->collision_update_required = true;

   playfield_tick(&tia->playfield, x);
   missile_tick(&tia->missile0, tia->hctr, true);
   missile_tick(&tia->missile1, tia->hctr, true);
   player_tick(&tia->player0);
   player_tick(&tia->player1);
   ball_tick(&tia->ball, true);

   if (tia->frame_manager->is_rendering)
      render_pixel(tia, x, y);
}

/* The movement clock runs at a quarter of the colour clock. */
static void tick_movement(tia_t *tia)
{
   const bool hblank = tia->hstate == TIA_HSTATE_BLANK;
   const uint8_t movement_counter = tia->movement_clock > 15 ? 0 : tia->movement_clock;

   missile_movement_tick(&tia->missile0, movement_counter, tia->hctr, hblank);
   missile_movement_tick(&tia->missile1, movement_counter, tia->hctr, hblank);
   player_movement_tick(&tia->player0, movement_counter, hblank);
   player_movement_tick(&tia->player1, movement_counter, hblank);
   ball_movement_tick(&tia->ball, movement_counter, hblank);

   tia->movement_in_progress =
      tia->missile0.is_moving ||
      tia->missile1.is_moving ||
      tia->player0.is_moving  ||
      tia->player1.is_moving  ||
      tia->ball.is_moving;

   /* The objects may have moved onto each other */
   if (tia->movement_in_progress)
      schedule_collision_update(tia);

   ++tia->movement_clock;
}

void tia_flush_line_cache(tia_t *tia)
{
   const bool was_caching = tia->lines_since_change >= 2;

   tia->lines_since_change = 0;

   if (was_caching)
   {
      const uint8_t rewind_cycles = tia->hctr;

      for (tia->hctr = 0; tia->hctr < rewind_cycles; ++tia->hctr)
      {
         if (tia->hstate == TIA_HSTATE_BLANK)
            tick_hblank(tia);
         else
            tick_hframe(tia);
      }
   }
}

/* A line like the one above: copy it instead of drawing it. */
static void clone_last_line(tia_t *tia)
{
   if (tia->is_layout_detector)
   {
      /* Only the colours count, and they are those of the line above. */
      unsigned i;

      for (i = 0; i < TIA_H_PIXEL; ++i)
         frame_manager_pixel_color(tia->frame_manager, tia->back_buffer[i]);
   }
   else
   {
      const size_t y = tia->frame_manager->y;

      if (!tia->frame_manager->is_rendering || y == 0)
         return;

      memcpy(tia->back_buffer + y * TIA_H_PIXEL,
             tia->back_buffer + (y - 1) * TIA_H_PIXEL, TIA_H_PIXEL);

      if (tia->watches_flicker)
      {
         const int f = tia->flicker_frame;

         tia->pos_p0[y][f] = tia->pos_p0[y - 1][f];
         tia->pos_p1[y][f] = tia->pos_p1[y - 1][f];
         tia->pos_m0[y][f] = tia->pos_m0[y - 1][f];
         tia->pos_m1[y][f] = tia->pos_m1[y - 1][f];
         tia->pos_bl[y][f] = tia->pos_bl[y - 1][f];
         tia->pat_pf[y][f] = tia->pat_pf[y - 1][f];
      }
   }
}

TIA_INLINE void next_line(tia_t *tia)
{
   bool cloned = false;

   if (tia->lines_since_change >= 2)
   {
      clone_last_line(tia);
      cloned = true;
   }

   tia->hctr = 0;

   if (!tia->movement_in_progress && tia->lines_since_change < 2)
      ++tia->lines_since_change;

   tia->hstate     = TIA_HSTATE_BLANK;
   tia->hctr_delta = 0;

   frame_manager_next_line(tia->frame_manager);
   missile_next_line(&tia->missile0);
   missile_next_line(&tia->missile1);
   player_update_collision(&tia->player0);
   player_update_collision(&tia->player1);
   ball_next_line(&tia->ball);
   tia->playfield.collision = tia->playfield.collision_mask_disabled;

   if (tia->frame_manager->is_rendering)
   {
      if (tia->frame_manager->y == 0)
         tia_flush_line_cache(tia);

      /* Remember where the objects are, to find out whether they flicker. */
      if (tia->watches_flicker)
      {
         const uint32_t y = tia->frame_manager->y;
         const int f      = tia->flicker_frame;

         tia->pos_p0[y][f] = tia_player_position(tia, &tia->player0);
         tia->pos_p1[y][f] = tia_player_position(tia, &tia->player1);
         if (is_on(&tia->missile0))
            tia->pos_m0[y][f] = tia_missile_position(tia, &tia->missile0);
         if (is_on(&tia->missile1))
            tia->pos_m1[y][f] = tia_missile_position(tia, &tia->missile1);
         if (is_on(&tia->ball))
            tia->pos_bl[y][f] = tia_ball_position(tia, &tia->ball);
         tia->pat_pf[y][f] =
              ((uint32_t)tia->shadow_registers[PF0] << 16)
            | ((uint32_t)tia->shadow_registers[PF1] << 8)
            |  (uint32_t)tia->shadow_registers[PF2];
         if (!cloned)
            tia->frame_end = y;
      }
   }
   m6502_clear_halt_request(tia->system->cpu);
}

static void clear_hmove_comb(tia_t *tia)
{
   if (tia->frame_manager->is_rendering && tia->hstate == TIA_HSTATE_BLANK)
      memset(tia->back_buffer + tia->frame_manager->y * TIA_H_PIXEL, tia->color_hblank, 8);
}

static void apply_rsync(tia_t *tia)
{
   const uint32_t x = tia->hctr > TIA_H_BLANK_CLOCKS ? tia->hctr - TIA_H_BLANK_CLOCKS : 0;

   tia->hctr_delta = TIA_H_CLOCKS - 3 - tia->hctr;
   if (tia->frame_manager->is_rendering)
      memset(tia->back_buffer + tia->frame_manager->y * TIA_H_PIXEL + x, 0, TIA_H_PIXEL - x);

   tia->hctr = TIA_H_CLOCKS - 3;
   /* The end of the line comes earlier than the CPU knows */
   m6502_look_up(tia->system->cpu);
}

static void delayed_write(tia_t *tia, uint8_t address, uint8_t value)
{
   if (address < 64)
      tia->shadow_registers[address] = value;

   switch (address)
   {
      case VBLANK:
         tia_flush_line_cache(tia);
         frame_manager_set_vblank(tia->frame_manager, (value & 0x02) != 0);
         break;

      case HMOVE:
         tia_flush_line_cache(tia);

         tia->movement_clock       = 0;
         tia->movement_in_progress = true;

         if (!tia->extended_hblank)
         {
            clear_hmove_comb(tia);
            tia->extended_hblank = true;
         }

         tia->missile0.is_moving = true;
         tia->missile1.is_moving = true;
         tia->player0.is_moving  = true;
         tia->player1.is_moving  = true;
         tia->ball.is_moving     = true;
         break;

      case PF0:
         playfield_pf0(tia, &tia->playfield, value);
         break;

      case PF1:
         playfield_pf1(tia, &tia->playfield, value);
         break;

      case PF2:
         playfield_pf2(tia, &tia->playfield, value);
         break;

      case COLUBK:
         background_set_color(tia, &tia->background, value);
         break;

      case COLUPF:
         playfield_set_color(tia, &tia->playfield, value);
         ball_set_color(tia, &tia->ball, value);
         break;

      case HMM0:
         missile_hmm(&tia->missile0, value);
         break;

      case HMM1:
         missile_hmm(&tia->missile1, value);
         break;

      case HMCLR:
         /* The registers read back as zero as well. */
         missile_hmm(&tia->missile0, 0);  tia->shadow_registers[HMM0] = 0;
         missile_hmm(&tia->missile1, 0);  tia->shadow_registers[HMM1] = 0;
         player_hmp(&tia->player0, 0);    tia->shadow_registers[HMP0] = 0;
         player_hmp(&tia->player1, 0);    tia->shadow_registers[HMP1] = 0;
         ball_hmbl(&tia->ball, 0);        tia->shadow_registers[HMBL] = 0;
         break;

      case GRP0:
         player_grp(tia, &tia->player0, value);
         break;

      case GRP1:
         player_grp(tia, &tia->player1, value);
         break;

      case TIA_SHUFFLE_P0:
         player_shuffle_patterns(tia, &tia->player0);
         break;

      case TIA_SHUFFLE_P1:
         player_shuffle_patterns(tia, &tia->player1);
         break;

      case TIA_SHUFFLE_BL:
         ball_shuffle_status(tia, &tia->ball);
         break;

      case HMP0:
         player_hmp(&tia->player0, value);
         break;

      case HMP1:
         player_hmp(&tia->player1, value);
         break;

      case HMBL:
         ball_hmbl(&tia->ball, value);
         break;

      case REFP0:
         player_refp(tia, &tia->player0, value);
         break;

      case REFP1:
         player_refp(tia, &tia->player1, value);
         break;

      case ENABL:
         ball_enabl(tia, &tia->ball, value);
         break;

      case ENAM0:
         missile_enam(tia, &tia->missile0, value);
         break;

      case ENAM1:
         missile_enam(tia, &tia->missile1, value);
         break;

      default:
         break;
   }
}

/* ---------------------------------------------------------------------- */
/* Stretches of a line                                                    */
/* ---------------------------------------------------------------------- */

/* A table with an entry for each of the 160 values of a counter */
#define COUNTERS4(entry, a, b, n)  entry(a, b, n), entry(a, b, (n) + 1), \
                                   entry(a, b, (n) + 2), entry(a, b, (n) + 3)
#define COUNTERS16(entry, a, b, n) COUNTERS4(entry, a, b, n), COUNTERS4(entry, a, b, (n) + 4), \
                                   COUNTERS4(entry, a, b, (n) + 8), \
                                   COUNTERS4(entry, a, b, (n) + 12)
#define COUNTERS160(entry, a, b)   COUNTERS16(entry, a, b, 0),   COUNTERS16(entry, a, b, 16), \
                                   COUNTERS16(entry, a, b, 32),  COUNTERS16(entry, a, b, 48), \
                                   COUNTERS16(entry, a, b, 64),  COUNTERS16(entry, a, b, 80), \
                                   COUNTERS16(entry, a, b, 96),  COUNTERS16(entry, a, b, 112), \
                                   COUNTERS16(entry, a, b, 128), COUNTERS16(entry, a, b, 144)

/* After how many clocks a player or missile starts to be drawn: that is where its
   counter gets to 'a', 'b' or 156, see draw_counter_decodes. */
#define CLOCKS_TO_START(a, b, n) \
   ((n) <= (a) ? (a) - (n) : (n) <= (b) ? (b) - (n) : (n) <= 156 ? 156 - (n) : \
    (a) + TIA_H_PIXEL - (n))

static const uint8_t start_clocks[8][TIA_H_PIXEL] = {
   { COUNTERS160(CLOCKS_TO_START, 156, 156) },
   { COUNTERS160(CLOCKS_TO_START, 12, 156) },
   { COUNTERS160(CLOCKS_TO_START, 28, 156) },
   { COUNTERS160(CLOCKS_TO_START, 12, 28) },
   { COUNTERS160(CLOCKS_TO_START, 60, 156) },
   { COUNTERS160(CLOCKS_TO_START, 156, 156) },
   { COUNTERS160(CLOCKS_TO_START, 28, 60) },
   { COUNTERS160(CLOCKS_TO_START, 156, 156) }
};
#define clocks_to_start(decodes_offset, counter) ((uint32_t)start_clocks[decodes_offset][counter])

TIA_INLINE uint8_t counter_after(uint32_t counter, uint32_t clocks)
{
   counter += clocks;
   return (uint8_t)(counter >= TIA_H_PIXEL ? counter - TIA_H_PIXEL : counter);
}

/* A table with an entry for each number up to 63, or 255 */
#define ENTRIES4(entry, n)  entry(n), entry((n) + 1), entry((n) + 2), entry((n) + 3)
#define ENTRIES16(entry, n) ENTRIES4(entry, n), ENTRIES4(entry, (n) + 4), \
                            ENTRIES4(entry, (n) + 8), ENTRIES4(entry, (n) + 12)
#define ENTRIES64(entry)    ENTRIES64_FROM(entry, 0)
#define ENTRIES64_FROM(entry, n) ENTRIES16(entry, n), ENTRIES16(entry, (n) + 16), \
                            ENTRIES16(entry, (n) + 32), ENTRIES16(entry, (n) + 48)
#define ENTRIES256(entry)   ENTRIES64_FROM(entry, 0),   ENTRIES64_FROM(entry, 64), \
                            ENTRIES64_FROM(entry, 128), ENTRIES64_FROM(entry, 192)

/* Eight pixels, with the lowest bit for the first one */
#define PIXEL_OF(n, i) ((n) & (1 << (i)) ? 0xff : 0)
#define PIXELS_OF(n) \
   { PIXEL_OF(n, 0), PIXEL_OF(n, 1), PIXEL_OF(n, 2), PIXEL_OF(n, 3), \
     PIXEL_OF(n, 4), PIXEL_OF(n, 5), PIXEL_OF(n, 6), PIXEL_OF(n, 7) }
static const uint8_t pixels_of[256][8] = { ENTRIES256(PIXELS_OF) };

/* Sets 'bit' in those of the next eight pixels that are in 'pattern' */
TIA_INLINE void mark(uint8_t *pixels, uint32_t pattern, uint8_t bit)
{
   uint32_t some[2];
   uint32_t both[2];
   const uint32_t bits = bit * (uint32_t)0x01010101;

   memcpy(some, pixels, sizeof(some));
   memcpy(both, pixels_of[pattern], sizeof(both));
   some[0] |= both[0] & bits;
   some[1] |= both[1] & bits;
   memcpy(pixels, some, sizeof(some));
}

/* The functions below do what the ticks do for many clocks of the visible line. They set the bit of their object in the pixels it is seen in,
   and answer whether there are any. */

static bool player_run(tia_player_t *pl, uint8_t *pixels, uint32_t clocks, uint8_t bit)
{
   uint32_t i   = 0;
   bool is_lit  = false;
   bool is_seen = false;

   while (i < clocks)
   {
      uint32_t left        = clocks - i;
      const uint32_t start = clocks_to_start(pl->decodes_offset, pl->counter);

      if (start && !pl->is_rendering)
      {
         /* Nothing until the next copy */
         if (left > start)
            left = start;
         is_lit      = false;
         pl->counter = counter_after(pl->counter, left);
         i          += left;
      }
      else if (start && pl->divider == 1 && pl->divider_change_counter < 0
            && pl->sample_counter < 8)
      {
         if (left > start)
            left = start;

         if (pl->render_counter < 0)
         {
            /* The copy has started, but isn't seen yet */
            if (left > (uint32_t)-pl->render_counter)
               left = (uint32_t)-pl->render_counter;
            is_lit = false;
         }
         else
         {
            uint32_t pattern = (uint32_t)pl->pattern >> pl->sample_counter;

            if (left > 8U - pl->sample_counter)
               left = 8U - pl->sample_counter;
            pattern            &= (1U << left) - 1;
            is_seen            |= pattern != 0;
            is_lit              = (pattern >> (left - 1)) != 0;
            mark(pixels + i, pattern, bit);
            pl->sample_counter += (uint8_t)left;
            if (pl->sample_counter > 7)
               pl->is_rendering = false;
         }
         pl->render_counter += (int8_t)left;
         pl->counter         = counter_after(pl->counter, left);
         i                  += left;
      }
      else
      {
         player_tick(pl);
         is_lit = is_on(pl);
         if (is_lit)
         {
            is_seen    = true;
            pixels[i] |= bit;
         }
         i++;
      }
   }

   pl->collision = is_lit ? pl->collision_mask_enabled : pl->collision_mask_disabled;
   return is_seen;
}

/* Missiles and the ball are a bar: from where their counter for it gets to 0, up to
   its width. This draws what is left of it, and answers how many clocks that takes. */
#define run_bar(object, pixels, i, left, bit, is_seen_now) \
   if ((object)->render_counter < 0) \
   { \
      if (left > (uint32_t)-(object)->render_counter) \
         left = (uint32_t)-(object)->render_counter; \
      is_visible = false; \
   } \
   else \
   { \
      if ((object)->render_counter >= (object)->width) \
         left = 1; \
      else if (left > (uint32_t)((object)->width - (object)->render_counter)) \
         left = (uint32_t)((object)->width - (object)->render_counter); \
      is_visible = true; \
      if ((object)->is_enabled) \
      { \
         is_seen_now = true; \
         mark(pixels + i, (1U << left) - 1, bit); \
      } \
   } \
   (object)->render_counter += (int8_t)left; \
   if ((object)->render_counter >= (object)->width) \
      (object)->is_rendering = false

static bool missile_run(tia_missile_t *ms, uint8_t *pixels, uint32_t clocks, uint8_t bit,
                        uint8_t hclock)
{
   uint32_t i      = 0;
   bool is_visible = false;
   bool is_seen    = false;

   while (i < clocks)
   {
      uint32_t left        = clocks - i;
      const uint32_t start = ms->resmp ? TIA_H_PIXEL
         : clocks_to_start(ms->decodes_offset, ms->counter);

      /* Movement changes the width of what is drawn */
      if (!start || (ms->is_moving && ms->is_rendering))
      {
         missile_tick(ms, (uint8_t)(hclock + i), true);
         is_visible = ms->is_visible;
         if (is_on(ms))
         {
            is_seen    = true;
            pixels[i] |= bit;
         }
         i++;
         continue;
      }

      if (left > start)
         left = start;
      if (!ms->is_rendering)
         is_visible = false;
      else
      {
         const bool is_early = ms->render_counter < 0;

         run_bar(ms, pixels, i, left, bit, is_seen);
         if (is_early && ms->render_counter >= 0)
            ms->effective_width = ms->width;
      }
      ms->counter = counter_after(ms->counter, left);
      i          += left;
   }

   ms->is_visible = is_visible;
   missile_update_collision(ms);
   return is_seen;
}

static bool ball_run(tia_ball_t *bl, uint8_t *pixels, uint32_t clocks, uint8_t bit)
{
   uint32_t i      = 0;
   bool is_visible = false;
   bool is_seen    = false;

   while (i < clocks)
   {
      uint32_t left        = clocks - i;
      const uint32_t start = clocks_to_start(0, bl->counter);

      if (!start || (bl->is_moving && bl->is_rendering))
      {
         ball_tick(bl, true);
         is_visible = bl->signal_active;
         if (is_on(bl))
         {
            is_seen    = true;
            pixels[i] |= bit;
         }
         i++;
         continue;
      }

      if (left > start)
         left = start;
      if (!bl->is_rendering)
         is_visible = false;
      else
      {
         run_bar(bl, pixels, i, left, bit, is_seen);
      }
      bl->counter = counter_after(bl->counter, left);
      i          += left;
   }

   bl->signal_active = is_visible;
   ball_update_collision(bl);
   return is_seen;
}
#undef run_bar

/* The object that is seen, for each priority as in pixel_color() */
#define FIRST_PFP(n) \
   ((n) & PFBit ? TIA_FIXED_PF : (n) & BLBit ? TIA_FIXED_BL : \
    (n) & P0Bit ? TIA_FIXED_P0 : (n) & M0Bit ? TIA_FIXED_M0 : \
    (n) & P1Bit ? TIA_FIXED_P1 : (n) & M1Bit ? TIA_FIXED_M1 : TIA_FIXED_BK)
#define FIRST_SCORE(n) \
   ((n) & P0Bit ? TIA_FIXED_P0 : (n) & M0Bit ? TIA_FIXED_M0 : \
    (n) & PFBit ? TIA_FIXED_PF : (n) & P1Bit ? TIA_FIXED_P1 : \
    (n) & M1Bit ? TIA_FIXED_M1 : (n) & BLBit ? TIA_FIXED_BL : TIA_FIXED_BK)
#define FIRST_NORMAL(n) \
   ((n) & P0Bit ? TIA_FIXED_P0 : (n) & M0Bit ? TIA_FIXED_M0 : \
    (n) & P1Bit ? TIA_FIXED_P1 : (n) & M1Bit ? TIA_FIXED_M1 : \
    (n) & PFBit ? TIA_FIXED_PF : (n) & BLBit ? TIA_FIXED_BL : TIA_FIXED_BK)

static const uint8_t first_objects[3][64] = {
   { ENTRIES64(FIRST_PFP) },
   { ENTRIES64(FIRST_SCORE) },
   { ENTRIES64(FIRST_NORMAL) }
};

/* The pairs that collide, which are the masks of all objects together */
#define MASK_OF(n, bit, pairs) ((n) & (bit) ? 0xFFFF : ~(pairs) & 0x7FFF)
#define COLLISIONS(n) \
   (MASK_OF(n, P0Bit, TIA_COLLISION_PLAYER0)  & MASK_OF(n, P1Bit, TIA_COLLISION_PLAYER1)  & \
    MASK_OF(n, M0Bit, TIA_COLLISION_MISSILE0) & MASK_OF(n, M1Bit, TIA_COLLISION_MISSILE1) & \
    MASK_OF(n, BLBit, TIA_COLLISION_BALL)     & MASK_OF(n, PFBit, TIA_COLLISION_PLAYFIELD))

static const uint16_t collisions_of[64] = { ENTRIES64(COLLISIONS) };

/* Often there are only a few until the program or HMOVE does something */
TIA_INLINE void fill(uint8_t *out, uint8_t color, uint32_t size)
{
   switch (size)
   {
      case 4:
         out[3] = color;
         /* fall through */
      case 3:
         out[2] = color;
         /* fall through */
      case 2:
         out[1] = color;
         /* fall through */
      case 1:
         out[0] = color;
         break;
      default:
         memset(out, color, size);
   }
}

/* Four pixels of the playfield at a time, or as many as are the same if there are no
   'pixels' of objects. Bit 'first_bit' of the pattern is for the pixels from 0, and
   'step' goes to the next. */
TIA_INLINE uint32_t playfield_run(tia_playfield_t *pf, uint32_t at, uint32_t clocks,
                                  int first_bit, int step, const uint8_t *pixels,
                                  uint8_t *out, bool is_blanked, const uint8_t *colors,
                                  const uint8_t *first, uint32_t *collisions)
{
   uint32_t i             = 0;
   uint32_t is_set        = is_on(pf);
   const uint32_t pattern = pf->effective_pattern;

#define pattern_bit(x) ((pattern >> (first_bit + step * (int)((x) >> 2))) & 1)
   if (!(at & 3))
      is_set = pattern_bit(at);

   for (;;)
   {
      uint8_t color;
      const uint32_t start = i;

      i += 4 - ((at + i) & 3);
      if (!pixels)
      {
         if (!pattern && !is_set)
            i = clocks;
         else
            while (i < clocks && pattern_bit(at + i) == is_set)
               i += 4;
      }
      if (i > clocks)
         i = clocks;

      color = is_blanked ? 0 : colors[first[is_set ? PFBit : 0]];
      if (pixels)
      {
         uint32_t j;
         uint32_t some;

         /* Four pixels at most, and there is room for as many */
         memcpy(&some, pixels + start, sizeof(some));
         if (some)
         {
            for (j = start; j < i; j++)
            {
               const unsigned objects = pixels[j] | (is_set ? PFBit : 0);

               *collisions |= collisions_of[objects];
               if (out)
                  out[j] = colors[first[objects]];
            }
         }
         else if (out)
            fill(out + start, color, i - start);
      }
      else if (out)
         fill(out + start, color, i - start);

      if (i == clocks)
         break;
      is_set = pattern_bit(at + i);
   }
#undef pattern_bit

   /* Unless it still is what it was before */
   if (((at + clocks - 1) & ~(uint32_t)3) >= at)
      pf->collision = is_set ? pf->collision_mask_enabled : pf->collision_mask_disabled;
   return clocks;
}

#define has_inverted_clock(object) \
   ((object)->use_inverted_phase_clock && (object)->inverted_phase_clock)

/* Draws up to 'clocks' pixels at once, and answers how many. 0 if the next one
   needs tick_hframe(). */
static uint32_t run_hframe(tia_t *tia, uint32_t clocks)
{
   uint32_t i;
   uint8_t pixels[TIA_H_PIXEL + 8];
   uint8_t colors[TIA_FIXED_OBJECTS];
   bool is_seen          = false;
   uint32_t collisions   = 0;
   frame_manager_t *fm   = tia->frame_manager;
   tia_playfield_t *pf   = &tia->playfield;
   const uint32_t x      = tia->hctr - TIA_H_BLANK_CLOCKS - tia->hctr_delta;
   const uint8_t *first  = first_objects[tia->priority];
   const bool is_blanked = fm->vblank;
   uint8_t *out          = fm->is_rendering ? tia->back_buffer + fm->y * TIA_H_PIXEL + x : NULL;

   /* With fixed colors, the copies of an object differ */
   if (x >= TIA_H_PIXEL || tia->is_layout_detector || tia->color_hblank
         || has_inverted_clock(&tia->player0)  || has_inverted_clock(&tia->player1)
         || has_inverted_clock(&tia->missile0) || has_inverted_clock(&tia->missile1)
         || has_inverted_clock(&tia->ball))
      return 0;
   if (clocks > TIA_H_PIXEL - x)
      clocks = TIA_H_PIXEL - x;

   for (i = 0; i < clocks; i += 8)
      memset(pixels + i, 0, 8);

/* Most of the time, an object is somewhere else on the line */
#define run_object(object, start, run) \
   if (!(object)->is_rendering && (start) >= clocks) \
   { \
      (object)->counter   = counter_after((object)->counter, clocks); \
      (object)->collision = (object)->collision_mask_disabled; \
   } \
   else if (run) \
      is_seen = true

   run_object(&tia->player0, clocks_to_start(tia->player0.decodes_offset, tia->player0.counter),
         player_run(&tia->player0, pixels, clocks, P0Bit));
   run_object(&tia->player1, clocks_to_start(tia->player1.decodes_offset, tia->player1.counter),
         player_run(&tia->player1, pixels, clocks, P1Bit));
   tia->missile0.is_visible = false;
   run_object(&tia->missile0, tia->missile0.resmp ? TIA_H_PIXEL :
         clocks_to_start(tia->missile0.decodes_offset, tia->missile0.counter),
         missile_run(&tia->missile0, pixels, clocks, M0Bit, tia->hctr));
   tia->missile1.is_visible = false;
   run_object(&tia->missile1, tia->missile1.resmp ? TIA_H_PIXEL :
         clocks_to_start(tia->missile1.decodes_offset, tia->missile1.counter),
         missile_run(&tia->missile1, pixels, clocks, M1Bit, tia->hctr));
   tia->ball.signal_active = false;
   run_object(&tia->ball, clocks_to_start(0, tia->ball.counter),
         ball_run(&tia->ball, pixels, clocks, BLBit));
#undef run_object

   colors[TIA_FIXED_P0] = tia->player0.color;
   colors[TIA_FIXED_M0] = tia->missile0.color;
   colors[TIA_FIXED_P1] = tia->player1.color;
   colors[TIA_FIXED_M1] = tia->missile1.color;
   colors[TIA_FIXED_BL] = tia->ball.color;
   colors[TIA_FIXED_BK] = tia->background.color;

   i = 0;
   if (!is_seen && (x & 3) + clocks <= 4 && (x >> 2) != (TIA_H_PIXEL / 2 - 1) >> 2)
   {
      /* While HMOVE is going on, it is just these four */
      playfield_tick(pf, x);
      if (out)
         fill(out, is_blanked ? 0 : is_on(pf) ? playfield_color(pf) :
               tia->background.color, clocks);
      i = clocks;
   }

   /* The playfield changes its color in the center, and maybe one clock before. Which way
      round the right half is depends on that clock, too. */
   while (i < clocks)
   {
      int first_bit;
      int step                = 1;
      uint32_t left           = clocks - i;
      const uint32_t at       = x + i;
      const uint32_t part_end = at < TIA_H_PIXEL / 2 - 1 ? TIA_H_PIXEL / 2 - 1 :
            at < TIA_H_PIXEL / 2 ? TIA_H_PIXEL / 2 : TIA_H_PIXEL;

      if (at == 0 || at == TIA_H_PIXEL / 2 - 1)
         pf->refp = pf->reflected;
      if (left > part_end - at)
         left = part_end - at;
      if (at < TIA_H_PIXEL / 2)
         first_bit = 0;
      else if (pf->refp)
      {
         first_bit = 39;
         step      = -1;
      }
      else
         first_bit = -20;

      pf->x                = at;
      colors[TIA_FIXED_PF] = playfield_color(pf);
      i                   += playfield_run(pf, at, left, first_bit, step,
            is_blanked ? NULL : is_seen ? pixels + i : NULL, out ? out + i : NULL,
            is_blanked, colors, first, &collisions);
   }
   pf->x = x + clocks - 1;

   tia->collision_mask            |= collisions;
   tia->collision_update_required  = true;
   tia->collision_update_scheduled = false;
   return clocks;
}

/* The collisions of all objects as they are now */
#define current_collisions(tia) \
   ((tia)->player0.collision  & (tia)->player1.collision  & \
    (tia)->missile0.collision & (tia)->missile1.collision & \
    (tia)->ball.collision     & (tia)->playfield.collision)

/* Does as many clocks at once as there are without a special one, but not more than
   'clocks', and answers how many. */
static uint32_t run_clocks(tia_t *tia, uint32_t clocks)
{
   uint32_t left;
   const uint32_t hctr    = tia->hctr;
   const unsigned index   = tia->delay_queue.index;
   const unsigned pending = tia->delay_queue.pending;

   if (clocks > TIA_H_CLOCKS - hctr)
      clocks = TIA_H_CLOCKS - hctr;

   if (pending)
   {
      /* Up to the next write that takes effect */
      const unsigned from_now = (pending >> index) | (pending << (DELAY_QUEUE_LENGTH - index));

      left = (uint32_t)compat_ctz(from_now);
      if (clocks > left)
         clocks = left;
   }

   if (tia->lines_since_change >= 2)
   {
      /* Is only looked at in the clock it is scheduled for */
      tia->collision_update_required  = tia->collision_update_scheduled && clocks == 1;
      tia->collision_update_scheduled = false;
      return clocks;
   }

   if (tia->movement_in_progress)
   {
      /* The movement clock runs at a quarter of the color clock */
      left = 4 - (hctr & 0x03);
      if (clocks > left)
         clocks = left;
   }
   if (tia->hstate == TIA_HSTATE_FRAME)
      return run_hframe(tia, clocks);

   /* See tick_hblank() */
   if (hctr == 0 || hctr == TIA_H_BLANK_CLOCKS - 1 || hctr == TIA_H_BLANK_CLOCKS + 7
         || (tia->extended_hblank && hctr > TIA_H_BLANK_CLOCKS - 1))
      return 0;
   left = (hctr < TIA_H_BLANK_CLOCKS - 1 ? TIA_H_BLANK_CLOCKS - 1 :
         hctr < TIA_H_BLANK_CLOCKS + 7 ? TIA_H_BLANK_CLOCKS + 7 : TIA_H_CLOCKS) - hctr;
   if (clocks > left)
      clocks = left;
   if (tia->collision_update_scheduled && !tia->frame_manager->vblank)
      tia->collision_mask |= current_collisions(tia);
   tia->collision_update_required  = tia->collision_update_scheduled && clocks == 1;
   tia->collision_update_scheduled = false;
   return clocks;
}

/* The writes that take effect on this clock */
static void apply_writes(tia_t *tia)
{
   uint8_t i;
   delay_queue_t *queue      = &tia->delay_queue;
   delay_queue_member_t *due = &queue->members[queue->index];

   for (i = 0; i < due->size; ++i)
   {
      delayed_write(tia, due->entries[i].address, due->entries[i].value);
      queue->indices[due->entries[i].address] = 0xFF;
   }
   due->size       = 0;
   queue->pending &= ~(1 << queue->index);
}

/* One clock, with all else that can happen on it */
static void tick(tia_t *tia)
{
   tia->collision_update_required  = tia->collision_update_scheduled;
   tia->collision_update_scheduled = false;

   if (tia->lines_since_change < 2)
   {
      if (tia->hstate == TIA_HSTATE_BLANK)
         tick_hblank(tia);
      else
         tick_hframe(tia);

      if (tia->collision_update_required && !tia->frame_manager->vblank)
         tia->collision_mask |= current_collisions(tia);
   }
}

static void cycle(tia_t *tia, uint32_t color_clocks)
{
   tia_audio_run(&tia->audio, color_clocks);
   tia->timestamp += color_clocks;

   while (color_clocks)
   {
      uint32_t clocks;

      if (tia->delay_queue.pending & (1 << tia->delay_queue.index))
         apply_writes(tia);
      if (tia->movement_in_progress && !(tia->hctr & 0x03) && tia->lines_since_change < 2)
         tick_movement(tia);
      clocks = run_clocks(tia, color_clocks);

      if (!clocks)
      {
         tick(tia);
         clocks = 1;
      }

      color_clocks          -= clocks;
      tia->delay_queue.index = (uint8_t)((tia->delay_queue.index + clocks) % DELAY_QUEUE_LENGTH);
      tia->hctr             += (uint8_t)clocks;
      if (tia->hctr >= TIA_H_CLOCKS)
         next_line(tia);
   }
}

void tia_update_emulation(tia_t *tia)
{
   const uint64_t system_cycles = tia->system->cycles;
   const uint32_t cycles_to_run =
      TIA_CYCLE_CLOCKS * (uint32_t)(system_cycles - tia->last_cycle) + tia->sub_clock;

   tia->sub_clock  = 0;
   tia->last_cycle = system_cycles;

   cycle(tia, cycles_to_run);
}

void tia_on_halt(tia_t *tia)
{
   /* The rest of the line, in CPU cycles and what is left of one. */
   tia->sub_clock += (TIA_H_CLOCKS - tia->hctr) % TIA_H_CLOCKS;
   tia->system->cycles += tia->sub_clock / TIA_CYCLE_CLOCKS;
   tia->sub_clock %= TIA_CYCLE_CLOCKS;
}

/* ---------------------------------------------------------------------- */
/* Frames                                                                 */
/* ---------------------------------------------------------------------- */

static void on_frame_start(void *data)
{
   tia_t *tia = (tia_t*)data;

   tia->x_at_rendering_start = 0;

   /* Check for colour-loss emulation: frames with an odd number of lines
      have no colour on PAL. */
   if (tia->color_loss_enabled &&
       frame_manager_scanline_parity_changed(tia->frame_manager))
   {
      tia->color_loss_active =
         (tia->frame_manager->current_frame_final_lines & 0x1) != 0;

      apply_color_loss(tia);
   }
}

#define MIN_FLICKER_DELTA 6
#define MAX_FLICKER_DELTA (TIA_H_PIXEL - MIN_FLICKER_DELTA)
#define MIN_FLICKER_DIFF  4
#define PHOSPHOR_FRAMES   8

static void set_phosphor(const tia_t *tia, bool enable)
{
   const system_host_t *host = &tia->system->host;

   if (host->phosphor)
      host->phosphor(host->phosphor_data, enable);
}

#define count_flicker(count, positions, y, a, b) \
   do { \
      const int delta = abs((int)(positions)[y][a] - (int)(positions)[y][b]); \
      if (delta >= MIN_FLICKER_DELTA && delta <= MAX_FLICKER_DELTA) \
         ++(count); \
   } while (0)

/* Objects that jump back and forth from frame to frame are drawn in turns;
   blending frames makes them all visible. */
static void detect_flicker(tia_t *tia)
{
   int frame;
   int diff_count[TIA_FLICKER_FRAMES - 1];
   const int current = tia->flicker_frame;

   for (frame = 0; frame < TIA_FLICKER_FRAMES - 1; ++frame)
   {
      uint32_t y;
      int count       = 0;
      const int other = (current + frame + 1) % TIA_FLICKER_FRAMES;

      for (y = 0; y <= tia->frame_end; ++y)
      {
         count_flicker(count, tia->pos_p0, y, current, other);
         count_flicker(count, tia->pos_p1, y, current, other);
         count_flicker(count, tia->pos_m0, y, current, other);
         count_flicker(count, tia->pos_m1, y, current, other);
         count_flicker(count, tia->pos_bl, y, current, other);
         if (tia->pat_pf[y][current] != tia->pat_pf[y][other])
            ++count;
      }
      diff_count[frame] = count;
   }

   /* More difference to the previous frame than to the ones before. */
   if (diff_count[0] > MIN_FLICKER_DIFF &&
       (diff_count[0] > diff_count[1] * 1.1 ||
        diff_count[0] > diff_count[2] * 1.2 ||
        diff_count[0] > diff_count[3] * 1.3))
   {
      if (tia->flicker_count < PHOSPHOR_FRAMES)
      {
         tia->flicker_count += 2; /* enabled phosphor twice as fast */
         if (tia->flicker_count >= PHOSPHOR_FRAMES && !tia->auto_phosphor_active)
         {
            tia->auto_phosphor_active = true;
            set_phosphor(tia, true);
            /* If auto-on, disable phosphor automatic (always on) */
            if (tia->auto_phosphor_auto_on)
               tia->auto_phosphor_enabled = tia->watches_flicker = false;
         }
      }
   }
   else if (tia->flicker_count)
   {
      if (--tia->flicker_count == 0 && tia->auto_phosphor_active)
      {
         tia->auto_phosphor_active = false;
         set_phosphor(tia, false);
      }
   }

   if (--tia->flicker_frame < 0)
      tia->flicker_frame = TIA_FLICKER_FRAMES - 1;
}

static void on_frame_complete(void *data)
{
   tia_t *tia = (tia_t*)data;
   int32_t missing_scanlines;

   m6502_stop(tia->system->cpu);

   if (tia->x_at_rendering_start > 0)
      memset(tia->back_buffer, 0, tia->x_at_rendering_start);

   /* Blank out any extra lines not drawn this frame. */
   missing_scanlines = frame_manager_missing_scanlines(tia->frame_manager);
   if (missing_scanlines > 0)
      memset(tia->back_buffer + TIA_H_PIXEL * tia->frame_manager->y, 0,
             missing_scanlines * TIA_H_PIXEL);

   tia->front_buffer_scanlines = tia_scanlines_last_frame(tia);

   if (tia->watches_flicker)
      detect_flicker(tia);

   ++tia->frames_since_last_render;
}

void tia_set_frame_manager(tia_t *tia, frame_manager_t *frame_manager, bool layout_detector)
{
   tia_clear_frame_manager(tia);

   tia->frame_manager      = frame_manager;
   tia->is_layout_detector = layout_detector;

   frame_manager->callback_data     = tia;
   frame_manager->on_frame_start    = on_frame_start;
   frame_manager->on_frame_complete = on_frame_complete;

   frame_manager_enable_jitter(frame_manager, tia->enable_jitter);
   frame_manager_set_jitter_sensitivity(frame_manager, tia->jitter_sensitivity);
   frame_manager->jitter_recovery = tia->jitter_recovery;
}

void tia_clear_frame_manager(tia_t *tia)
{
   if (!tia->frame_manager)
      return;

   tia->frame_manager->on_frame_start    = NULL;
   tia->frame_manager->on_frame_complete = NULL;

   tia->frame_manager = NULL;
}

void tia_reset(tia_t *tia, bool randomize)
{
   initialize(tia);

   if (tia->randomize && randomize)
   {
      uint32_t i;

      for (i = 0; i < 0x4000; ++i)
      {
         const uint16_t address = rng_next(tia->system->rng) & 0x3F;

         if (address <= 0x2F)
         {
            tia_poke(tia, address, (uint8_t)rng_next(tia->system->rng));
            cycle(tia, 1 + (rng_next(tia->system->rng) & 7)); /* process delay queue */
         }
      }
      cycle(tia, 76); /* just to be sure :) */
   }
}

void tia_render_to_frame_buffer(tia_t *tia)
{
   if (tia->frames_since_last_render == 0)
      return;

   tia->frames_since_last_render = 0;

   tia->frame_buffer_scanlines = tia->front_buffer_scanlines;
}

int16_t *tia_take_audio_frame(tia_t *tia, uint32_t *frames)
{
   tia_audio_catch_up(&tia->audio);
   *frames                 = tia->audio.sample_index;
   tia->audio.sample_index = 0;
   return tia->audio.frame;
}

/* ---------------------------------------------------------------------- */
/* Registers                                                              */
/* ---------------------------------------------------------------------- */

void tia_update_analog_readout(tia_t *tia, unsigned index)
{
   const system_t *system         = tia->system;
   const controller_t *controller = index & 2 ? system->right : system->left;

   analog_readout_update(&tia->analog_readouts[index & 3],
      controller->analog[index & 1 ? CONTROLLER_PIN_FIVE : CONTROLLER_PIN_NINE],
      tia->timestamp, system->timing);
}

static void left_analog_changed(void *tia, unsigned pin)
{
   tia_update_emulation((tia_t*)tia);
   tia_update_analog_readout((tia_t*)tia, pin == CONTROLLER_PIN_FIVE ? 1 : 0);
}

static void right_analog_changed(void *tia, unsigned pin)
{
   tia_update_emulation((tia_t*)tia);
   tia_update_analog_readout((tia_t*)tia, pin == CONTROLLER_PIN_FIVE ? 3 : 2);
}

void tia_bind_controllers(tia_t *tia)
{
   unsigned index;
   controller_t *left  = tia->system->left;
   controller_t *right = tia->system->right;

   left->analog_data     = tia;
   left->analog_changed  = left_analog_changed;
   right->analog_data    = tia;
   right->analog_changed = right_analog_changed;

   for (index = 0; index < 4; index++)
      tia_update_analog_readout(tia, index);
}

#define collision_of(tia, a, b) (((tia)->collision_mask & (a) & (b)) != 0)

uint8_t tia_coll_cxm0p(const tia_t *tia)
{
   return (collision_of(tia, TIA_COLLISION_MISSILE0, TIA_COLLISION_PLAYER0) ? 0x40 : 0)
        | (collision_of(tia, TIA_COLLISION_MISSILE0, TIA_COLLISION_PLAYER1) ? 0x80 : 0);
}

uint8_t tia_coll_cxm1p(const tia_t *tia)
{
   return (collision_of(tia, TIA_COLLISION_MISSILE1, TIA_COLLISION_PLAYER1) ? 0x40 : 0)
        | (collision_of(tia, TIA_COLLISION_MISSILE1, TIA_COLLISION_PLAYER0) ? 0x80 : 0);
}

uint8_t tia_coll_cxp0fb(const tia_t *tia)
{
   return (collision_of(tia, TIA_COLLISION_PLAYER0, TIA_COLLISION_BALL) ? 0x40 : 0)
        | (collision_of(tia, TIA_COLLISION_PLAYER0, TIA_COLLISION_PLAYFIELD) ? 0x80 : 0);
}

uint8_t tia_coll_cxp1fb(const tia_t *tia)
{
   return (collision_of(tia, TIA_COLLISION_PLAYER1, TIA_COLLISION_BALL) ? 0x40 : 0)
        | (collision_of(tia, TIA_COLLISION_PLAYER1, TIA_COLLISION_PLAYFIELD) ? 0x80 : 0);
}

uint8_t tia_coll_cxm0fb(const tia_t *tia)
{
   return (collision_of(tia, TIA_COLLISION_MISSILE0, TIA_COLLISION_BALL) ? 0x40 : 0)
        | (collision_of(tia, TIA_COLLISION_MISSILE0, TIA_COLLISION_PLAYFIELD) ? 0x80 : 0);
}

uint8_t tia_coll_cxm1fb(const tia_t *tia)
{
   return (collision_of(tia, TIA_COLLISION_MISSILE1, TIA_COLLISION_BALL) ? 0x40 : 0)
        | (collision_of(tia, TIA_COLLISION_MISSILE1, TIA_COLLISION_PLAYFIELD) ? 0x80 : 0);
}

uint8_t tia_coll_cxppmm(const tia_t *tia)
{
   return (collision_of(tia, TIA_COLLISION_MISSILE0, TIA_COLLISION_MISSILE1) ? 0x40 : 0)
        | (collision_of(tia, TIA_COLLISION_PLAYER0, TIA_COLLISION_PLAYER1) ? 0x80 : 0);
}

uint8_t tia_coll_cxblpf(const tia_t *tia)
{
   return collision_of(tia, TIA_COLLISION_BALL, TIA_COLLISION_PLAYFIELD) ? 0x80 : 0;
}

uint8_t tia_peek(tia_t *tia, uint16_t address)
{
   uint8_t result = 0;

   tia_update_emulation(tia);

   switch (address & 0x0F)
   {
      case CXM0P:
         result = tia_coll_cxm0p(tia) & 0xC0;
         break;

      case CXM1P:
         result = tia_coll_cxm1p(tia) & 0xC0;
         break;

      case CXP0FB:
         result = tia_coll_cxp0fb(tia) & 0xC0;
         break;

      case CXP1FB:
         result = tia_coll_cxp1fb(tia) & 0xC0;
         break;

      case CXM0FB:
         result = tia_coll_cxm0fb(tia) & 0xC0;
         break;

      case CXM1FB:
         result = tia_coll_cxm1fb(tia) & 0xC0;
         break;

      case CXPPMM:
         result = tia_coll_cxppmm(tia) & 0xC0;
         break;

      case CXBLPF:
         result = tia_coll_cxblpf(tia) & 0x80;
         break;

      case INPT0:
      case INPT1:
      case INPT2:
      case INPT3:
      {
         const unsigned index = (address & 0x0F) - INPT0;

         tia_update_analog_readout(tia, index);
         result = analog_readout_inpt(&tia->analog_readouts[index], tia->timestamp) & 0x80;
         break;
      }

      case INPT4:
         result = latched_input_inpt(&tia->input0,
            !controller_read(tia->system->left, CONTROLLER_PIN_SIX)) & 0x80;
         break;

      case INPT5:
         result = latched_input_inpt(&tia->input1,
            !controller_read(tia->system->right, CONTROLLER_PIN_SIX)) & 0x80;
         break;

      default:
         break;
   }

   /* The lower six bits are not driven by the chip. */
   return result | ((!tia->pins_driven ? tia->system->data_bus_state
                                       : rng_next(tia->system->rng)) & 0x3F);
}

static void update_dump_ports(tia_t *tia, uint8_t value)
{
   const bool new_is_dumped = (value & 0x80) != 0;

   if (tia->are_ports_dumped != new_is_dumped)
   {
      tia->are_ports_dumped  = new_is_dumped;
      tia->dump_ports_cycles = tia->system->cycles;
   }
}

static uint8_t resx_counter(const tia_t *tia)
{
   return tia->hstate == TIA_HSTATE_BLANK
      ? (tia->hctr >= RESX_LATE_HBLANK_THRESHOLD ? RESX_COUNTER_LATE_HBLANK
                                                 : RESX_COUNTER_HBLANK)
      : RESX_COUNTER_FRAME;
}

void tia_poke(tia_t *tia, uint16_t address, uint8_t value)
{
   unsigned i;

   tia_update_emulation(tia);

   address &= 0x3F;

   switch (address)
   {
      case WSYNC:
         m6502_request_halt(tia->system->cpu);
         break;

      case RSYNC:
         tia_flush_line_cache(tia);
         apply_rsync(tia);
         tia->shadow_registers[address] = value;
         break;

      case VSYNC:
         frame_manager_set_vsync(tia->frame_manager, (value & 0x02) != 0, tia->system->cycles);
         tia->shadow_registers[address] = value;
         break;

      case VBLANK:
         latched_input_vblank(&tia->input0, value);
         latched_input_vblank(&tia->input1, value);

         for (i = 0; i < 4; ++i)
            analog_readout_vblank(&tia->analog_readouts[i], value, tia->timestamp);
         update_dump_ports(tia, value);

         delay_queue_push(&tia->delay_queue, VBLANK, value, DELAY_VBLANK);
         break;

      case AUDV0:
         tia_audio_catch_up(&tia->audio);
         tia_audio_channel_audv(&tia->audio.channel0, value);
         tia->shadow_registers[address] = value;
         break;

      case AUDV1:
         tia_audio_catch_up(&tia->audio);
         tia_audio_channel_audv(&tia->audio.channel1, value);
         tia->shadow_registers[address] = value;
         break;

      case AUDF0:
         tia_audio_catch_up(&tia->audio);
         tia_audio_channel_audf(&tia->audio.channel0, value);
         tia->shadow_registers[address] = value;
         break;

      case AUDF1:
         tia_audio_catch_up(&tia->audio);
         tia_audio_channel_audf(&tia->audio.channel1, value);
         tia->shadow_registers[address] = value;
         break;

      case AUDC0:
         tia_audio_catch_up(&tia->audio);
         tia_audio_channel_audc(&tia->audio.channel0, value);
         tia->shadow_registers[address] = value;
         break;

      case AUDC1:
         tia_audio_catch_up(&tia->audio);
         tia_audio_channel_audc(&tia->audio.channel1, value);
         tia->shadow_registers[address] = value;
         break;

      case HMOVE:
         delay_queue_push(&tia->delay_queue, HMOVE, value, DELAY_HMOVE);
         break;

      case COLUBK:
         value &= 0xFE;
         if (tia->bk_color_delay)
            delay_queue_push(&tia->delay_queue, COLUBK, value, 1);
         else
         {
            background_set_color(tia, &tia->background, value);
            tia->shadow_registers[address] = value;
         }
         break;

      case COLUP0:
         value &= 0xFE;
         playfield_set_color_p0(tia, &tia->playfield, value);
         missile_set_color(tia, &tia->missile0, value);
         player_set_color(tia, &tia->player0, value);
         tia->shadow_registers[address] = value;
         break;

      case COLUP1:
         value &= 0xFE;
         playfield_set_color_p1(tia, &tia->playfield, value);
         missile_set_color(tia, &tia->missile1, value);
         player_set_color(tia, &tia->player1, value);
         tia->shadow_registers[address] = value;
         break;

      case CTRLPF:
         tia_flush_line_cache(tia);
         tia->priority = (value & 0x04) ? TIA_PRIORITY_PFP :
                         (value & 0x02) ? TIA_PRIORITY_SCORE : TIA_PRIORITY_NORMAL;
         playfield_ctrlpf(tia, &tia->playfield, value);
         ball_ctrlpf(tia, &tia->ball, value);
         tia->shadow_registers[address] = value;
         break;

      case COLUPF:
         tia_flush_line_cache(tia);
         value &= 0xFE;
         if (tia->pf_color_delay)
            delay_queue_push(&tia->delay_queue, COLUPF, value, 1);
         else
         {
            playfield_set_color(tia, &tia->playfield, value);
            ball_set_color(tia, &tia->ball, value);
            tia->shadow_registers[address] = value;
         }
         break;

      case PF0:
      case PF1:
      case PF2:
         delay_queue_push(&tia->delay_queue, (uint8_t)address, value, tia->pf_bits_delay);
         break;

      case ENAM0:
      case ENAM1:
         delay_queue_push(&tia->delay_queue, (uint8_t)address, value, DELAY_ENAM);
         break;

      case RESM0:
         tia_flush_line_cache(tia);
         missile_resm(&tia->missile0, resx_counter(tia), tia->hstate == TIA_HSTATE_BLANK);
         tia->shadow_registers[address] = value;
         break;

      case RESM1:
         tia_flush_line_cache(tia);
         missile_resm(&tia->missile1, resx_counter(tia), tia->hstate == TIA_HSTATE_BLANK);
         tia->shadow_registers[address] = value;
         break;

      case RESMP0:
         missile_resmp(tia, &tia->missile0, value, &tia->player0);
         tia->shadow_registers[address] = value;
         break;

      case RESMP1:
         missile_resmp(tia, &tia->missile1, value, &tia->player1);
         tia->shadow_registers[address] = value;
         break;

      case NUSIZ0:
         tia_flush_line_cache(tia);
         missile_nusiz(&tia->missile0, value);
         player_nusiz(&tia->player0, value, tia->hstate == TIA_HSTATE_BLANK);
         tia->shadow_registers[address] = value;
         break;

      case NUSIZ1:
         tia_flush_line_cache(tia);
         missile_nusiz(&tia->missile1, value);
         player_nusiz(&tia->player1, value, tia->hstate == TIA_HSTATE_BLANK);
         tia->shadow_registers[address] = value;
         break;

      case HMM0:
      case HMM1:
         delay_queue_push(&tia->delay_queue, (uint8_t)address, value, DELAY_HMM);
         break;

      case HMCLR:
         delay_queue_push(&tia->delay_queue, HMCLR, value, DELAY_HMCLR);
         break;

      case GRP0:
         delay_queue_push(&tia->delay_queue, GRP0, value, DELAY_GRP);
         delay_queue_push(&tia->delay_queue, TIA_SHUFFLE_P1, 0, tia->pl_swap_delay);
         break;

      case GRP1:
         delay_queue_push(&tia->delay_queue, GRP1, value, DELAY_GRP);
         delay_queue_push(&tia->delay_queue, TIA_SHUFFLE_P0, 0, tia->pl_swap_delay);
         delay_queue_push(&tia->delay_queue, TIA_SHUFFLE_BL, 0, DELAY_SHUFFLE_BALL);
         break;

      case RESP0:
         tia_flush_line_cache(tia);
         player_resp(&tia->player0, resx_counter(tia));
         tia->shadow_registers[address] = value;
         break;

      case RESP1:
         tia_flush_line_cache(tia);
         player_resp(&tia->player1, resx_counter(tia));
         tia->shadow_registers[address] = value;
         break;

      case REFP0:
      case REFP1:
         delay_queue_push(&tia->delay_queue, (uint8_t)address, value, DELAY_REFP);
         break;

      case VDELP0:
         player_vdelp(tia, &tia->player0, value);
         tia->shadow_registers[address] = value;
         break;

      case VDELP1:
         player_vdelp(tia, &tia->player1, value);
         tia->shadow_registers[address] = value;
         break;

      case HMP0:
      case HMP1:
         delay_queue_push(&tia->delay_queue, (uint8_t)address, value, DELAY_HMP);
         break;

      case ENABL:
         delay_queue_push(&tia->delay_queue, ENABL, value, DELAY_ENABL);
         break;

      case RESBL:
         tia_flush_line_cache(tia);
         ball_resbl(&tia->ball, resx_counter(tia));
         tia->shadow_registers[address] = value;
         break;

      case VDELBL:
         ball_vdelbl(tia, &tia->ball, value);
         tia->shadow_registers[address] = value;
         break;

      case HMBL:
         delay_queue_push(&tia->delay_queue, HMBL, value, DELAY_HMBL);
         break;

      case CXCLR:
         tia_flush_line_cache(tia);
         tia->collision_mask = 0;
         tia->shadow_registers[address] = value;
         break;

      default:
         break;
   }
}

/* ---------------------------------------------------------------------- */
/* States                                                                 */
/* ---------------------------------------------------------------------- */

/* When the program has switched the paddle ports; a QuadTari needs that. The first byte
   isn't 0, which is all that an older state has here. */
void tia_save_ports(const tia_t *tia, serializer_t *out)
{
   serializer_put_byte(out, tia->are_ports_dumped ? 2 : 1);
   serializer_put_long(out, tia->dump_ports_cycles);
}

void tia_load_ports(tia_t *tia, serializer_t *in)
{
   const uint8_t dumped = serializer_get_byte(in);
   const uint64_t since = serializer_get_long(in);

   if (dumped)
   {
      tia->are_ports_dumped  = dumped == 2;
      tia->dump_ports_cycles = since <= tia->system->cycles ? since : 0;
   }
}

bool tia_save(tia_t *tia, serializer_t *out)
{
   unsigned i;

   if (!delay_queue_save(&tia->delay_queue, out))
      return false;
   if (!frame_manager_save(tia->frame_manager, out))
      return false;

   background_save(&tia->background, out);
   playfield_save(&tia->playfield, out);
   missile_save(&tia->missile0, out);
   missile_save(&tia->missile1, out);
   player_save(&tia->player0, out);
   player_save(&tia->player1, out);
   ball_save(&tia->ball, out);
   tia_audio_catch_up(&tia->audio);
   if (!tia_audio_save(&tia->audio, out))
      return false;

   for (i = 0; i < 4; ++i)
      if (!analog_readout_save(&tia->analog_readouts[i], out))
         return false;

   serializer_put_bool(out, tia->input0.mode_latched);
   serializer_put_byte(out, tia->input0.latched_value);
   serializer_put_bool(out, tia->input1.mode_latched);
   serializer_put_byte(out, tia->input1.latched_value);

   serializer_put_int(out, tia->hstate);

   serializer_put_int(out, tia->hctr);
   serializer_put_int(out, tia->hctr_delta);
   serializer_put_int(out, tia->x_at_rendering_start);

   serializer_put_bool(out, tia->collision_update_required);
   serializer_put_bool(out, tia->collision_update_scheduled);
   serializer_put_int(out, tia->collision_mask);

   serializer_put_int(out, tia->movement_clock);
   serializer_put_bool(out, tia->movement_in_progress);
   serializer_put_bool(out, tia->extended_hblank);

   serializer_put_int(out, tia->lines_since_change);

   serializer_put_int(out, tia->priority);

   serializer_put_byte(out, tia->sub_clock);
   serializer_put_long(out, tia->last_cycle);

   serializer_put_byte(out, tia->sprite_enabled_bits);
   serializer_put_byte(out, tia->collisions_enabled_bits);

   serializer_put_byte(out, tia->color_hblank);

   serializer_put_long(out, tia->timestamp);

   serializer_put_byte_array(out, tia->shadow_registers, sizeof(tia->shadow_registers));

   serializer_put_int(out, tia->frame_buffer_scanlines);
   serializer_put_int(out, tia->front_buffer_scanlines);

   serializer_put_byte(out, tia->pf_bits_delay);
   serializer_put_byte(out, tia->pf_color_delay);
   serializer_put_byte(out, tia->bk_color_delay);
   serializer_put_byte(out, tia->pl_swap_delay);

   return serializer_ok(out);
}

bool tia_load(tia_t *tia, serializer_t *in)
{
   unsigned i;

   if (!delay_queue_load(&tia->delay_queue, in))
      return false;
   if (!frame_manager_load(tia->frame_manager, in))
      return false;

   background_load(tia, &tia->background, in);
   playfield_load(tia, &tia->playfield, in);
   missile_load(tia, &tia->missile0, in);
   missile_load(tia, &tia->missile1, in);
   player_load(tia, &tia->player0, in);
   player_load(tia, &tia->player1, in);
   ball_load(tia, &tia->ball, in);
   if (!serializer_ok(in))
      return false;
   if (!tia_audio_load(&tia->audio, in))
      return false;

   for (i = 0; i < 4; ++i)
      if (!analog_readout_load(&tia->analog_readouts[i], in))
         return false;

   tia->input0.mode_latched  = serializer_get_bool(in);
   tia->input0.latched_value = serializer_get_byte(in);
   tia->input1.mode_latched  = serializer_get_bool(in);
   tia->input1.latched_value = serializer_get_byte(in);

   tia->hstate = serializer_get_int(in) == TIA_HSTATE_FRAME ? TIA_HSTATE_FRAME
                                                           : TIA_HSTATE_BLANK;

   tia->hctr                 = (uint8_t)(serializer_get_int(in) % TIA_H_CLOCKS);
   tia->hctr_delta           = (int32_t)serializer_get_int(in);
   tia->x_at_rendering_start = (uint8_t)serializer_get_int(in);

   tia->collision_update_required  = serializer_get_bool(in);
   tia->collision_update_scheduled = serializer_get_bool(in);
   tia->collision_mask             = serializer_get_int(in);

   tia->movement_clock       = serializer_get_int(in);
   tia->movement_in_progress = serializer_get_bool(in);
   tia->extended_hblank      = serializer_get_bool(in);

   tia->lines_since_change = serializer_get_int(in);

   tia->priority = (uint8_t)serializer_get_int(in);
   if (tia->priority > TIA_PRIORITY_NORMAL)
      tia->priority = TIA_PRIORITY_NORMAL;

   tia->sub_clock  = serializer_get_byte(in);
   tia->last_cycle = serializer_get_long(in);
   /* It is never behind for longer than a line, and never ahead */
   if (tia->system->cycles - tia->last_cycle > 2 * TIA_H_CYCLES)
      tia->last_cycle = tia->system->cycles;

   tia->sprite_enabled_bits     = serializer_get_byte(in);
   tia->collisions_enabled_bits = serializer_get_byte(in);

   tia->color_hblank = serializer_get_byte(in);

   tia->timestamp = serializer_get_long(in);

   serializer_get_byte_array(in, tia->shadow_registers, sizeof(tia->shadow_registers));
   /* Long ago, unless tia_load_ports() knows better */
   tia->are_ports_dumped  = (tia->shadow_registers[VBLANK] & 0x80) != 0;
   tia->dump_ports_cycles = 0;

   tia->frame_buffer_scanlines = serializer_get_int(in);
   tia->front_buffer_scanlines = serializer_get_int(in);
   if (tia->frame_buffer_scanlines > TIA_FRAME_BUFFER_HEIGHT)
      tia->frame_buffer_scanlines = TIA_FRAME_BUFFER_HEIGHT;
   if (tia->front_buffer_scanlines > TIA_FRAME_BUFFER_HEIGHT)
      tia->front_buffer_scanlines = TIA_FRAME_BUFFER_HEIGHT;

   tia->pf_bits_delay  = serializer_get_byte(in);
   tia->pf_color_delay = serializer_get_byte(in);
   tia->bk_color_delay = serializer_get_byte(in);
   tia->pl_swap_delay  = serializer_get_byte(in);

   /* The settings of this machine win over those of the state. */
   tia_apply_settings(tia);

   return serializer_ok(in);
}
