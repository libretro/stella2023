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

#ifndef TIA_FRAME_MANAGER_H
#define TIA_FRAME_MANAGER_H

#include <stdint.h>

#include <boolean.h>
#include <retro_common_api.h>

#include "rng.h"
#include "serializer.h"

RETRO_BEGIN_DECLS

enum frame_layout
{
   FRAME_LAYOUT_NTSC = 0, /* NTSC timings (~60Hz, ~262 scanlines, etc) */
   FRAME_LAYOUT_PAL,      /* PAL timings (~50Hz, ~312 scanlines, etc)  */
   FRAME_LAYOUT_PAL60,    /* NTSC timings, but PAL colors              */
   FRAME_LAYOUT_NTSC50    /* PAL timings, but NTSC colors              */
};

enum frame_manager_kind
{
   /* Tracks the frame that is shown: where it starts and ends, and how an
    * unstable signal makes it roll. */
   FRAME_MANAGER_DISPLAY = 0,

   /* Only tracks frame boundaries, to guess the frame layout from the number
    * of scanlines and the colors of each frame. Shows and saves nothing. */
   FRAME_MANAGER_DETECTOR
};

/* These frames are not considered for anything */
#define FRAME_MANAGER_INITIAL_GARBAGE_FRAMES 10

#define FRAME_MANAGER_MIN_VCENTER (-20)  /* limit to reasonable values */
#define FRAME_MANAGER_MAX_VCENTER 20

#define FRAME_MANAGER_BASE_HEIGHT_NTSC 228  /* 217..239 */
#define FRAME_MANAGER_BASE_HEIGHT_PAL  274  /* 260..288 */
#define FRAME_MANAGER_MAX_HEIGHT       288  /* base height PAL + 5% */

/* Jitter sensitivity to unstable video signals, and the roll speed */
#define JITTER_MIN_SENSITIVITY 1
#define JITTER_MAX_SENSITIVITY 10
#define JITTER_PLR_SENSITIVITY 3
#define JITTER_DEV_SENSITIVITY 8
#define JITTER_MIN_RECOVERY    1
#define JITTER_MAX_RECOVERY    20
#define JITTER_PLR_RECOVERY    10
#define JITTER_DEV_RECOVERY    2

#define FRAME_MANAGER_NUM_HUES 16
#define FRAME_MANAGER_NUM_LUMS 8

typedef void (*frame_manager_callback_t)(void *data);

typedef struct frame_manager
{
   /* Called when a frame starts and when one is complete */
   frame_manager_callback_t on_frame_start;
   frame_manager_callback_t on_frame_complete;
   void *callback_data;

   /* Detector: the aggregated likelynesses of the two frame layouts, and the
    * number of pixels of each color */
   double ntsc_frame_sum;
   double pal_frame_sum;
   uint64_t color_count[FRAME_MANAGER_NUM_HUES * FRAME_MANAGER_NUM_LUMS];

   /* Display: the CPU cycles of the last VSYNC */
   uint64_t vsync_start;
   uint64_t vsync_end;

   uint32_t current_frame_total_lines;   /* scanlines of this frame so far   */
   uint32_t current_frame_final_lines;   /* of the last complete frame       */
   uint32_t previous_frame_final_lines;  /* and of the one before            */
   uint32_t total_frames;
   uint32_t layout;                      /* enum frame_layout                */
   uint32_t state;
   uint32_t line_in_state;
   uint32_t vsync_lines;                 /* lines spent waiting for VSYNC    */
   uint32_t y;                           /* line of the picture, if rendering */
   uint32_t last_y;
   uint32_t vblank_lines;
   uint32_t frame_lines;
   uint32_t height;
   uint32_t y_start;
   int32_t vcenter;
   int32_t max_vcenter;
   int32_t vsize_adjust;

   /* Jitter emulation */
   rng_t jitter_random;
   int32_t jitter_last_frame_scanlines;
   int32_t jitter_last_frame_vsync_cycles;
   int32_t jitter_unstable_count;
   int32_t jitter;
   int32_t jitter_recovery;
   int32_t jitter_y_start;
   int32_t jitter_sensitivity;
   int32_t jitter_scanline_delta;
   int32_t jitter_vsync_cycles;
   int32_t jitter_vsync_delta;
   int32_t jitter_unstable_frames;
   int32_t jitter_lines;
   int32_t jitter_vsync_lines;

   uint8_t kind;                         /* enum frame_manager_kind          */
   bool is_rendering;
   bool vsync;
   bool vblank;
   bool jitter_enabled;
   bool jitter_vsync_correct;
} frame_manager_t;

