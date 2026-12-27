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

#include <math.h>
#include <string.h>

#include "frame_manager.h"

/* Display: where in the frame we are */
enum
{
   STATE_WAIT_FOR_VSYNC_START = 0,
   STATE_WAIT_FOR_VSYNC_END,
   STATE_WAIT_FOR_FRAME_START,
   STATE_FRAME
};

/* Display */
#define VBLANK_NTSC        37
#define VBLANK_PAL         45
#define FRAME_SIZE_NTSC    262
#define FRAME_SIZE_PAL     312
#define MAX_LINES_VSYNC    50
#define YSTART_NTSC        23
#define YSTART_PAL         32

/* Detector: number of scanlines to wait for vsync to start and stop
 * (exceeding ideal frame height) */
#define WAIT_FOR_VSYNC     100

/* Jitter: varying scanlines */
#define MIN_SCANLINE_DELTA  1
#define MAX_SCANLINE_DELTA  5
/* varying VSYNC timing */
#define MIN_VSYNC_CYCLES    (76 * 3 / 4)
#define MAX_VSYNC_CYCLES    (76 * 3)
#define MIN_VSYNC_DELTA_1   1
#define MAX_VSYNC_DELTA_1   (76 / 3)
/* threshold for jitter */
#define MIN_UNSTABLE_FRAMES 1
#define MAX_UNSTABLE_FRAMES 10
/* resulting jitter */
#define MIN_JITTER_LINES    1
#define MAX_JITTER_LINES    200
#define MIN_VSYNC_LINES     1
#define MAX_VSYNC_LINES     5

/* To the nearest integer, halfway cases away from zero */
static int32_t round_to_int(double value)
{
   return (int32_t)(value < 0 ? ceil(value - 0.5) : floor(value + 0.5));
}

/* Jitter emulation */

static void jitter_reset(frame_manager_t *fm)
{
   fm->jitter_last_frame_scanlines    = 0;
   fm->jitter_last_frame_vsync_cycles = 0;
   fm->jitter_unstable_count          = 0;
   fm->jitter                         = 0;
}

void frame_manager_set_jitter_sensitivity(frame_manager_t *fm, int32_t sensitivity)
{
   float factor;

   if (fm->kind != FRAME_MANAGER_DISPLAY)
      return;

   if (sensitivity < JITTER_MIN_SENSITIVITY)
      sensitivity = JITTER_MIN_SENSITIVITY;
   else if (sensitivity > JITTER_MAX_SENSITIVITY)
      sensitivity = JITTER_MAX_SENSITIVITY;

   /* Loading a state applies the settings again, which must not undo it */
   if (sensitivity == fm->jitter_sensitivity)
      return;

   jitter_reset(fm);
   fm->jitter_sensitivity = sensitivity;

   factor = (float)pow((float)(sensitivity - JITTER_MIN_SENSITIVITY)
         / (JITTER_MAX_SENSITIVITY - JITTER_MIN_SENSITIVITY), 1.5);

   fm->jitter_scanline_delta  = round_to_int(MAX_SCANLINE_DELTA
         - (MAX_SCANLINE_DELTA - MIN_SCANLINE_DELTA) * factor);
   fm->jitter_vsync_cycles    = round_to_int(MIN_VSYNC_CYCLES
         + (MAX_VSYNC_CYCLES - MIN_VSYNC_CYCLES) * factor);
   fm->jitter_vsync_delta     = round_to_int(MAX_VSYNC_DELTA_1
         - (MAX_VSYNC_DELTA_1 - MIN_VSYNC_DELTA_1) * factor);
   fm->jitter_unstable_frames = round_to_int(MAX_UNSTABLE_FRAMES
         - (MAX_UNSTABLE_FRAMES - MIN_UNSTABLE_FRAMES) * factor);
   fm->jitter_lines           = round_to_int(MIN_JITTER_LINES
         + (MAX_JITTER_LINES - MIN_JITTER_LINES) * factor);
   fm->jitter_vsync_lines     = round_to_int(MIN_VSYNC_LINES
         + (MAX_VSYNC_LINES - MIN_VSYNC_LINES) * factor);
}

