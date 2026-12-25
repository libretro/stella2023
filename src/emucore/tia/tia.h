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
#ifndef TIA_TIA_H
#define TIA_TIA_H

#include <stddef.h>
#include <stdint.h>

#include <boolean.h>
#include <retro_common_api.h>

#include "serializer.h"
#include "rng.h"
#include "system.h"
#include "tia_constants.h"
#include "delay_queue.h"
#include "frame-manager/frame_manager.h"
#include "tia_audio.h"
#include "tia_input.h"

RETRO_BEGIN_DECLS

/**
  The Television Interface Adaptor: playfield, two players, two missiles and
  a ball drawn one colour clock at a time, their collisions, the paddle and
  trigger inputs and two channels of sound.

  The chip knows nothing about the machine around it; what it needs from
  there it gets through a tia_host_t.
*/

/* Number of frames the automatic phosphor compares: this one and four back. */
#define TIA_FLICKER_FRAMES 5

/* Delay queue slots that aren't registers. */
#define TIA_SHUFFLE_P0 0xF0
#define TIA_SHUFFLE_P1 0xF1
#define TIA_SHUFFLE_BL 0xF2

/* One bit per pair of objects; an object's mask has the bits of all its pairs. */
#define TIA_COLLISION_PLAYER0   0x7C00
#define TIA_COLLISION_PLAYER1   0x43C0
#define TIA_COLLISION_MISSILE0  0x2238
#define TIA_COLLISION_MISSILE1  0x1126
#define TIA_COLLISION_BALL      0x0895
#define TIA_COLLISION_PLAYFIELD 0x044B

enum tia_fixed_color
{
   TIA_NTSC_RED     = 0x42,
   TIA_NTSC_ORANGE  = 0x38,
   TIA_NTSC_YELLOW  = 0x1c,
   TIA_NTSC_GREEN   = 0xc6,
   TIA_NTSC_BLUE    = 0x9c,
   TIA_NTSC_PURPLE  = 0x66,
   TIA_NTSC_GREY    = 0x04,

   TIA_PAL_RED      = 0x62,
   TIA_PAL_ORANGE   = 0x4a,
   TIA_PAL_YELLOW   = 0x2c,
   TIA_PAL_GREEN    = 0x36,
   TIA_PAL_BLUE     = 0xbc,
   TIA_PAL_PURPLE   = 0xa6,
   TIA_PAL_GREY     = 0x06,

   TIA_SECAM_RED    = 0x04,
   TIA_SECAM_ORANGE = 0x06, /* purple */
   TIA_SECAM_YELLOW = 0x0c,
   TIA_SECAM_GREEN  = 0x08,
   TIA_SECAM_BLUE   = 0x02,
   TIA_SECAM_PURPLE = 0x0a, /* cyan */
   TIA_SECAM_GREY   = 0x00,

   TIA_HBLANK_WHITE = 0x0e
};

/* Order of the objects in the fixed colour palette. */
enum tia_fixed_object
{
   TIA_FIXED_P0,
   TIA_FIXED_M0,
   TIA_FIXED_P1,
   TIA_FIXED_M1,
   TIA_FIXED_PF,
   TIA_FIXED_BL,
   TIA_FIXED_BK,
   TIA_FIXED_OBJECTS
};

enum tia_hstate
{
   TIA_HSTATE_BLANK,
   TIA_HSTATE_FRAME
};

enum tia_priority
{
   TIA_PRIORITY_PFP,
   TIA_PRIORITY_SCORE,
   TIA_PRIORITY_NORMAL
};

typedef struct tia_background
{
   uint8_t color;
   uint8_t object_color;
   uint8_t debug_color;
   bool debug_enabled;
} tia_background_t;