void frame_manager_init(frame_manager_t *fm, enum frame_manager_kind kind);
void frame_manager_reset(frame_manager_t *fm);

/* The TIA starts the next scanline. */
void frame_manager_next_line(frame_manager_t *fm);

/* VBLANK and VSYNC writes; 'cycles' is the time of the CPU. */
void frame_manager_set_vblank(frame_manager_t *fm, bool vblank);
void frame_manager_set_vsync(frame_manager_t *fm, bool vsync, uint64_t cycles);

/* What follows only has an effect on the frame that is shown. */
void frame_manager_set_layout(frame_manager_t *fm, enum frame_layout layout);
void frame_manager_set_vcenter(frame_manager_t *fm, int32_t vcenter);
void frame_manager_set_vsize_adjust(frame_manager_t *fm, int32_t adjust);
void frame_manager_set_jitter_sensitivity(frame_manager_t *fm, int32_t sensitivity);

/* The state of the frame that is shown; fails for a detector. */
bool frame_manager_save(const frame_manager_t *fm, serializer_t *out);
bool frame_manager_load(frame_manager_t *fm, serializer_t *in);

/* The cycles of the last VSYNC, which aren't part of that state. */
void frame_manager_save_vsync(const frame_manager_t *fm, serializer_t *out);
void frame_manager_load_vsync(frame_manager_t *fm, serializer_t *in);

/* The layout a detector has seen. Colors can overrule the scanline count if
 * the PAL-60 or NTSC-50 detection is asked for. */
enum frame_layout frame_manager_detected_layout(const frame_manager_t *fm,
      bool detect_pal60, bool detect_ntsc50);

/* A detector counts each pixel that is rendered. */
#define frame_manager_pixel_color(fm, color) \
   ((void)((fm)->total_frames > FRAME_MANAGER_INITIAL_GARBAGE_FRAMES \
      ? ++(fm)->color_count[(color) >> 1] : 0))

/* The current number of scanlines in the frame, including invisible ones */
#define frame_manager_scanlines(fm) \
   ((fm)->kind == FRAME_MANAGER_DISPLAY ? (fm)->current_frame_total_lines : 0)

/* The scanlines of the picture that were not repainted in the last frame */
#define frame_manager_missing_scanlines(fm) \
   ((fm)->last_y == (fm)->y_start + (fm)->y ? 0 : (int32_t)((fm)->height - (fm)->y))

/* Did the number of scanlines switch between even and odd? */
#define frame_manager_scanline_parity_changed(fm) \
   ((((fm)->previous_frame_final_lines ^ (fm)->current_frame_final_lines) & 1) != 0)

/* Is VSYNC according to spec? */
#define frame_manager_vsync_correct(fm) \
   (!(fm)->jitter_enabled || (fm)->jitter_vsync_correct)

#define frame_manager_min_vcenter(fm) \
   ((fm)->kind == FRAME_MANAGER_DISPLAY ? FRAME_MANAGER_MIN_VCENTER : 0)

/* Jitter is only simulated for the frame that is shown */
#define frame_manager_enable_jitter(fm, enabled) \
   ((void)((fm)->jitter_enabled = (fm)->kind == FRAME_MANAGER_DISPLAY && (enabled)))

RETRO_END_DECLS

#endif