static void jitter_frame_complete(frame_manager_t *fm, int32_t scanline_count,
      int32_t vsync_cycles)
{
   /* Check if current frame size is stable compared to previous frame */
   bool scanlines_stable     = scanline_count == fm->jitter_last_frame_scanlines;
   bool vsync_cycles_stable  = vsync_cycles >= fm->jitter_vsync_cycles;
   int32_t vsync_difference  = vsync_cycles - fm->jitter_last_frame_vsync_cycles;
   bool vsync_lines_stable   =
      (vsync_difference < 0 ? -vsync_difference : vsync_difference) < fm->jitter_vsync_delta;
   int32_t off_spec          = vsync_cycles - 76 * 3;

   /* 3 cycles tolerance */
   fm->jitter_vsync_correct = (off_spec < 0 ? -off_spec : off_spec) <= 3;

   if (!scanlines_stable || !vsync_cycles_stable || !vsync_lines_stable)
   {
      if (++fm->jitter_unstable_count >= fm->jitter_unstable_frames)
      {
         if (!scanlines_stable)
         {
            int32_t scanline_difference = scanline_count - fm->jitter_last_frame_scanlines;
            int32_t magnitude           = scanline_difference < 0
               ? -scanline_difference : scanline_difference;

            if (magnitude >= fm->jitter_scanline_delta
                  && (fm->jitter < 0 ? -fm->jitter : fm->jitter)
                     < (int32_t)(rng_next(&fm->jitter_random) % fm->jitter_lines))
            {
               /* Repeated invalid frames cause randomly repeated jitter */
               int32_t jitter = scanline_difference < fm->jitter_lines
                  ? scanline_difference : fm->jitter_lines;
               fm->jitter = jitter > -fm->jitter_y_start ? jitter : -fm->jitter_y_start;
            }
         }
         if (!vsync_cycles_stable)
         {
            /* If VSYNC length is too low, the frame rolls permanently down,
             * speed depending on missing cycles */
            int32_t jitter = round_to_int((float)(scanline_count
                     * (1 - (float)vsync_cycles / fm->jitter_vsync_cycles)));

            if (jitter > fm->jitter_lines)
               jitter = fm->jitter_lines;
            /* Roll at least one scanline */
            if (jitter < fm->jitter_recovery + 1)
               jitter = fm->jitter_recovery + 1;

            fm->jitter -= jitter;
            /* Limit jitter to -ystart..262 - ystart */
            if (fm->jitter < -fm->jitter_y_start)
               fm->jitter += 262;
         }
         if (!vsync_lines_stable)
            fm->jitter += vsync_cycles > fm->jitter_last_frame_vsync_cycles
               ? fm->jitter_vsync_lines : -fm->jitter_vsync_lines;

         if (fm->jitter < -fm->jitter_y_start)
            fm->jitter = -fm->jitter_y_start;
      }
   }
   else
   {
      fm->jitter_unstable_count = 0;

      /* Only recover during stable frames */
      if (fm->jitter > 0)
      {
         fm->jitter -= fm->jitter_recovery;
         if (fm->jitter < 0)
            fm->jitter = 0;
      }
      else if (fm->jitter < 0)
      {
         fm->jitter += fm->jitter_recovery;
         if (fm->jitter > 0)
            fm->jitter = 0;
      }
   }

   fm->jitter_last_frame_scanlines    = scanline_count;
   fm->jitter_last_frame_vsync_cycles = vsync_cycles;
}

/* The frame lifecycle */

static void notify_frame_complete(frame_manager_t *fm)
{
   fm->previous_frame_final_lines = fm->current_frame_final_lines;
   fm->current_frame_final_lines  = fm->current_frame_total_lines;
   fm->current_frame_total_lines  = 0;
   ++fm->total_frames;

   if (fm->on_frame_complete)
      fm->on_frame_complete(fm->callback_data);
}