typedef struct tia_playfield
{
   uint32_t collision;
   uint32_t collision_mask_disabled;
   uint32_t collision_mask_enabled;
   /* The 20 playfield bits as written, and what is drawn of them. */
   uint32_t pattern;
   uint32_t effective_pattern;
   uint32_t x;

   uint8_t color_left;
   uint8_t color_right;
   uint8_t color_p0;
   uint8_t color_p1;
   uint8_t object_color;
   uint8_t debug_color;
   /* One colour clock by which the score mode switches colour early. */
   uint8_t score_haste;
   uint8_t pf0;
   uint8_t pf1;
   uint8_t pf2;

   bool is_suppressed;
   bool debug_enabled;
   bool score_mode;
   bool score_glitch;
   bool reflected;
   bool refp;
} tia_playfield_t;

typedef struct tia_missile
{
   const uint8_t *decodes;

   uint32_t collision;
   uint32_t collision_mask_disabled;
   uint32_t collision_mask_enabled;

   uint8_t resmp;
   uint8_t hmm_clocks;
   uint8_t counter;
   uint8_t width;
   uint8_t effective_width;
   int8_t render_counter;
   int8_t copy;
   uint8_t decodes_offset;
   uint8_t color;
   uint8_t object_color;
   uint8_t debug_color;

   bool is_moving;
   bool is_enabled;
   bool is_suppressed;
   bool enam;
   bool is_rendering;
   bool is_visible;
   bool debug_enabled;
   bool inverted_phase_clock;
   bool use_inverted_phase_clock;
} tia_missile_t;

typedef struct tia_player
{
   const uint8_t *decodes;

   uint32_t collision;
   uint32_t collision_mask_disabled;
   uint32_t collision_mask_enabled;

   uint8_t color;
   uint8_t object_color;
   uint8_t debug_color;
   uint8_t hmm_clocks;
   uint8_t counter;
   int8_t render_counter;
   int8_t render_counter_trip_point;
   int8_t copy;
   uint8_t divider;
   uint8_t divider_pending;
   uint8_t sample_counter;
   int8_t divider_change_counter;
   uint8_t decodes_offset;
   uint8_t pattern_old;
   uint8_t pattern_new;
   uint8_t pattern;

   bool is_moving;
   bool debug_enabled;
   bool is_suppressed;
   bool is_rendering;
   bool is_reflected;
   bool is_delaying;
   bool inverted_phase_clock;
   bool use_inverted_phase_clock;
} tia_player_t;

typedef struct tia_ball
{
   uint32_t collision;
   uint32_t collision_mask_disabled;
   uint32_t collision_mask_enabled;

   uint8_t color;
   uint8_t object_color;
   uint8_t debug_color;
   uint8_t hmm_clocks;
   uint8_t counter;
   uint8_t width;
   uint8_t effective_width;
   uint8_t last_movement_tick;
   int8_t render_counter;

   bool is_moving;
   bool debug_enabled;
   bool is_enabled_old;
   bool is_enabled_new;
   bool is_enabled;
   bool is_suppressed;
   bool is_delaying;
   bool signal_active;
   bool is_rendering;
   bool inverted_phase_clock;
   bool use_inverted_phase_clock;
} tia_ball_t;

/**
  The settings of the machine the chip reads when it is reset and when a
  state has been loaded.
*/
typedef struct tia_config
{
   /* Letters for the fixed colours of P0, M0, P1, M1, PF and BL. */
   char fixed_color_letters[8];

   uint8_t jitter_sensitivity;
   uint8_t jitter_recovery;

   bool pl_inverted_phase_clock;
   bool ms_inverted_phase_clock;
   bool bl_inverted_phase_clock;
   bool pf_bits_delay;
   bool pf_color_delay;
   bool pf_score_glitch;
   bool bk_color_delay;
   bool pl_swap_delay;
   bool bl_swap_delay;
   /* Start with random register contents. */
   bool randomize;
   /* The unused bits of a read are random instead of the data bus. */
   bool pins_driven;
   bool jitter;
   bool color_loss;
   bool fixed_colors;
   bool auto_phosphor;
   bool auto_phosphor_auto_on;
} tia_config_t;

