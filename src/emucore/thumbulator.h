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
#ifndef THUMBULATOR_H
#define THUMBULATOR_H

#include <setjmp.h>
#include <stddef.h>
#include <stdint.h>

#include <boolean.h>
#include <retro_common_api.h>

RETRO_BEGIN_DECLS

/**
  The ARM7TDMI of the Harmony and Melody cartridges, in Thumb mode: it runs
  one function of the program in the cartridge at a time, from its entry
  point until it returns, against ROM and RAM images lent by the cartridge.

  Thanks to David Welch for the original Thumbulator.
*/

#ifdef THUMB_CYCLE_COUNT
#define TIMER_0           /* enable timer 0 support (e.g. for measuring cycle count) */
#endif

/* The kind of cartridge, which decides how its calls are recognised. */
enum thumb_configure
{
   THUMB_CONFIGURE_BUS,      /* cartridges of type BUS */
   THUMB_CONFIGURE_CDF,      /* cartridges of type CDF */
   THUMB_CONFIGURE_CDF1,     /* cartridges of type CDF version 1 */
   THUMB_CONFIGURE_CDFJ,     /* cartridges of type CDFJ */
   THUMB_CONFIGURE_CDFJPLUS, /* cartridges of type CDFJ+ */
   THUMB_CONFIGURE_DPCPLUS   /* cartridges of type DPC+ */
};

enum thumb_chip
{
   THUMB_CHIP_AUTO = -1,
   THUMB_CHIP_LPC2101,    /* Harmony (includes LPC2103) */
   THUMB_CHIP_LPC2104_OC, /* Dev cart overclocked (includes LPC2105) */
   THUMB_CHIP_LPC2104,    /* Dev cart (includes LPC2105) */
   THUMB_CHIP_LPC213X,    /* future use (includes LPC2132) */
   THUMB_CHIP_NUM_TYPES
};

/* Memory accelerator module: how much of the flash is buffered. */
enum thumb_mam
{
   THUMB_MAM_MODE0,
   THUMB_MAM_MODE1,
   THUMB_MAM_MODE2,
   THUMB_MAM_MODEX
};

typedef struct thumb_chip_props
{
   const char *name;
   double mhz;
   uint32_t flash_cycles;
   uint32_t flash_banks;
} thumb_chip_props_t;

#ifdef THUMB_STATS
typedef struct thumb_stats
{
   uint32_t reads, writes;
   uint32_t nCylces, sCylces, iCylces;
   uint32_t branches, taken;
   uint32_t mamPrefetchHits, mamPrefetchMisses;
   uint32_t mamBranchHits, mamBranchMisses;
   uint32_t mamDataHits, mamDataMisses;
} thumb_stats_t;
#endif

/* An instruction of the ROM, taken apart */
typedef struct thumb_code
{
   uint8_t op;           /* enum thumb_op */
   uint8_t rd;
   uint8_t rn;
   uint8_t rm;           /* or how many registers there are in a list */
   uint32_t imm;         /* also the address of data, or what PC is set to */
} thumb_code_t;

/* A call of the program into the cartridge: function 0 to 3 or 255. */
typedef uint32_t (*thumb_callback_t)(void *data, uint8_t function, uint32_t value1,
                                     uint32_t value2);