static void notify_frame_start(frame_manager_t *fm)
{
   if (fm->on_frame_start)
      fm->on_frame_start(fm->callback_data);
}

/* Display */

static void display_recalculate_metrics(frame_manager_t *fm)
{
   int32_t ystart_base;
   int32_t base_height;
   int32_t value;

   if (fm->layout == FRAME_LAYOUT_PAL)
   {
      fm->vblank_lines = VBLANK_PAL;
      fm->frame_lines  = FRAME_SIZE_PAL;
      ystart_base      = YSTART_PAL;
      base_height      = FRAME_MANAGER_BASE_HEIGHT_PAL;
   }
   else
   {
      fm->vblank_lines = VBLANK_NTSC;
      fm->frame_lines  = FRAME_SIZE_NTSC;
      ystart_base      = YSTART_NTSC;
      base_height      = FRAME_MANAGER_BASE_HEIGHT_NTSC;
   }

   fm->height = (uint32_t)round_to_int(
         (float)base_height * (1.F - fm->vsize_adjust / 100.F));
   if (fm->height > fm->frame_lines)
      fm->height = fm->frame_lines;

   /* A negative start wraps around, and ends up at the last line */
   fm->y_start = (uint32_t)(ystart_base + (base_height - (int32_t)fm->height) / 2
         - fm->vcenter);
   if (fm->y_start > fm->frame_lines)
      fm->y_start = fm->frame_lines;

   /* TODO: why "- 1" here: ??? */
   value = ystart_base + (base_height - (int32_t)fm->height) / 2 - 1;
   fm->max_vcenter = value < 0 ? 0
      : value > FRAME_MANAGER_MAX_VCENTER ? FRAME_MANAGER_MAX_VCENTER : value;

   fm->jitter_y_start = (int32_t)fm->y_start;
}

static void display_set_state(frame_manager_t *fm, uint32_t state)
{
   if (fm->state == state)
      return;

   fm->state         = state;
   fm->line_in_state = 0;

   switch (state)
   {
      case STATE_WAIT_FOR_FRAME_START:
         notify_frame_complete(fm);

         if (fm->total_frames > FRAME_MANAGER_INITIAL_GARBAGE_FRAMES)
            jitter_frame_complete(fm, (int32_t)fm->current_frame_final_lines,
                  (int32_t)(fm->vsync_end - fm->vsync_start));

         notify_frame_start(fm);

         fm->vsync_lines = 0;
         break;

      case STATE_FRAME:
         fm->vsync_lines = 0;
         fm->y           = 0;
         break;

      default:
         break;
   }

   fm->is_rendering = fm->state == STATE_FRAME;
}

static void display_next_line(frame_manager_t *fm)
{
   uint32_t previous_state = fm->state;

   ++fm->line_in_state;

   switch (fm->state)
   {
      case STATE_WAIT_FOR_VSYNC_START:
         if ((fm->current_frame_total_lines > fm->frame_lines - 3) || fm->total_frames == 0)
            ++fm->vsync_lines;

         if (fm->vsync_lines > MAX_LINES_VSYNC)
            display_set_state(fm, STATE_WAIT_FOR_FRAME_START);
         break;

      case STATE_WAIT_FOR_VSYNC_END:
         if (++fm->vsync_lines > MAX_LINES_VSYNC)
            display_set_state(fm, STATE_WAIT_FOR_FRAME_START);
         break;

      case STATE_WAIT_FOR_FRAME_START:
         {
            int32_t jitter = (fm->jitter_enabled
                  && fm->total_frames > FRAME_MANAGER_INITIAL_GARBAGE_FRAMES)
               ? fm->jitter : 0;

            /* A negative sum compares as a large number, as it always has */
            if (fm->line_in_state >= (fm->y_start + (uint32_t)jitter))
               display_set_state(fm, STATE_FRAME);
         }
         break;

      case STATE_FRAME:
         if (fm->line_in_state >= fm->height)
         {
            fm->last_y = fm->y_start + fm->y;  /* Last line drawn in this frame */
            display_set_state(fm, STATE_WAIT_FOR_VSYNC_START);
         }
         break;

      default:
         break;
   }

   if (fm->state == STATE_FRAME && previous_state == STATE_FRAME)
      ++fm->y;
}