/**
  The machine around the chip. The pointers have to stay valid for as long
  as the chip is used.
*/
typedef struct tia_host
{
   void *data;

   /* The trigger (pin six) of the controller in port 0 or 1. */
   bool (*trigger)(void *data, unsigned port);
   /* What paddle input 0 to 3 is connected to. */
   analog_connection_t (*analog)(void *data, unsigned index);
   /* 0 for NTSC, 1 for PAL, 2 for SECAM. */
   unsigned (*timing)(void *data);
   void (*config)(void *data, tia_config_t *config);
   /* The picture started or stopped to flicker. */
   void (*phosphor)(void *data, bool enable);
} tia_host_t;

#define TIA_SIZE      0x40
#define TIA_MASK      (TIA_SIZE - 1)
#define TIA_READ_SIZE 0x10
#define TIA_READ_MASK (TIA_READ_SIZE - 1)

typedef struct tia
{
   tia_host_t host;
   /* The system the chip is installed in, with its CPU and cycle counter. */
   system_t *system;

   uint64_t last_cycle;
   /* Colour clocks since reset, the time base of the paddle inputs. */
   uint64_t timestamp;
   uint64_t dump_ports_cycles;
   uint64_t cycles_at_frame_start;
   uint64_t frame_wsync_cycles;

   frame_manager_t *frame_manager;
   const char *fixed_color_names[TIA_FIXED_OBJECTS];

   tia_audio_t audio;
   delay_queue_t delay_queue;
   analog_readout_t analog_readouts[4];

   tia_playfield_t playfield;
   tia_missile_t missile0;
   tia_missile_t missile1;
   tia_player_t player0;
   tia_player_t player1;
   tia_ball_t ball;
   tia_background_t background;

   latched_input_t input0;
   latched_input_t input1;

   uint32_t front_buffer_scanlines;
   uint32_t frame_buffer_scanlines;
   uint32_t frames_since_last_render;
   /* Offset of the horizontal counter after RSYNC. */
   int32_t hctr_delta;
   uint32_t collision_mask;
   uint32_t movement_clock;
   /* Lines without any change; from two on, lines are copied, not drawn. */
   uint32_t lines_since_change;
   int32_t flicker_frame;
   int32_t flicker_count;
   uint32_t frame_end;
   /* Playfield bits of each line of the last frames. */
   uint32_t pat_pf[TIA_FRAME_BUFFER_HEIGHT][TIA_FLICKER_FRAMES];

   uint8_t hstate;
   uint8_t priority;
   uint8_t hctr;
   uint8_t x_at_rendering_start;
   uint8_t sub_clock;
   uint8_t sprite_enabled_bits;
   uint8_t collisions_enabled_bits;
   /* Colour of the HMOVE blank; not 0 while fixed colours are on. */
   uint8_t color_hblank;
   uint8_t pf_bits_delay;
   uint8_t pf_color_delay;
   uint8_t bk_color_delay;
   uint8_t pl_swap_delay;
   uint8_t bl_swap_delay;
   uint8_t jitter_sensitivity;
   uint8_t jitter_recovery;

   bool is_layout_detector;
   bool randomize;
   bool pins_driven;
   bool collision_update_required;
   bool collision_update_scheduled;
   bool movement_in_progress;
   bool extended_hblank;
   bool are_ports_dumped;
   bool color_loss_enabled;
   bool color_loss_active;
   bool auto_phosphor_enabled;
   bool auto_phosphor_auto_on;
   bool auto_phosphor_active;
   bool enable_jitter;

   uint8_t shadow_registers[64];
   uint8_t fixed_color_palette[3][TIA_FIXED_OBJECTS];

   /* Positions of the objects on each line of the last frames. */
   uint8_t pos_p0[TIA_FRAME_BUFFER_HEIGHT][TIA_FLICKER_FRAMES];
   uint8_t pos_p1[TIA_FRAME_BUFFER_HEIGHT][TIA_FLICKER_FRAMES];
   uint8_t pos_m0[TIA_FRAME_BUFFER_HEIGHT][TIA_FLICKER_FRAMES];
   uint8_t pos_m1[TIA_FRAME_BUFFER_HEIGHT][TIA_FLICKER_FRAMES];
   uint8_t pos_bl[TIA_FRAME_BUFFER_HEIGHT][TIA_FLICKER_FRAMES];

   /* The frame being drawn, the last complete one, and the one shown. */
   uint8_t back_buffer[TIA_H_PIXEL * TIA_FRAME_BUFFER_HEIGHT];
   uint8_t front_buffer[TIA_H_PIXEL * TIA_FRAME_BUFFER_HEIGHT];
   uint8_t frame_buffer[TIA_H_PIXEL * TIA_FRAME_BUFFER_HEIGHT];

#ifdef DEBUGGER_SUPPORT
   /* How every register has been used, and how often it was written and
      read; the first accesses of a register don't count. */
   system_access_flags_t access_base[TIA_SIZE];
   system_access_counter_t access_counter[TIA_SIZE + TIA_READ_SIZE];
   uint8_t access_delay[TIA_SIZE];
#endif
} tia_t;