typedef struct thumbulator
{
   double mhz;
   /* ARM cycles per cycle of the 6507. */
   double timing_factor;
#ifdef THUMB_CYCLE_COUNT
   double arm_cycles_factor;
#endif

   /* Where a fatal error leaves thumbulator_run from. */
   jmp_buf abort_env;

   const uint16_t *rom;
   uint16_t *ram;
   /* Each word of the ROM as an instruction, and one that is none after them */
   thumb_code_t *code;

   thumb_callback_t callback;
   void *callback_data;

   uint32_t rom_size;
   /* Where the program may read the ROM from, and which part of the RAM there is
      and it may write to without a look at what the driver has there. */
   uint32_t rom_start;
   uint32_t ram_size;
   uint32_t ram_start;
   uint32_t c_base;
   uint32_t c_start;
   uint32_t c_stack;
   /* normal execution mode, do not have a thread mode */
   uint32_t reg_norm[16];
   uint32_t zn_flags;
   uint32_t c_flag;
   uint32_t v_flag;
   uint32_t systick_ctrl, systick_reload, systick_count, systick_calibrate;
   uint32_t flash_cycles;
   uint32_t flash_banks;
   uint32_t total_cycles;

#ifdef TIMER_0
   uint32_t t0tcr;       /* Timer 0 Timer Control Register */
   uint32_t t0tc;        /* Timer 0 Timer Counter */
   uint32_t tim0_start;  /* total_cycles when Timer 0 got started last time */
   uint32_t tim0_total;  /* total cycles of Timer 0 */
#endif
   uint32_t t1tcr;       /* Timer 1 Timer Control Register */
   uint32_t t1tc;        /* Timer 1 Timer Counter */
   uint32_t tim1_start;  /* total_cycles when Timer 1 got started last time */
   uint32_t tim1_total;  /* total cycles of Timer 1 */

#ifdef THUMB_CYCLE_COUNT
   uint32_t pipe_idx;
#ifdef EMULATE_PIPELINE
   /* reserve fetch cycles resulting from pipelining (execution stage) */
   uint32_t fetch_pipeline;
   uint32_t memory0_pipeline, memory1_pipeline;
#endif
   uint32_t prefetch_buffer_addr[2];
   uint32_t branch_buffer_addr[2];
   uint32_t data_buffer_addr;
#endif
#ifdef COUNT_OPS
   uint32_t op_count[128];
#endif

#ifdef THUMB_STATS
   thumb_stats_t stats;
#endif

   int chip_type;            /* enum thumb_chip */
   unsigned console_timing;  /* 0 NTSC, 1 PAL, 2 SECAM */
   unsigned status_length;

   uint8_t mamcr;            /* enum thumb_mam */
   uint8_t configuration;    /* enum thumb_configure */
#ifdef THUMB_CYCLE_COUNT
   uint8_t prefetch_cycle_type[3];
   uint8_t last_cycle_type[3];
#endif

   bool handler_mode;
   bool irq_driven_audio;
#ifndef UNSAFE_OPTIMIZATIONS
   bool trap_on_fatal;
#endif
   bool count_cycles;
   bool lock_mamcr;

   /* What went wrong, and what the program wrote to its debug port. */
   char status_msg[2048];
} thumbulator_t;

/**
  A new ARM for a ROM of 'rom_size' bytes and 32 KB of RAM, both lent for
  its lifetime. 'c_base', 'c_start' and 'c_stack' are the addresses a call
  returns to, starts at and has its stack at. Returns NULL without memory.
*/
thumbulator_t *thumbulator_new(const uint16_t *rom, uint16_t *ram, uint32_t rom_size,
                               uint32_t c_base, uint32_t c_start, uint32_t c_stack,
                               bool trap_on_fatal, double cycle_factor,
                               enum thumb_configure configure_for,
                               thumb_callback_t callback, void *callback_data);
void thumbulator_free(thumbulator_t *t);

/**
  Run the program from its start until it returns. On entry, '*cycles' are
  the 6507 cycles since the last run; on return, the cycles this run took
  (0 unless they are counted). Returns false if the program did something
  fatal and such errors are trapped; thumbulator_message() then says what.
*/
bool thumbulator_run(thumbulator_t *t, uint32_t *cycles, bool irq_driven_audio);

#define thumbulator_message(t) ((const char*)(t)->status_msg)

/* Decide what chip this is, THUMB_CHIP_AUTO from the program itself. */
thumb_chip_props_t thumbulator_set_chip_type(thumbulator_t *t, int type);

void thumbulator_set_console_timing(thumbulator_t *t, unsigned timing);

#define thumbulator_enable_cycle_count(t, enable) ((void)((t)->count_cycles = (enable)))
#define thumbulator_set_mam_mode(t, mode) ((void)((t)->mamcr = (uint8_t)(mode)))

#ifdef THUMB_CYCLE_COUNT
#define thumbulator_set_cycle_factor(t, factor) ((void)((t)->arm_cycles_factor = (factor)))
#define thumbulator_cycle_factor(t)       ((t)->arm_cycles_factor)
#else
#define thumbulator_set_cycle_factor(t, factor) ((void)0)
#define thumbulator_cycle_factor(t)       1.0
#endif

#ifndef UNSAFE_OPTIMIZATIONS
#endif

RETRO_END_DECLS

#endif /* THUMBULATOR_H */