/* Detector */

static void detector_set_state(frame_manager_t *fm, uint32_t state)
{
   if (fm->state == state)
      return;

   fm->state       = state;
   fm->vsync_lines = 0;

   if (state == STATE_WAIT_FOR_VSYNC_START)
   {
      /* Guess the frame layout from the scanline count of the frame */
      notify_frame_complete(fm);

      if (fm->total_frames > FRAME_MANAGER_INITIAL_GARBAGE_FRAMES)
      {
         /* How close a frame is to PAL and NTSC based on scanlines. An odd
          * scanline count results into a penalty of 0.5 for PAL (a guessed
          * value). The result is between 0.0 (<=262 scanlines) and 1.0
          * (>=312) and added to PAL and (inverted) NTSC sums. */
         double pal_frame = ((fm->current_frame_final_lines % 2) ? 0.5 : 1.0)
            * ((double)fm->current_frame_final_lines - FRAME_SIZE_NTSC)
            / (double)(FRAME_SIZE_PAL - FRAME_SIZE_NTSC);

         if (pal_frame < 0.0)
            pal_frame = 0.0;
         else if (pal_frame > 1.0)
            pal_frame = 1.0;

         fm->pal_frame_sum  += pal_frame;
         fm->ntsc_frame_sum += 1.0 - pal_frame;
      }

      notify_frame_start(fm);
   }
}

static void detector_next_line(frame_manager_t *fm)
{
   uint32_t frame_lines = fm->layout == FRAME_LAYOUT_NTSC ? FRAME_SIZE_NTSC : FRAME_SIZE_PAL;

   if (fm->state == STATE_WAIT_FOR_VSYNC_START)
   {
      /* We start counting the number of "lines spent while waiting for vsync
       * start" from the "ideal" frame size (corrected by the three scanlines
       * spent in vsync). */
      if (fm->current_frame_total_lines > frame_lines - 3 || fm->total_frames == 0)
         ++fm->vsync_lines;

      if (fm->vsync_lines > WAIT_FOR_VSYNC)
         detector_set_state(fm, STATE_WAIT_FOR_VSYNC_END);
   }
   else if (++fm->vsync_lines > WAIT_FOR_VSYNC)
      detector_set_state(fm, STATE_WAIT_FOR_VSYNC_START);
}