/* Set the chip up in its reset state. */
void tia_init(tia_t *tia, const tia_host_t *host);
void tia_free(tia_t *tia);

/* The system whose CPU the chip follows. */
#define tia_install(tia, sys) ((void)((tia)->system = (sys)))

/**
  Back to the reset state. With 'randomize', and if the settings ask for it,
  the registers then get random contents.
*/
void tia_reset(tia_t *tia, bool randomize);

/**
  The frame manager decides where a frame starts and ends. A layout detector
  is also told the colour of every pixel.
*/
void tia_set_frame_manager(tia_t *tia, frame_manager_t *frame_manager, bool layout_detector);
void tia_clear_frame_manager(tia_t *tia);

uint8_t tia_peek(tia_t *tia, uint16_t address);
void tia_poke(tia_t *tia, uint16_t address, uint8_t value);

bool tia_save(const tia_t *tia, serializer_t *out);
bool tia_load(tia_t *tia, serializer_t *in);

/* The three frame buffers, which are not part of the state proper. */
bool tia_save_display(const tia_t *tia, serializer_t *out);
bool tia_load_display(tia_t *tia, serializer_t *in);

/* Catch up with the CPU. */
void tia_update_emulation(tia_t *tia);

/* The CPU is about to wait for the end of the line, as asked for by halt. */
void tia_on_halt(tia_t *tia);

/* Draw what was copied from the line above so far; call before any change. */
void tia_flush_line_cache(tia_t *tia);

/* Hand the last complete frame over to tia_frame_buffer(). */
void tia_render_to_frame_buffer(tia_t *tia);
void tia_clear_frame_buffer(tia_t *tia);

/* Read paddle input 0 to 3 of the host again. */
void tia_update_analog_readout(tia_t *tia, unsigned index);

/* Returns whether colour loss is possible at all (PAL only). */
bool tia_enable_color_loss(tia_t *tia, bool enabled);

void tia_enable_auto_phosphor(tia_t *tia, bool enabled, bool auto_on);

/* Returns whether the beam is in the visible part of the frame. */
bool tia_electron_beam_pos(const tia_t *tia, uint32_t *x, uint32_t *y);

/**
  Switch objects (enum tia_bit) or their collisions off and on: mode 0 off,
  1 on, 2 toggle, anything else leaves them as they are. Return whether the
  bits are on afterwards.
*/
bool tia_toggle_bit(tia_t *tia, uint8_t bits, uint8_t mode);
bool tia_toggle_bits(tia_t *tia, bool toggle);
bool tia_toggle_collision(tia_t *tia, uint8_t bits, uint8_t mode);
bool tia_toggle_collisions(tia_t *tia, bool toggle);