enum frame_layout frame_manager_detected_layout(const frame_manager_t *fm,
      bool detect_pal60, bool detect_ntsc50)
{
   /* Multiply each hue's count with its NTSC and PAL stats and aggregate
    * results. If NTSC/PAL results differ significantly, overrule frame result.
    * Black = 0x00 is ignored! */
   static const double ntsc_color_factor[FRAME_MANAGER_NUM_HUES] = {
      0.00000, 0.05683, 0.06220, 0.05505, 0.06162, 0.02874, 0.03532, 0.03716,
      0.15568, 0.06471, 0.02886, 0.03224, 0.06903, 0.11478, 0.02632, 0.01675
   };
   static const double pal_color_factor[FRAME_MANAGER_NUM_HUES] = {
      0.00000, 0.00450, 0.09962, 0.07603, 0.06978, 0.13023, 0.09638, 0.02268,
      0.02871, 0.04700, 0.02950, 0.11974, 0.03474, 0.08025, 0.00642, 0.00167
   };
   /* Calculation weights and params (optimum based on sampled ROMs,
    * optimized for PAL-60) */
   static const double power_factor    = 0.17; /* Level the color counts (large values become less relevant) */
   static const double overrule_factor = 2.0;  /* Minimum sum difference which triggers a layout change */
   enum
   {
      SUM_DIV   = 20,  /* Skip too small counts (could be removed) */
      MIN_VALID = 3    /* Minimum number of different hues with significant counts */
   };
   double hue_sum[FRAME_MANAGER_NUM_HUES];
   double ntsc_col_sum  = 0;
   double pal_col_sum   = 0;
   double total_hue_sum = 0;
   uint32_t valid_hues  = 0;
   int hue, lum;

   /* Init the layout based on scanline analysis. */
   enum frame_layout layout = fm->pal_frame_sum > fm->ntsc_frame_sum
      ? FRAME_LAYOUT_PAL : FRAME_LAYOUT_NTSC;

   if (!detect_pal60 && !detect_ntsc50)
      return layout;

   /* Aggregate hues */
   for (hue = 0; hue < FRAME_MANAGER_NUM_HUES; ++hue)
   {
      hue_sum[hue] = 0;
      for (lum = 0; lum < FRAME_MANAGER_NUM_LUMS; ++lum)
         if (hue || lum) /* skip 0x00 */
            hue_sum[hue] += fm->color_count[hue * FRAME_MANAGER_NUM_LUMS + lum];
      hue_sum[hue]   = pow(hue_sum[hue], power_factor);
      total_hue_sum += hue_sum[hue];
   }
   /* Calculate hue sums */
   for (hue = 0; hue < FRAME_MANAGER_NUM_HUES; ++hue)
   {
      if (hue_sum[hue] > total_hue_sum / SUM_DIV)
         valid_hues++;
      ntsc_col_sum += hue_sum[hue] * ntsc_color_factor[hue];
      pal_col_sum  += hue_sum[hue] * pal_color_factor[hue];
   }

   /* Correct the layout if there are enough valid hues and a significant
    * color sum difference. The required difference depends on the
    * significance of the scanline analyis. */
   if (valid_hues >= MIN_VALID)
   {
      /* Use frame analysis results to scale color overrule factor from
       * 1.0 .. overrule_factor */
      double larger = fm->ntsc_frame_sum > fm->pal_frame_sum
         ? fm->ntsc_frame_sum : fm->pal_frame_sum;
      double factor = 1.0 + (overrule_factor - 1.0) * 2
         * (larger / (fm->ntsc_frame_sum + fm->pal_frame_sum) - 0.5);

      if (detect_pal60 && layout == FRAME_LAYOUT_NTSC && ntsc_col_sum * factor < pal_col_sum)
         layout = FRAME_LAYOUT_PAL60;
      /* Note: Three false positives (Adventure, Berzerk, Canyon Bomber) for
       * NTSC-50 after optimizing for PAL-60 */
      else if (detect_ntsc50 && layout == FRAME_LAYOUT_PAL && pal_col_sum * factor < ntsc_col_sum)
         layout = FRAME_LAYOUT_NTSC50;
   }
   return layout;
}

/* Both */

void frame_manager_init(frame_manager_t *fm, enum frame_manager_kind kind)
{
   memset(fm, 0, sizeof(*fm));
   fm->kind                   = (uint8_t)kind;
   fm->layout                 = FRAME_LAYOUT_NTSC;
   fm->jitter_sensitivity     = JITTER_MIN_SENSITIVITY;
   fm->jitter_scanline_delta  = MAX_SCANLINE_DELTA;
   fm->jitter_vsync_cycles    = MIN_VSYNC_CYCLES;
   fm->jitter_vsync_delta     = MAX_VSYNC_DELTA_1;
   fm->jitter_unstable_frames = MAX_UNSTABLE_FRAMES;
   fm->jitter_lines           = MIN_JITTER_LINES;
   fm->jitter_vsync_lines     = MIN_VSYNC_LINES;
   fm->jitter_vsync_correct   = true;

   frame_manager_reset(fm);
   if (kind == FRAME_MANAGER_DISPLAY)
      display_recalculate_metrics(fm);
}

void frame_manager_reset(frame_manager_t *fm)
{
   fm->is_rendering               = false;
   fm->vsync                      = false;
   fm->vblank                     = false;
   fm->current_frame_total_lines  = 0;
   fm->current_frame_final_lines  = 0;
   fm->previous_frame_final_lines = 0;
   fm->total_frames               = 0;
   fm->state                      = STATE_WAIT_FOR_VSYNC_START;
   fm->vsync_lines                = 0;

   if (fm->kind == FRAME_MANAGER_DISPLAY)
   {
      fm->line_in_state = 0;
      fm->y             = 0;
      jitter_reset(fm);
   }
   else
   {
      fm->ntsc_frame_sum = 0;
      fm->pal_frame_sum  = 0;
      memset(fm->color_count, 0, sizeof(fm->color_count));
      fm->is_rendering   = true;
   }
}

void frame_manager_next_line(frame_manager_t *fm)
{
   ++fm->current_frame_total_lines;

   if (fm->kind == FRAME_MANAGER_DISPLAY)
      display_next_line(fm);
   else
      detector_next_line(fm);
}

void frame_manager_set_vblank(frame_manager_t *fm, bool vblank)
{
   fm->vblank = vblank;
}

void frame_manager_set_vsync(frame_manager_t *fm, bool vsync, uint64_t cycles)
{
   if (vsync == fm->vsync)
      return;

   fm->vsync = vsync;

   if (fm->kind == FRAME_MANAGER_DETECTOR)
      detector_set_state(fm, vsync ? STATE_WAIT_FOR_VSYNC_END : STATE_WAIT_FOR_VSYNC_START);
   else if (fm->state == STATE_WAIT_FOR_VSYNC_END)
   {
      fm->vsync_end = cycles;
      display_set_state(fm, STATE_WAIT_FOR_FRAME_START);
   }
   else
   {
      fm->vsync_start = cycles;
      display_set_state(fm, STATE_WAIT_FOR_VSYNC_END);
   }
}

void frame_manager_set_layout(frame_manager_t *fm, enum frame_layout layout)
{
   if (fm->kind != FRAME_MANAGER_DISPLAY || (uint32_t)layout == fm->layout)
      return;

   fm->layout = (uint32_t)layout;
   display_recalculate_metrics(fm);
}

void frame_manager_set_vcenter(frame_manager_t *fm, int32_t vcenter)
{
   if (fm->kind != FRAME_MANAGER_DISPLAY || vcenter < FRAME_MANAGER_MIN_VCENTER
         || vcenter > FRAME_MANAGER_MAX_VCENTER)
      return;

   fm->vcenter = vcenter;
   display_recalculate_metrics(fm);
}

void frame_manager_set_vsize_adjust(frame_manager_t *fm, int32_t adjust)
{
   if (fm->kind != FRAME_MANAGER_DISPLAY)
      return;

   fm->vsize_adjust = adjust;
   display_recalculate_metrics(fm);
}

bool frame_manager_save(const frame_manager_t *fm, serializer_t *out)
{
   if (fm->kind != FRAME_MANAGER_DISPLAY)
      return false;

   serializer_put_bool(out, fm->is_rendering);
   serializer_put_bool(out, fm->vsync);
   serializer_put_bool(out, fm->vblank);
   serializer_put_int(out, fm->current_frame_total_lines);
   serializer_put_int(out, fm->current_frame_final_lines);
   serializer_put_int(out, fm->previous_frame_final_lines);
   serializer_put_int(out, fm->total_frames);
   serializer_put_int(out, fm->layout);

   serializer_put_int(out, (uint32_t)fm->jitter_sensitivity);
   serializer_put_int(out, (uint32_t)fm->jitter_recovery);
   serializer_put_int(out, (uint32_t)fm->jitter_y_start);
   serializer_put_int(out, (uint32_t)fm->jitter_last_frame_scanlines);
   serializer_put_int(out, (uint32_t)fm->jitter_last_frame_vsync_cycles);
   serializer_put_int(out, (uint32_t)fm->jitter_unstable_count);
   serializer_put_int(out, (uint32_t)fm->jitter);

   serializer_put_int(out, fm->state);
   serializer_put_int(out, fm->line_in_state);
   serializer_put_int(out, fm->vsync_lines);
   serializer_put_int(out, fm->y);
   serializer_put_int(out, fm->last_y);

   serializer_put_int(out, fm->vblank_lines);
   serializer_put_int(out, fm->frame_lines);
   serializer_put_int(out, fm->height);
   serializer_put_int(out, fm->y_start);
   serializer_put_int(out, (uint32_t)fm->vcenter);
   serializer_put_int(out, (uint32_t)fm->max_vcenter);
   serializer_put_int(out, (uint32_t)fm->vsize_adjust);

   serializer_put_bool(out, fm->jitter_enabled);

   return serializer_ok(out);
}