/* Draw every object in a colour of its own. */
bool tia_enable_fixed_colors(tia_t *tia, bool enable);
void tia_set_fixed_color_palette(tia_t *tia, const char *letters);

/* Mode 0 off, 1 on, anything else only returns the current setting. */
bool tia_drive_unused_pins_random(tia_t *tia, uint8_t mode);

/* Mode 0 off, 1 on, 2 toggle, 3 only returns the current setting. */
bool tia_toggle_jitter(tia_t *tia, uint8_t mode);
void tia_set_jitter_sensitivity(tia_t *tia, int32_t sensitivity);
void tia_set_jitter_recovery_factor(tia_t *tia, int32_t factor);

/* Glitches of particular revisions of the chip. */
void tia_set_pf_bits_delay(tia_t *tia, bool delayed);
void tia_set_pf_color_delay(tia_t *tia, bool delayed);
void tia_set_pf_score_glitch(tia_t *tia, bool enable);
void tia_set_bk_color_delay(tia_t *tia, bool delayed);
void tia_set_pl_swap_delay(tia_t *tia, bool delayed);
void tia_set_bl_swap_delay(tia_t *tia, bool delayed);
void tia_set_pl_inverted_phase_clock(tia_t *tia, bool enable);
void tia_set_ms_inverted_phase_clock(tia_t *tia, bool enable);
void tia_set_bl_inverted_phase_clock(tia_t *tia, bool enable);

/* The collision registers as the CPU reads them. */
uint8_t tia_coll_cxm0p(const tia_t *tia);
uint8_t tia_coll_cxm1p(const tia_t *tia);
uint8_t tia_coll_cxp0fb(const tia_t *tia);
uint8_t tia_coll_cxp1fb(const tia_t *tia);
uint8_t tia_coll_cxm0fb(const tia_t *tia);
uint8_t tia_coll_cxm1fb(const tia_t *tia);
uint8_t tia_coll_cxppmm(const tia_t *tia);
uint8_t tia_coll_cxblpf(const tia_t *tia);

/* Flip the latch of two objects, each given by its TIA_COLLISION_ mask. */
#define tia_toggle_coll(tia, a, b) ((void)((tia)->collision_mask ^= ((a) & (b))))

/* Where an object is on the line, for the debugger. */
uint8_t tia_player_position(const tia_t *tia, const tia_player_t *player);
void tia_player_set_position(tia_t *tia, tia_player_t *player, uint8_t position);
uint8_t tia_missile_position(const tia_t *tia, const tia_missile_t *missile);
void tia_missile_set_position(tia_t *tia, tia_missile_t *missile, uint8_t position);
uint8_t tia_ball_position(const tia_t *tia, const tia_ball_t *ball);
void tia_ball_set_position(tia_t *tia, tia_ball_t *ball, uint8_t position);

void tia_player_set_grp_old(tia_t *tia, tia_player_t *player, uint8_t pattern);
void tia_ball_set_enabl_old(tia_t *tia, tia_ball_t *ball, bool enabled);

/* CPU cycles since the paddle capacitors were last dumped to ground. */
#define tia_dump_ports_cycles(tia) ((int64_t)((tia)->system->cycles - (tia)->dump_ports_cycles))

#define tia_new_frame_pending(tia)      ((tia)->frames_since_last_render > 0)
#define tia_clear_pending_frame(tia)    ((void)((tia)->frames_since_last_render = 0))

/* The frame being drawn, and the one for the screen. */
#define tia_output_buffer(tia) ((tia)->back_buffer)
#ifdef __LIB_RETRO__
#define tia_frame_buffer(tia)  ((tia)->front_buffer)
#else
#define tia_frame_buffer(tia)  ((tia)->frame_buffer)
#endif