/* A number that some more can be added to */
static int32_t load_small(serializer_t *in)
{
   const int32_t value = (int32_t)serializer_get_int(in);

   return value > 0x1fffffff ? 0x1fffffff : value < -0x1fffffff ? -0x1fffffff : value;
}

bool frame_manager_load(frame_manager_t *fm, serializer_t *in)
{
   if (fm->kind != FRAME_MANAGER_DISPLAY)
      return false;

   fm->is_rendering               = serializer_get_bool(in);
   fm->vsync                      = serializer_get_bool(in);
   fm->vblank                     = serializer_get_bool(in);
   fm->current_frame_total_lines  = serializer_get_int(in);
   fm->current_frame_final_lines  = serializer_get_int(in);
   fm->previous_frame_final_lines = serializer_get_int(in);
   fm->total_frames               = serializer_get_int(in);
   fm->layout                     = serializer_get_int(in);

   fm->jitter_sensitivity             = load_small(in);
   fm->jitter_recovery                = load_small(in);
   fm->jitter_y_start                 = load_small(in);
   fm->jitter_last_frame_scanlines    = load_small(in);
   fm->jitter_last_frame_vsync_cycles = load_small(in);
   fm->jitter_unstable_count          = load_small(in);
   fm->jitter                         = load_small(in);

   fm->state         = serializer_get_int(in);
   fm->line_in_state = serializer_get_int(in);
   fm->vsync_lines   = serializer_get_int(in);
   fm->y             = serializer_get_int(in);
   fm->last_y        = serializer_get_int(in);

   fm->vblank_lines = serializer_get_int(in);
   fm->frame_lines  = serializer_get_int(in);
   fm->height       = serializer_get_int(in);
   fm->y_start      = serializer_get_int(in);
   fm->vcenter      = (int32_t)serializer_get_int(in);
   fm->max_vcenter  = (int32_t)serializer_get_int(in);
   fm->vsize_adjust = (int32_t)serializer_get_int(in);

   fm->jitter_enabled = serializer_get_bool(in);

   /* Lines of a damaged state could be outside of the picture */
   if (fm->layout != FRAME_LAYOUT_PAL)
      fm->layout = FRAME_LAYOUT_NTSC;
   if (fm->state > STATE_FRAME)
      fm->state = STATE_WAIT_FOR_VSYNC_START;
   if (fm->frame_lines > FRAME_SIZE_PAL)
      fm->frame_lines = FRAME_SIZE_PAL;
   if (fm->height > fm->frame_lines)
      fm->height = fm->frame_lines;
   if (fm->y > fm->height)
      fm->y = fm->height;
   fm->is_rendering = fm->state == STATE_FRAME;
   if (fm->is_rendering && fm->y > fm->line_in_state)
      fm->y = fm->line_in_state;
   if (fm->is_rendering && fm->y && fm->y >= fm->height)
      fm->y = fm->height ? fm->height - 1 : 0;

   return serializer_ok(in);
}

void frame_manager_save_vsync(const frame_manager_t *fm, serializer_t *out)
{
   if (fm->kind != FRAME_MANAGER_DISPLAY)
      return;

   serializer_put_long(out, fm->vsync_start);
   serializer_put_long(out, fm->vsync_end);
}

void frame_manager_load_vsync(frame_manager_t *fm, serializer_t *in)
{
   if (fm->kind != FRAME_MANAGER_DISPLAY)
      return;

   fm->vsync_start = serializer_get_long(in);
   fm->vsync_end   = serializer_get_long(in);
}