#define tia_width(tia)        ((uint32_t)TIA_H_PIXEL)
#define tia_height(tia)       ((tia)->frame_manager->height)
#define tia_vcenter(tia)      ((tia)->frame_manager->vcenter)
#define tia_min_vcenter(tia)  frame_manager_min_vcenter((tia)->frame_manager)
#define tia_max_vcenter(tia)  ((tia)->frame_manager->max_vcenter)
#define tia_start_line(tia)   ((tia)->frame_manager->y_start)
#define tia_set_vcenter(tia, vcenter) frame_manager_set_vcenter((tia)->frame_manager, vcenter)
#define tia_set_layout(tia, layout)   frame_manager_set_layout((tia)->frame_manager, layout)
#define tia_frame_layout(tia) ((enum frame_layout)(tia)->frame_manager->layout)
#define tia_set_adjust_vsize(tia, adjust) \
   frame_manager_set_vsize_adjust((tia)->frame_manager, adjust)
#define tia_adjust_vsize(tia) ((tia)->frame_manager->vsize_adjust)

#define tia_clocks_this_line(tia) ((uint32_t)((tia)->hctr - (tia)->hctr_delta))
#define tia_scanlines(tia)        ((uint32_t)frame_manager_scanlines((tia)->frame_manager))
#define tia_scanlines_last_frame(tia) ((tia)->frame_manager->current_frame_final_lines)
#define tia_cycles(tia)           ((tia)->system->cycles)
#define tia_frame_count(tia)      ((tia)->frame_manager->total_frames)
#define tia_frame_cycles(tia) \
   ((uint32_t)((tia)->system->cycles - (tia)->cycles_at_frame_start))
#define tia_is_rendering(tia)     ((tia)->frame_manager->is_rendering)
#define tia_using_fixed_colors(tia) ((tia)->color_hblank != 0x00)

/* What was last written to a register. */
#define tia_register_value(tia, reg) ((uint8_t)((reg) < 64 ? (tia)->shadow_registers[reg] : 0))

/* The pixel the beam is at, 0 during the horizontal blank. */
uint8_t tia_position(const tia_t *tia);

#define tia_frame_buffer_scanlines_last_frame(tia) ((tia)->frame_buffer_scanlines)
#define tia_frames_since_last_render(tia) ((tia)->frames_since_last_render)
#define tia_frame_wsync_cycles(tia) ((uint32_t)(tia)->frame_wsync_cycles)
#define tia_color_loss_enabled(tia) ((tia)->color_loss_enabled)
#define tia_toggle_fixed_colors(tia) \
   tia_enable_fixed_colors(tia, !tia_using_fixed_colors(tia))

/* The queue of delayed writes, for the debugger. */
#define tia_delay_queue(tia) ((const delay_queue_t*)&(tia)->delay_queue)

#define tia_set_audio_stereo(tia, stereo) ((void)((tia)->audio.is_stereo = (stereo)))
/* States taken from now on carry the sound of the frame, for rewinding. */
#ifdef GUI_SUPPORT
#define tia_set_audio_rewind_mode(tia, enable) ((void)((tia)->audio.rewind_mode = (enable)))
#else
#define tia_set_audio_rewind_mode(tia, enable) ((void)0)
#endif

/* The samples of the frame, if no queue takes them: lent until the next one. */
int16_t *tia_take_audio_frame(tia_t *tia, uint32_t *frames);

/* The part of the state that says where in the frame the chip is. */
#define tia_save_vsync(tia, out) frame_manager_save_vsync((tia)->frame_manager, out)
#define tia_load_vsync(tia, in)  frame_manager_load_vsync((tia)->frame_manager, in)

#ifdef DEBUGGER_SUPPORT
system_access_flags_t tia_get_access_flags(const tia_t *tia, uint16_t address);
void tia_set_access_flags(tia_t *tia, uint16_t address, system_access_flags_t flags);
void tia_increase_access_counter(tia_t *tia, uint16_t address, bool is_write);
#endif

/* Room a state of the chip takes at most. */
#define tia_save_room(tia) delay_queue_save_room(&(tia)->delay_queue)

RETRO_END_DECLS

#endif /* TIA_TIA_H */
