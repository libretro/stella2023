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
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <retro_inline.h>
#include <retro_miscellaneous.h>

#include "thumbulator.h"

#if defined(__GNUC__)
#define THUMB_INLINE static __inline__ __attribute__((always_inline))
#elif defined(_MSC_VER)
#define THUMB_INLINE static __forceinline
#else
#define THUMB_INLINE static INLINE
#endif

#define ROMADDMASK 0x7FFFF
#define RAMADDMASK 0x7FFF

#define ROMSIZE (ROMADDMASK + 1)  /* 512KB */
#define RAMSIZE (RAMADDMASK + 1)  /* 32KB */

#define CPSR_N (1u << 31)
#define CPSR_Z (1u << 30)
#define CPSR_C (1u << 29)
#define CPSR_V (1u << 28)

/* The instructions, as the words of the program are decoded to once. */
enum thumb_op
{
   OP_INVALID, OP_ADC, OP_ADD1, OP_ADD2, OP_ADD3, OP_ADD4, OP_ADD5, OP_ADD6,
   OP_ADD7, OP_AND, OP_ASR1, OP_ASR2, OP_BEQ, OP_BNE, OP_BCS, OP_BCC,
   OP_BMI, OP_BPL, OP_BVS, OP_BVC, OP_BHI, OP_BLS, OP_BGE, OP_BLT, OP_BGT,
   OP_BLE, OP_B2, OP_BIC, OP_BKPT, OP_BL, OP_BLX_THUMB, OP_BLX_ARM, OP_BLX2,
   OP_BX, OP_CMN, OP_CMP1, OP_CMP2, OP_CMP3, OP_CPS, OP_CPY, OP_EOR,
   OP_LDMIA, OP_LDR1, OP_LDR2, OP_LDR3, OP_LDR4, OP_LDRB1, OP_LDRB2,
   OP_LDRH1, OP_LDRH2, OP_LDRSB, OP_LDRSH, OP_LSL1, OP_LSL2, OP_LSR1,
   OP_LSR2, OP_MOV1, OP_MOV2, OP_MOV3, OP_MUL, OP_MVN, OP_NEG, OP_ORR,
   OP_POP, OP_PUSH, OP_REV, OP_REV16, OP_REVSH, OP_ROR, OP_SBC, OP_SETEND,
   OP_STMIA, OP_STR1, OP_STR2, OP_STR3, OP_STRB1, OP_STRB2, OP_STRH1,
   OP_STRH2, OP_SUB1, OP_SUB2, OP_SUB3, OP_SUB4, OP_SWI, OP_SXTB, OP_SXTH,
   OP_TST, OP_UXTB, OP_UXTH, OP_NUMOPS,
   OP_LEAVE    /* not where a program may be */
};

#ifdef THUMB_CYCLE_COUNT
/* Sequential, non-sequential and internal cycles. */
enum { CYCLE_S, CYCLE_N, CYCLE_I };
enum { ACCESS_PREFETCH, ACCESS_BRANCH, ACCESS_DATA };
#endif

static const thumb_chip_props_t chip_props[THUMB_CHIP_NUM_TYPES] =
{
   { "LPC2101..3",    70.0, 4, 1 }, /* LPC2101_02_03 */
   { "LPC2104..6 OC", 70.0, 4, 2 }, /* LPC2104_05_06 Overclocked */
   { "LPC2104..6",    60.0, 3, 2 }, /* LPC2104_05_06 */
   { "LPC213x",       60.0, 3, 1 }  /* LPC2132.. */
};

/* Disassembly and bus traces, for working on the emulator itself. */
#if defined(THUMB_DISS)
  #define DO_DISS(args) thumb_trace args
#else
  #define DO_DISS(args)
#endif
#if defined(THUMB_DBUG)
  #define DO_DBUG(args) thumb_trace args
#else
  #define DO_DBUG(args)
#endif

#ifndef UNSAFE_OPTIMIZATIONS
/* Add to the status message; what doesn't fit is dropped. */
static void thumb_trace(thumbulator_t *t, const char *format, ...)
{
   char text[256];
   size_t length;
   va_list args;

   /* A program that goes on after an error may well have thousands of them */
   if (t->status_length >= sizeof(t->status_msg) - 1)
      return;

   va_start(args, format);
   vsprintf(text, format, args);
   va_end(args);

   length = strlen(text);
   if (length > sizeof(t->status_msg) - 1 - t->status_length)
      length = sizeof(t->status_msg) - 1 - t->status_length;
   memcpy(t->status_msg + t->status_length, text, length);
   t->status_length += (unsigned)length;
   t->status_msg[t->status_length] = '\0';
}

static void dump_regs(thumbulator_t *t)
{
   int cnt;

   for (cnt = 0; cnt <= 12; ++cnt)
      thumb_trace(t, "R%-2d= %08x%s", cnt, (unsigned)t->reg_norm[cnt],
                  (cnt + 1) % 4 == 0 ? "\n" : "  ");
   thumb_trace(t, "\nSP = %08x  LR = %08x  PC = %08x\n", (unsigned)t->reg_norm[13],
               (unsigned)t->reg_norm[14], (unsigned)t->reg_norm[15]);
}

/* The program can't go on: leave thumbulator_run with 'message'. */
static void thumb_abort(thumbulator_t *t, const char *message)
{
   t->status_length = 0;
   t->status_msg[0] = '\0';
   thumb_trace(t, "%s", message);
   longjmp(t->abort_env, 1);
}

/* Something an ARM would trap. If that isn't asked for, go on regardless. */
static int fatal_error(thumbulator_t *t, const char *opcode, uint32_t v1, const char *msg)
{
   thumb_trace(t, "Thumb ARM emulation fatal error:\n%s(%08x), %s\n", opcode,
               (unsigned)v1, msg);
   dump_regs(t);
   if (t->trap_on_fatal)
      longjmp(t->abort_env, 1);
   return 0;
}

static int fatal_error2(thumbulator_t *t, const char *opcode, uint32_t v1, uint32_t v2,
                        const char *msg)
{
   thumb_trace(t, "Thumb ARM emulation fatal error:\n%s(%08x,%x), %s\n", opcode,
               (unsigned)v1, (unsigned)v2, msg);
   dump_regs(t);
   if (t->trap_on_fatal)
      longjmp(t->abort_env, 1);
   return 0;
}
#endif

#ifndef UNSAFE_OPTIMIZATIONS
/* A program that has left all memory won't come back: that is its end */
static void fatal_fetch(thumbulator_t *t, uint32_t addr)
{
   fatal_error(t, "fetch16", addr, "abort - out of range");
   longjmp(t->abort_env, 1);
}
#endif

static void update_timer(thumbulator_t *t, uint32_t cycles);
THUMB_INLINE uint32_t fetch16(thumbulator_t *t, uint32_t addr);
static void write16_checked(thumbulator_t *t, uint32_t addr, uint32_t data);
static void write32_checked(thumbulator_t *t, uint32_t addr, uint32_t data);
#ifndef UNSAFE_OPTIMIZATIONS
THUMB_INLINE bool is_invalid_rom(thumbulator_t *t, uint32_t addr);
THUMB_INLINE bool is_invalid_ram(thumbulator_t *t, uint32_t addr);
THUMB_INLINE bool is_protected_ram(thumbulator_t *t, uint32_t addr);
#endif
static uint32_t read16_checked(thumbulator_t *t, uint32_t addr);
static uint32_t read32_checked(thumbulator_t *t, uint32_t addr);
#ifndef UNSAFE_OPTIMIZATIONS
THUMB_INLINE uint32_t read_register(thumbulator_t *t, uint32_t reg);
THUMB_INLINE void write_register(thumbulator_t *t, uint32_t reg, uint32_t data, bool isFlowBreak);
#endif
static int thumb_reset(thumbulator_t *t);
#ifdef THUMB_CYCLE_COUNT
static bool is_mam_buffered(thumbulator_t *t, uint32_t addr, uint8_t accessType);
static void inc_cycles(thumbulator_t *t, uint8_t accessType, uint32_t cycles);
static void inc_scycles(thumbulator_t *t, uint32_t addr, uint8_t accessType);
static void inc_ncycles(thumbulator_t *t, uint32_t addr, uint8_t accessType);
static void inc_icycles(thumbulator_t *t, uint32_t m);
#endif
static bool search_pattern(thumbulator_t *t, uint32_t pattern, uint32_t repeats);

#ifdef __BIG_ENDIAN__
  #define CONV_DATA(d)   ((((d) & 0xFFFF)>>8) | (((d) & 0xffff)<<8)) & 0xffff
  #define CONV_RAMROM(d) (((d)>>8) | ((d)<<8)) & 0xffff
#else
  #define CONV_DATA(d)   ((d) & 0xFFFF)
  #define CONV_RAMROM(d) (d)
#endif

#ifdef THUMB_CYCLE_COUNT
  #define MERGE_I_S
  #define INC_S_CYCLES(addr, accessType) \
    if(t->count_cycles)                     \
      inc_scycles(t, addr, accessType)
  #define INC_N_CYCLES(addr, accessType) \
    if(t->count_cycles)                     \
      inc_ncycles(t, addr, accessType)
  #define INC_I_CYCLES                   \
    if(t->count_cycles)                     \
      inc_icycles(t, 1)
  #define INC_I_CYCLES_M(m)              \
    if(t->count_cycles)                     \
      inc_icycles(t, m)

  #define INC_SHIFT_CYCLES               \
    INC_I_CYCLES                         \
    /* FETCH_TYPE(CYCLE_S, ACCESS_DATA) */

  #define INC_LDR_CYCLES                 \
    INC_N_CYCLES(rb, ACCESS_DATA);  \
    INC_I_CYCLES                         \
    /*FETCH_TYPE(CYCLE_N, ACCESS_DATA); \
      FETCH_TYPE_N;*/
  #define INC_LDRB_CYCLES                       \
    INC_N_CYCLES(rb & (~1U), ACCESS_DATA); \
    INC_I_CYCLES                                \
    /*FETCH_TYPE(CYCLE_N, ACCESS_DATA); \
      FETCH_TYPE_N;*/

  #define INC_STR_CYCLES                 \
    INC_N_CYCLES(rb, ACCESS_DATA);  \
    FETCH_TYPE_N                         \
    /* INC_N_CYCLES(rb, ACCESS_DATA); */
  #define INC_STRB_CYCLES                       \
    INC_N_CYCLES(rb & (~1U), ACCESS_DATA); \
    FETCH_TYPE_N                                \
    /* INC_N_CYCLES(rb & (~1U), ACCESS_DATA); */

#if 0 /* unused for now */
  #define FETCH_TYPE(cycleType, accessType) \
    t->prefetch_cycle_type[t->pipe_idx] = cycleType; \
    _prefetchAccessType[t->pipe_idx] = accessType
#endif
  #define FETCH_TYPE_N                          \
    t->prefetch_cycle_type[t->pipe_idx] = CYCLE_N

  /* ARM cycles */
  #define INC_ARM_CYCLES(m) \
    t->total_cycles += m
#else
  #define INC_S_CYCLES(addr, accessType)
  #define INC_N_CYCLES(addr, accessType)
  #define INC_I_CYCLES
  #define INC_I_CYCLES_M(m)

  #define INC_SHIFT_CYCLES

  #define INC_LDR_CYCLES
  #define INC_LDRB_CYCLES

  #define INC_STR_CYCLES
  #define INC_STRB_CYCLES

  #define FETCH_TYPE(cycleType, accessType)
  #define FETCH_TYPE_N

  /* ARM cycles */
  #define INC_ARM_CYCLES(m)
#endif

#ifdef THUMB_STATS
  #define THUMB_STAT(statement) ++statement;
#else
  #define THUMB_STAT(statement)
#endif

#define do_znflags(x) t->zn_flags=(x)
#define do_cflag_bit(x) t->c_flag = (x)
#define do_vflag_bit(x) t->v_flag = (x)

void thumbulator_set_console_timing(thumbulator_t *t, unsigned timing)
{
  /* this sets how many ticks of the Harmony/Melody clock */
  /* will occur per tick of the 6507 clock */
  const double NTSC   = 1.19318166666667;  /* NTSC  6507 clock rate */
  const double PAL    = 1.182298;          /* PAL   6507 clock rate */
  const double SECAM  = 1.187500;          /* SECAM 6507 clock rate */

  t->console_timing = timing;
  switch(timing)
  {
    case 0:   t->timing_factor = t->mhz / NTSC;   break;
    case 1:    t->timing_factor = t->mhz / PAL;    break;
    case 2:  t->timing_factor = t->mhz / SECAM;  break;
    default:  break;  /* satisfy compiler */
  }
}

static void update_timer(thumbulator_t *t, uint32_t cycles)
{
#ifdef TIMER_0
  if(t->t0tcr & 1) /* bit 0 controls timer on/off */
  {
    t->t0tc += (uint32_t)(cycles * t->timing_factor);
    t->tim0_total = t->tim0_start = 0;
  }
#endif
  if(t->t1tcr & 1) /* bit 0 controls timer on/off */
  {
    t->t1tc += (uint32_t)(cycles * t->timing_factor);
    t->tim1_total = t->tim1_start = 0;
  }
}

THUMB_INLINE uint32_t fetch16(thumbulator_t *t, uint32_t addr)
{
#ifndef UNSAFE_OPTIMIZATIONS
  uint32_t data = 0;

#ifdef THUMB_CYCLE_COUNT
  t->pipe_idx = (t->pipe_idx+1) % 3;

#ifdef MERGE_I_S
  if(t->last_cycle_type[2] == CYCLE_I)
  /* if(t->last_cycle_type[t->pipe_idx] == CYCLE_I) */
    --t->total_cycles;
#endif

  if(t->prefetch_cycle_type[t->pipe_idx] == CYCLE_S)
  {
  /* #ifdef MERGE_I_S */
  /*  //if(t->last_cycle_type[2] == CYCLE_I) */
  /*  if(t->last_cycle_type[t->pipe_idx] == CYCLE_I) */
  /*  { */
  /*    --t->total_cycles; */
  /*    INC_S_CYCLES(addr, ACCESS_PREFETCH); // N? */
  /*  } */
  /*  else */
  /* #endif */
      INC_S_CYCLES(addr, ACCESS_PREFETCH);
      /* INC_S_CYCLES(addr, _prefetchAccessType[t->pipe_idx]); */
  }
  else
  {
    INC_N_CYCLES(addr, ACCESS_PREFETCH); /* or ::data ? */
    /* INC_N_CYCLES(addr, _prefetchAccessType[t->pipe_idx]); */
  }
  t->prefetch_cycle_type[t->pipe_idx] = CYCLE_S; /* default */
  /* _prefetchAccessType[t->pipe_idx] = ACCESS_PREFETCH; // default */
#endif

  switch(addr & 0xF0000000)
  {
    case 0x00000000: /* ROM */
      addr &= ROMADDMASK;
      if(addr < 0x50)
        fatal_error(t, "fetch16", addr, "abort");
      if(addr >= t->rom_size)
        fatal_fetch(t, addr);
      addr >>= 1;
      data = CONV_RAMROM(t->rom[addr]);
      DO_DBUG((t, "fetch16(%08x)=%04x\n", (unsigned)(addr), (unsigned)(data)));
      return data;

    case 0x40000000: /* RAM */
      addr &= RAMADDMASK;
      addr >>= 1;
      data = CONV_RAMROM(t->ram[addr]);
      DO_DBUG((t, "fetch16(%08x)=%04x\n", (unsigned)(addr), (unsigned)(data)));
      return data;

    default:  /* reserved */
      break;
  }
  fatal_fetch(t, addr);
  return 0;
#else
  addr &= ROMADDMASK;
  addr >>= 1;
  return CONV_RAMROM(t->rom[addr]);
#endif
}

static void write16_checked(thumbulator_t *t, uint32_t addr, uint32_t data)
{
#ifndef UNSAFE_OPTIMIZATIONS
  if(addr & 1)
    fatal_error(t, "write16", addr, "abort - misaligned");
#endif
  THUMB_STAT(t->stats.writes)
  DO_DBUG((t, "write16(%08x,%08x)\n", (unsigned)(addr), (unsigned)(data)));

  switch(addr & 0xF0000000) /* NOLINT (missing default for UNSAFE_OPTIMIZATIONS) */
  {
    case 0x40000000: /* RAM */
#ifndef UNSAFE_OPTIMIZATIONS
      if(is_invalid_ram(t, addr))
        fatal_error(t, "write16", addr, "abort - out of range");
      if(is_protected_ram(t, addr))
        fatal_error(t, "write16", addr, "to driver area");
#endif
      addr &= RAMADDMASK;
      addr >>= 1;
      t->ram[addr] = CONV_DATA(data);
      return;

#ifndef UNSAFE_OPTIMIZATIONS
    case 0xE0000000: /* MAMCR */
#else
    default:
#endif
      if(addr == 0xE01FC000)
      {
        DO_DBUG((t, "write16(MAMCR,%08x) *\n", (unsigned)(data)));
        if(!t->lock_mamcr)
          t->mamcr = (uint8_t)(data);
        return;
      }
  }
#ifndef UNSAFE_OPTIMIZATIONS
  fatal_error2(t, "write16", addr, data, "abort");
#endif
}

static void write32_checked(thumbulator_t *t, uint32_t addr, uint32_t data)
{
#ifndef UNSAFE_OPTIMIZATIONS
  if(addr & 3)
    fatal_error(t, "write32", addr, "abort - misaligned");
#endif
  DO_DBUG((t, "write32(%08x,%08x)\n", (unsigned)(addr), (unsigned)(data)));

  switch(addr & 0xF0000000) /* NOLINT (missing default for UNSAFE_OPTIMIZATIONS) */
  {
#ifndef UNSAFE_OPTIMIZATIONS
    case 0xF0000000: /* halt */
      thumb_abort(t, "HALT");
      return;
#endif

    case 0xE0000000: /* periph */
      switch(addr)
      {
#ifndef UNSAFE_OPTIMIZATIONS
        case 0xE0000000:
          DO_DISS((t, "uart: [%c]\n", (int)(data&0xFF)));
          break;
#endif
#ifdef TIMER_0
        case 0xE0004004:  /* t->t0tcr - Timer 0 Control Register */
        #ifdef THUMB_CYCLE_COUNT
          if((t->t0tcr ^ data) & 1)
          {
            /* timer changed counter state */
            if(data & 1)
              /* timer switched to counting */
              t->tim0_start = t->total_cycles;
            else
              /* timer switched to disabled */
              t->tim0_total += t->total_cycles - t->tim0_start;
          }
        #endif
          t->t0tcr = data;
          break;

        case 0xE0004008:  /* t->t0tc - Timer 0 Counter */
        #ifdef THUMB_CYCLE_COUNT
          t->tim0_start = t->total_cycles;
          t->tim0_total = data / t->arm_cycles_factor;
        #endif
          t->t0tc = data;
          break;
#endif
        case 0xE0008004:  /* t->t1tcr - Timer 1 Control Register */
        #ifdef THUMB_CYCLE_COUNT
          if((t->t1tcr ^ data) & 1)
          {
            /* timer changed counter state */
            if(data & 1)
              /* timer switched to counting */
              t->tim1_start = t->total_cycles;
            else
              /* timer switched to disabled */
              t->tim1_total += t->total_cycles - t->tim1_start;
          }
        #endif
          t->t1tcr = data;
          break;

        case 0xE0008008:  /* t->t1tc - Timer 1 Counter */
        #ifdef THUMB_CYCLE_COUNT
          t->tim1_start = t->total_cycles;
          t->tim1_total = data / t->arm_cycles_factor;
        #endif
          t->t1tc = data;
          break;

        case 0xE000E010:
        {
          const uint32_t old = t->systick_ctrl;
          t->systick_ctrl = data & 0x00010007;
          if(((old & 1) == 0) && (t->systick_ctrl & 1))
          {
            /* timer started, load count */
            t->systick_count = t->systick_reload;
          }
          break;
        }

        case 0xE000E014:
          t->systick_reload = data & 0x00FFFFFF;
          break;

        case 0xE000E018:
          t->systick_count = data & 0x00FFFFFF;
          break;

        case 0xE000E01C:
          t->systick_calibrate = data & 0x00FFFFFF;
          break;

      #ifdef THUMB_CYCLE_COUNT
        case 0xE01FC000: /* MAMCR */
          DO_DBUG((t, "write32(MAMCR,%08x) *\n", (unsigned)(data)));
          if(!t->lock_mamcr)
            t->mamcr = (uint8_t)(data);
          break;
      #endif

        default:
          break;
      }
      return;

    case 0xD0000000: /* debug */
#ifndef UNSAFE_OPTIMIZATIONS
      switch(addr & 0xFF)
      {
        case 0x00:
          thumb_trace(t, "[%08x][%x] %x\n", (unsigned)(read_register(t, 14)), (unsigned)(addr), (unsigned)(data));
          return;

        case 0x10:
          thumb_trace(t, "%08x\n", (unsigned)(data));
          return;

        case 0x20:
          thumb_trace(t, "%08x\n", (unsigned)(data));
          return;

        default:
          break;
      }
#endif
      return;

#ifndef UNSAFE_OPTIMIZATIONS
    case 0x40000000: /* RAM */
#else
    default:
#endif
      write16_checked(t, addr+0, (data >>  0) & 0xFFFF);
      write16_checked(t, addr+2, (data >> 16) & 0xFFFF);
      return;
  }
#ifndef UNSAFE_OPTIMIZATIONS
  fatal_error2(t, "write32", addr, data, "abort");
#endif
}

#ifndef UNSAFE_OPTIMIZATIONS
THUMB_INLINE bool is_invalid_rom(thumbulator_t *t, uint32_t addr)
{
  return addr < t->rom_start || addr >= t->rom_size; /* CDFJ+ allows ROM sizes larger than 32 KB */
}

THUMB_INLINE bool is_invalid_ram(thumbulator_t *t, uint32_t addr)
{
  /* Note: addr is already checked for RAM (0x4xxxxxxx) */
  return addr - 0x40000000 >= t->ram_size; /* CDFJ+ has more of it, depending on ROM sizes */
}

THUMB_INLINE bool is_protected_ram(thumbulator_t *t, uint32_t addr)
{
  /* Protected is within the driver RAM. */
  /* For CDF variations parts of the driver RAM are reused to hold the */
  /* datastream information, so are not write protected. */
  /* Additionally for CDFJ+ the Fast Fetcher offset is not write protected. */

  if (addr < 0x40000000) return false;
  addr -= 0x40000000;

  switch(t->configuration) {
    case THUMB_CONFIGURE_DPCPLUS:
      return (addr < 0x0c00) && (addr > 0x0028);

    case THUMB_CONFIGURE_CDF:
      return (addr < 0x0800) && (addr > 0x0028) && !((addr >= 0x06e0) && (addr < (0x0e60 + 284)));

    case THUMB_CONFIGURE_CDF1:
      return (addr < 0x0800) && (addr > 0x0028) && !((addr >= 0x00a0) && (addr < (0x00a0 + 284)));

    case THUMB_CONFIGURE_CDFJ:
      return (addr < 0x0800) && (addr > 0x0028) && !((addr >= 0x0098) && (addr < (0x0098 + 292)));

    case THUMB_CONFIGURE_CDFJPLUS:
      return (addr < 0x0800) && (addr > 0x0028) && !((addr >= 0x0098) && (addr < (0x0098 + 292))) && addr != 0x3E0;

    case THUMB_CONFIGURE_BUS:
      return (addr < 0x06d8) && (addr > 0x0028);
  }

  return false;
}
#endif

static uint32_t read16_checked(thumbulator_t *t, uint32_t addr)
{
  uint32_t data = 0;
#ifndef UNSAFE_OPTIMIZATIONS
  if(addr & 1)
    fatal_error(t, "read16", addr, "abort - misaligned");
#endif
  THUMB_STAT(t->stats.reads)

  switch(addr & 0xF0000000) /* NOLINT (missing default for UNSAFE_OPTIMIZATIONS) */
  {
    case 0x00000000: /* ROM */
#ifndef UNSAFE_OPTIMIZATIONS
      if(is_invalid_rom(t, addr))
        fatal_error(t, "read16", addr, "abort - out of range");
#endif
      addr &= ROMADDMASK;
      if(addr >= t->rom_size)
        return 0;
      addr >>= 1;
      data = CONV_RAMROM(t->rom[addr]);
      DO_DBUG((t, "read16(%08x)=%04x\n", (unsigned)(addr), (unsigned)(data)));
      return data;

    case 0x40000000: /* RAM */
#ifndef UNSAFE_OPTIMIZATIONS
      if(is_invalid_ram(t, addr))
        fatal_error(t, "read16", addr, "abort - out of range");
#endif
      addr &= RAMADDMASK;
      addr >>= 1;
      data = CONV_RAMROM(t->ram[addr]);
      DO_DBUG((t, "read16(%08x)=%04x\n", (unsigned)(addr), (unsigned)(data)));
      return data;

    case 0xe0000000: /* peripherals */
    #ifdef THUMB_CYCLE_COUNT
      if(addr == 0xE01FC000) /* MAMCR */
    #else
    default:
    #endif
      {
        DO_DBUG((t, "read32(MAMCR%u)=%u *", (unsigned)(addr), (unsigned)(t->mamcr)));
        data = (uint32_t)(t->mamcr);
        return data;
      }
  }
#ifndef UNSAFE_OPTIMIZATIONS
  return fatal_error(t, "read16", addr, "abort");
#endif
}

static uint32_t read32_checked(thumbulator_t *t, uint32_t addr)
{
  uint32_t data = 0;

#ifndef UNSAFE_OPTIMIZATIONS
  if(addr & 3)
    fatal_error(t, "read32", addr, "abort - misaligned");
#endif

  switch(addr & 0xF0000000) /* NOLINT (missing default for UNSAFE_OPTIMIZATIONS) */
  {
    case 0x00000000: /* ROM */
#ifndef UNSAFE_OPTIMIZATIONS
      if(is_invalid_rom(t, addr))
        fatal_error(t, "read32", addr, "abort - out of range");
#endif
      data = read16_checked(t, addr+0);
      data |= read16_checked(t, addr+2) << 16;
      DO_DBUG((t, "read32(%08x)=%08x\n", (unsigned)(addr), (unsigned)(data)));
      return data;

    case 0x40000000: /* RAM */
#ifndef UNSAFE_OPTIMIZATIONS
      if(is_invalid_ram(t, addr))
        fatal_error(t, "read32", addr, "abort - out of range");
#endif
      data = read16_checked(t, addr+0);
      data |= read16_checked(t, addr+2) << 16;
      DO_DBUG((t, "read32(%08x)=%08x\n", (unsigned)(addr), (unsigned)(data)));
      return data;

#ifndef UNSAFE_OPTIMIZATIONS
    case 0xE0000000:
#else
    default:
#endif
    {
      switch(addr)  /* NOLINT  (FIXME: missing default) */
      {
      #ifdef THUMB_CYCLE_COUNT
        case 0xE01FC000: /* MAMCR */
          DO_DBUG((t, "read32(MAMCR%u)=%u *", (unsigned)(addr), (unsigned)(t->mamcr)));
          data = (uint32_t)(t->mamcr);
          return data;
      #endif

      #ifdef TIMER_0
        case 0xE0004004:  /* t->t0tcr - Timer 0 Control Register */
          data = t->t0tcr;
          return data;

        case 0xE0004008:  /* t->t0tc - Timer 0 Counter */
        #ifdef THUMB_CYCLE_COUNT
          if(t->t0tcr & 1)
            /* timer is counting */
            data = t->t0tc + (t->tim0_total + (t->total_cycles - t->tim0_start)) * t->arm_cycles_factor;  /* NOLINT */
          else
            /* timer is disabled */
            data = t->t0tc + t->tim0_total * t->arm_cycles_factor;  /* NOLINT */
        #else
          data = t->t0tc;  /* NOLINT */
        #endif
          break;
      #endif
        case 0xE0008004:  /* t->t1tcr - Timer 1 Control Register */
          data = t->t1tcr;
          return data;

        case 0xE0008008:  /* t->t1tc - Timer 1 Counter */
        #ifdef THUMB_CYCLE_COUNT
          if(t->t1tcr & 1)
            /* timer is counting */
            data = t->t1tc + (t->tim1_total + (t->total_cycles - t->tim1_start)) * t->arm_cycles_factor;
          else
            /* timer is disabled */
            data = t->t1tc + t->tim1_total * t->arm_cycles_factor;
        #else
          data = t->t1tc;
        #endif
          return data;

        case 0xE000E010:
          data = t->systick_ctrl;
          t->systick_ctrl &= (~0x00010000);
          return data;

        case 0xE000E014:
          data = t->systick_reload;
          return data;

        case 0xE000E018:
          data = t->systick_count;
          return data;

#ifndef UNSAFE_OPTIMIZATIONS
        case 0xE000E01C:
#else
        default:
#endif
          data = t->systick_calibrate;
          return data;
      }
    }
  }
#ifndef UNSAFE_OPTIMIZATIONS
  return fatal_error(t, "read32", addr, "abort");
#endif
}

#ifndef UNSAFE_OPTIMIZATIONS
THUMB_INLINE uint32_t read_register(thumbulator_t *t, uint32_t reg)
{
  uint32_t data;

  reg &= 0xF;
  data = t->reg_norm[reg];
  DO_DBUG((t, "read_register(%u)=%08x\n", (unsigned)(reg), (unsigned)(data)));
  if(reg == 15)
  {
    if(data & 1)
    {
      DO_DBUG((t, "pc has lsbit set 0x%08x\n", (unsigned)(data)));
      data &= ~1;
    }
  }
  return data;
}

THUMB_INLINE void write_register(thumbulator_t *t, uint32_t reg, uint32_t data, bool isFlowBreak)
{
  reg &= 0xF;
  DO_DBUG((t, "write_register(%u,%08x, true)\n", (unsigned)(reg), (unsigned)(data)));
  if(reg == 15)
  {
    data &= ~1;
    if(isFlowBreak)
    {
      THUMB_STAT(t->stats.taken)
      /* dummy fetch + fill the pipeline */
      /* INC_N_CYCLES(t->reg_norm[15] - 2, ACCESS_PREFETCH); */
      /* INC_S_CYCLES(data - 2, ACCESS_BRANCH); */
      INC_N_CYCLES(t->reg_norm[15] + 4, ACCESS_PREFETCH);
      INC_S_CYCLES(data, ACCESS_BRANCH);
    }
  }
  t->reg_norm[reg] = data;
}
#else
  #define read_register(t, reg)        (t)->reg_norm[reg]
  #define write_register(t, reg, data, is_flow_break) (t)->reg_norm[reg]=(data)
#endif

/* The flags of a + b + c, with a carry 'c' of 0 or 1 */
THUMB_INLINE void do_cvflag(thumbulator_t *t, uint32_t a, uint32_t b, uint32_t c)
{
  const uint32_t rc = a + b + c;

  t->v_flag = ((a ^ rc) & (b ^ rc)) >> 31;
  t->c_flag = ((a & b) | ((a | b) & ~rc)) >> 31;
}

/* 'target' is where a branch goes to */
static uint8_t decode_instruction_word(uint16_t inst, uint32_t pc, uint32_t *target)
{
  /* ADC add with carry */
  if((inst & 0xFFC0) == 0x4140) return OP_ADC;

  /* ADD(1) small immediate two registers */
  if((inst & 0xFE00) == 0x1C00 && (inst >> 6) & 0x7) return OP_ADD1;

  /* ADD(2) big immediate one register */
  if((inst & 0xF800) == 0x3000) return OP_ADD2;

  /* ADD(3) three registers */
  if((inst & 0xFE00) == 0x1800) return OP_ADD3;

  /* ADD(4) two registers one or both high no flags */
  if((inst & 0xFF00) == 0x4400) return OP_ADD4;

  /* ADD(5) rd = pc plus immediate */
  if((inst & 0xF800) == 0xA000) return OP_ADD5;

  /* ADD(6) rd = sp plus immediate */
  if((inst & 0xF800) == 0xA800) return OP_ADD6;

  /* ADD(7) sp plus immediate */
  if((inst & 0xFF80) == 0xB000) return OP_ADD7;

  /* AND */
  if((inst & 0xFFC0) == 0x4000) return OP_AND;

  /* ASR(1) two register immediate */
  if((inst & 0xF800) == 0x1000) return OP_ASR1;

  /* ASR(2) two register */
  if((inst & 0xFFC0) == 0x4100) return OP_ASR2;

  /* B(1) conditional branch, decoded into its variants */
  if((inst & 0xF000) == 0xD000)
  {
    const uint32_t op = (inst >> 8) & 0xF;
    uint32_t rb = inst & 0xFF;

    if(rb & 0x80)
      rb |= (~0U) << 8;
    rb <<= 1;
    rb += pc;
    rb += 2;
    *target = rb + 4;

    switch(op)
    {
      case 0x0: /* b eq  z set */
        return OP_BEQ;

      case 0x1: /* b ne  z clear */
        return OP_BNE;

      case 0x2: /* b cs c set */
        return OP_BCS;

      case 0x3: /* b cc c clear */
        return OP_BCC;

      case 0x4: /* b mi n set */
        return OP_BMI;

      case 0x5: /* b pl n clear */
        return OP_BPL;

      case 0x6: /* b vs v set */
        return OP_BVS;

      case 0x7: /* b vc v clear */
        return OP_BVC;

      case 0x8: /* b hi c set z clear */
        return OP_BHI;

      case 0x9: /* b ls c clear or z set */
        return OP_BLS;

      case 0xA: /* b ge N == V */
        return OP_BGE;

      case 0xB: /* b lt N != V */
        return OP_BLT;

      case 0xC: /* b gt Z==0 and N == V */
        return OP_BGT;

      case 0xD: /* b le Z==1 or N != V */
        return OP_BLE;

      default:
        return OP_INVALID;
    }
  }

  /* B(2) unconditional branch */
  if((inst & 0xF800) == 0xE000)
  {
    uint32_t rb = (inst >> 0) & 0x7FF;

    if(rb & (1 << 10))
      rb |= (~0U) << 11;
    rb <<= 1;
    rb += pc;
    rb += 2;
    *target = rb + 4;

    return OP_B2;
  }

  /* BIC */
  if((inst & 0xFFC0) == 0x4380) return OP_BIC;

  /* BKPT */
  if((inst & 0xFF00) == 0xBE00) return OP_BKPT;

  /* BL/BLX(1) decoded into its variants */
  if((inst & 0xE000) == 0xE000)
  {
    if((inst & 0x1800) == 0x1000) return OP_BL;
    else if((inst & 0x1800) == 0x1800) return OP_BLX_THUMB;
    else if((inst & 0x1800) == 0x0800) return OP_BLX_ARM;
    return OP_INVALID;
  }

  /* BLX(2) */
  if((inst & 0xFF87) == 0x4780) return OP_BLX2;

  /* BX */
  if((inst & 0xFF87) == 0x4700) return OP_BX;

  /* CMN */
  if((inst & 0xFFC0) == 0x42C0) return OP_CMN;

  /* CMP(1) compare immediate */
  if((inst & 0xF800) == 0x2800) return OP_CMP1;

  /* CMP(2) compare register */
  if((inst & 0xFFC0) == 0x4280) return OP_CMP2;

  /* CMP(3) compare high register */
  if((inst & 0xFF00) == 0x4500) return OP_CMP3;

  /* CPS */
  if((inst & 0xFFE8) == 0xB660) return OP_CPS;

  /* CPY copy high register */
  if((inst & 0xFFC0) == 0x4600) return OP_CPY;

  /* EOR */
  if((inst & 0xFFC0) == 0x4040) return OP_EOR;

  /* LDMIA */
  if((inst & 0xF800) == 0xC800) return OP_LDMIA;

  /* LDR(1) two register immediate */
  if((inst & 0xF800) == 0x6800) return OP_LDR1;

  /* LDR(2) three register */
  if((inst & 0xFE00) == 0x5800) return OP_LDR2;

  /* LDR(3) */
  if((inst & 0xF800) == 0x4800) return OP_LDR3;

  /* LDR(4) */
  if((inst & 0xF800) == 0x9800) return OP_LDR4;

  /* LDRB(1) */
  if((inst & 0xF800) == 0x7800) return OP_LDRB1;

  /* LDRB(2) */
  if((inst & 0xFE00) == 0x5C00) return OP_LDRB2;

  /* LDRH(1) */
  if((inst & 0xF800) == 0x8800) return OP_LDRH1;

  /* LDRH(2) */
  if((inst & 0xFE00) == 0x5A00) return OP_LDRH2;

  /* LDRSB */
  if((inst & 0xFE00) == 0x5600) return OP_LDRSB;

  /* LDRSH */
  if((inst & 0xFE00) == 0x5E00) return OP_LDRSH;

  /* LSL(1) */
  if((inst & 0xF800) == 0x0000) return OP_LSL1;

  /* LSL(2) two register */
  if((inst & 0xFFC0) == 0x4080) return OP_LSL2;

  /* LSR(1) two register immediate */
  if((inst & 0xF800) == 0x0800) return OP_LSR1;

  /* LSR(2) two register */
  if((inst & 0xFFC0) == 0x40C0) return OP_LSR2;

  /* MOV(1) immediate */
  if((inst & 0xF800) == 0x2000) return OP_MOV1;

  /* MOV(2) two low registers */
  if((inst & 0xFFC0) == 0x1C00) return OP_MOV2;

  /* MOV(3) */
  if((inst & 0xFF00) == 0x4600) return OP_MOV3;

  /* MUL */
  if((inst & 0xFFC0) == 0x4340) return OP_MUL;

  /* MVN */
  if((inst & 0xFFC0) == 0x43C0) return OP_MVN;

  /* NEG */
  if((inst & 0xFFC0) == 0x4240) return OP_NEG;

  /* ORR */
  if((inst & 0xFFC0) == 0x4300) return OP_ORR;

  /* POP */
  if((inst & 0xFE00) == 0xBC00) return OP_POP;

  /* PUSH */
  if((inst & 0xFE00) == 0xB400) return OP_PUSH;

  /* REV */
  if((inst & 0xFFC0) == 0xBA00) return OP_REV;

  /* REV16 */
  if((inst & 0xFFC0) == 0xBA40) return OP_REV16;

  /* REVSH */
  if((inst & 0xFFC0) == 0xBAC0) return OP_REVSH;

  /* ROR */
  if((inst & 0xFFC0) == 0x41C0) return OP_ROR;

  /* SBC */
  if((inst & 0xFFC0) == 0x4180) return OP_SBC;

  /* SETEND */
  if((inst & 0xFFF7) == 0xB650) return OP_SETEND;

  /* STMIA */
  if((inst & 0xF800) == 0xC000) return OP_STMIA;

  /* STR(1) */
  if((inst & 0xF800) == 0x6000) return OP_STR1;

  /* STR(2) */
  if((inst & 0xFE00) == 0x5000) return OP_STR2;

  /* STR(3) */
  if((inst & 0xF800) == 0x9000) return OP_STR3;

  /* STRB(1) */
  if((inst & 0xF800) == 0x7000) return OP_STRB1;

  /* STRB(2) */
  if((inst & 0xFE00) == 0x5400) return OP_STRB2;

  /* STRH(1) */
  if((inst & 0xF800) == 0x8000) return OP_STRH1;

  /* STRH(2) */
  if((inst & 0xFE00) == 0x5200) return OP_STRH2;

  /* SUB(1) */
  if((inst & 0xFE00) == 0x1E00) return OP_SUB1;

  /* SUB(2) */
  if((inst & 0xF800) == 0x3800) return OP_SUB2;

  /* SUB(3) */
  if((inst & 0xFE00) == 0x1A00) return OP_SUB3;

  /* SUB(4) */
  if((inst & 0xFF80) == 0xB080) return OP_SUB4;

  /* SWI SoftWare Interupt */
  if((inst & 0xFF00) == 0xDF00) return OP_SWI;

  /* SXTB */
  if((inst & 0xFFC0) == 0xB240) return OP_SXTB;

  /* SXTH */
  if((inst & 0xFFC0) == 0xB200) return OP_SXTH;

  /* TST */
  if((inst & 0xFFC0) == 0x4200) return OP_TST;

  /* UXTB */
  if((inst & 0xFFC0) == 0xB2C0) return OP_UXTB;

  /* UXTH Zero extend Halfword */
  if((inst & 0xFFC0) == 0xB280) return OP_UXTH;

  return OP_INVALID;
}

/* The memory that a program works with. All else, and all that is wrong, is left to
   the functions above. */
#if defined(THUMB_STATS) || defined(THUMB_DBUG)
#define is_plain(address, start, size, align) false
#else
#define is_plain(address, start, size, align) \
  ((address) - (start) < (size) - (start) && !((address) & (align)))
#endif

THUMB_INLINE uint32_t read16(thumbulator_t *t, uint32_t addr)
{
  const uint32_t at = addr - 0x40000000;

  if(is_plain(at, 0, t->ram_size, 1))
    return CONV_RAMROM(t->ram[at >> 1]);
  if(is_plain(addr, t->rom_start, t->rom_size, 1))
    return CONV_RAMROM(t->rom[addr >> 1]);
  return read16_checked(t, addr);
}

THUMB_INLINE uint32_t read32(thumbulator_t *t, uint32_t addr)
{
  const uint32_t at = addr - 0x40000000;

  if(is_plain(at, 0, t->ram_size, 3))
  {
    const uint16_t *data = t->ram + (at >> 1);
    return (uint32_t)(CONV_RAMROM(data[0])) | (uint32_t)(CONV_RAMROM(data[1])) << 16;
  }
  if(is_plain(addr, t->rom_start, t->rom_size, 3))
  {
    const uint16_t *data = t->rom + (addr >> 1);
    return (uint32_t)(CONV_RAMROM(data[0])) | (uint32_t)(CONV_RAMROM(data[1])) << 16;
  }
  return read32_checked(t, addr);
}

THUMB_INLINE void write16(thumbulator_t *t, uint32_t addr, uint32_t data)
{
  const uint32_t at = addr - 0x40000000;

  if(is_plain(at, t->ram_start, t->ram_size, 1))
    t->ram[at >> 1] = (uint16_t)(CONV_DATA(data));
  else
    write16_checked(t, addr, data);
}

THUMB_INLINE void write32(thumbulator_t *t, uint32_t addr, uint32_t data)
{
  const uint32_t at = addr - 0x40000000;

  if(is_plain(at, t->ram_start, t->ram_size, 3))
  {
    t->ram[at >> 1]       = (uint16_t)(CONV_DATA(data));
    t->ram[(at >> 1) + 1] = (uint16_t)(CONV_DATA(data >> 16));
  }
  else
    write32_checked(t, addr, data);
}
#undef is_plain

THUMB_INLINE int thumb_execute(thumbulator_t *t)  /* NOLINT (readability-function-size) */
{
  uint32_t sp, inst, ra, rb, rc, rm, rd, rn, rs;  /* NOLINT */
  uint32_t target = 0;
  uint8_t decodedOp;
  bool first;

#ifndef UNSAFE_OPTIMIZATIONS
  uint32_t pc = read_register(t, 15);
#else
  uint32_t pc = read_register(t, 15) & ~1; /* not checked and corrected in read_register */
#endif

  const uint32_t instructionPtr = pc - 2;

#if !defined(UNSAFE_OPTIMIZATIONS) && !defined(THUMB_CYCLE_COUNT) && !defined(THUMB_DBUG)
  if(instructionPtr - 0x50 < t->rom_size - 0x50)
  {
    const thumb_code_t *code = &t->code[instructionPtr >> 1];

    inst      = CONV_RAMROM(t->rom[instructionPtr >> 1]);
    decodedOp = code->op;
    target    = code->imm;
  }
  else
#endif
  {
    inst      = fetch16(t, instructionPtr);
    decodedOp = decode_instruction_word((uint16_t)inst, instructionPtr, &target);
  }

  pc += 2;
#ifndef UNSAFE_OPTIMIZATIONS
  write_register(t, 15, pc, false);
#else
  write_register(t, 15, pc, true);
#endif
  DO_DISS((t, "%08x: %04x ", (unsigned)((pc-5)), (unsigned)(inst)));


#ifdef COUNT_OPS
  ++t->op_count[(int)(decodedOp)];
#endif
  switch (decodedOp) {
    /* ADC */
    case OP_ADC: {
      rd = (inst >> 0) & 0x07;
      rm = (inst >> 3) & 0x07;
      DO_DISS((t, "adc r%u,r%u\n", (unsigned)(rd), (unsigned)(rm)));
      ra = read_register(t, rd);
      rb = read_register(t, rm);
      rc = ra + rb;
      if(t->c_flag)
        ++rc;
      write_register(t, rd, rc, true);
      do_znflags(rc);
      if(t->c_flag) do_cvflag(t, ra, rb, 1);
      else      do_cvflag(t, ra, rb, 0);
      return 0;
    }

    /* ADD(1) small immediate two registers */
    case OP_ADD1: {
      rd = (inst >> 0) & 0x7;
      rn = (inst >> 3) & 0x7;
      rb = (inst >> 6) & 0x7;
      if(rb)
      {
        DO_DISS((t, "adds r%u,r%u,#0x%02x\n", (unsigned)(rd), (unsigned)(rn), (unsigned)(rb)));
        ra = read_register(t, rn);
        rc = ra + rb;
        /* fprintf(stderr,"0x%08X = 0x%08X + 0x%08X\n",rc,ra,rb); */
        write_register(t, rd, rc, true);
        do_znflags(rc);
        do_cvflag(t, ra, rb, 0);
        return 0;
      }
      else
      {
        /* this is a mov */
      }
      break;
    }

    /* ADD(2) big immediate one register */
    case OP_ADD2: {
      rb = (inst >> 0) & 0xFF;
      rd = (inst >> 8) & 0x7;
      DO_DISS((t, "adds r%u,#0x%02x\n", (unsigned)(rd), (unsigned)(rb)));
      ra = read_register(t, rd);
      rc = ra + rb;
      write_register(t, rd, rc, true);
      do_znflags(rc);
      do_cvflag(t, ra, rb, 0);
      return 0;
    }

    /* ADD(3) three registers */
    case OP_ADD3: {
      rd = (inst >> 0) & 0x7;
      rn = (inst >> 3) & 0x7;
      rm = (inst >> 6) & 0x7;
      DO_DISS((t, "adds r%u,r%u,r%u\n", (unsigned)(rd), (unsigned)(rn), (unsigned)(rm)));
      ra = read_register(t, rn);
      rb = read_register(t, rm);
      rc = ra + rb;
      write_register(t, rd, rc, true);
      do_znflags(rc);
      do_cvflag(t, ra, rb, 0);
      return 0;
    }

    /* ADD(4) two registers one or both high no flags */
    case OP_ADD4: {
      if((inst >> 6) & 3)
      {
        /* UNPREDICTABLE */
      }
      rd  = (inst >> 0) & 0x7;
      rd |= (inst >> 4) & 0x8;
      rm  = (inst >> 3) & 0xF;
      DO_DISS((t, "add r%u,r%u\n", (unsigned)(rd), (unsigned)(rm)));
      ra = read_register(t, rd);
      rb = read_register(t, rm);
      rc = ra + rb;
      if(rd == 15)
      {
#ifndef UNSAFE_OPTIMIZATIONS
        if((rc & 1) == 0)
          fatal_error2(t, "add pc", pc, rc, " produced an arm address");
#endif
        /* rc &= ~1; //write_register may f this as well */
        rc += 2;  /* The program counter is special */
      }
      /* fprintf(stderr,"0x%08X = 0x%08X + 0x%08X\n",rc,ra,rb); */
      write_register(t, rd, rc, true);
      return 0;
    }

    /* ADD(5) rd = pc plus immediate */
    case OP_ADD5: {
      rb = (inst >> 0) & 0xFF;
      rd = (inst >> 8) & 0x7;
      rb <<= 2;
      DO_DISS((t, "add r%u,PC,#0x%02x\n", (unsigned)(rd), (unsigned)(rb)));
      ra = read_register(t, 15);
      rc = (ra & (~3U)) + rb;
      write_register(t, rd, rc, true);
      return 0;
    }

    /* ADD(6) rd = sp plus immediate */
    case OP_ADD6: {
      rb = (inst >> 0) & 0xFF;
      rd = (inst >> 8) & 0x7;
      rb <<= 2;
      DO_DISS((t, "add r%u,SP,#0x%02x\n", (unsigned)(rd), (unsigned)(rb)));
      ra = read_register(t, 13);
      rc = ra + rb;
      write_register(t, rd, rc, true);
      return 0;
    }

    /* ADD(7) sp plus immediate */
    case OP_ADD7: {
      rb = (inst >> 0) & 0x7F;
      rb <<= 2;
      DO_DISS((t, "add SP,#0x%02x\n", (unsigned)(rb)));
      ra = read_register(t, 13);
      rc = ra + rb;
      write_register(t, 13, rc, true);
      return 0;
    }

    /* AND */
    case OP_AND: {
      rd = (inst >> 0) & 0x7;
      rm = (inst >> 3) & 0x7;
      DO_DISS((t, "ands r%u,r%u\n", (unsigned)(rd), (unsigned)(rm)));
      ra = read_register(t, rd);
      rb = read_register(t, rm);
      rc = ra & rb;
      write_register(t, rd, rc, true);
      do_znflags(rc);
      return 0;
    }

    /* ASR(1) two register immediate */
    case OP_ASR1: {
      rd = (inst >> 0) & 0x07;
      rm = (inst >> 3) & 0x07;
      rb = (inst >> 6) & 0x1F;
      DO_DISS((t, "asrs r%u,r%u,#0x%02x\n", (unsigned)(rd), (unsigned)(rm), (unsigned)(rb)));
      rc = read_register(t, rm);
      if(rb == 0)
      {
        if(rc & 0x80000000)
        {
          do_cflag_bit(1);
          rc = ~0U;
        }
        else
        {
          do_cflag_bit(0);
          rc = 0;
        }
      }
      else
      {
        do_cflag_bit(rc & (1u << (rb-1)));
        ra = rc & 0x80000000;
        rc >>= rb;
        if(ra) /* asr, sign is shifted in */
          rc |= (~0U) << (32-rb);
      }
      write_register(t, rd, rc, true);
      do_znflags(rc);
      INC_SHIFT_CYCLES;
      return 0;
    }

    /* ASR(2) two register */
    case OP_ASR2: {
      rd = (inst >> 0) & 0x07;
      rs = (inst >> 3) & 0x07;
      DO_DISS((t, "asrs r%u,r%u\n", (unsigned)(rd), (unsigned)(rs)));
      rc = read_register(t, rd);
      rb = read_register(t, rs);
      rb &= 0xFF;
      if(rb == 0)
      {
      }
      else if(rb < 32)
      {
        do_cflag_bit(rc & (1u << (rb-1)));
        ra = rc & 0x80000000;
        rc >>= rb;
        if(ra) /* asr, sign is shifted in */
        {
          rc |= (~0U) << (32-rb);
        }
      }
      else
      {
        if(rc & 0x80000000)
        {
          do_cflag_bit(1);
          rc = (~0U);
        }
        else
        {
          do_cflag_bit(0);
          rc = 0;
        }
      }
      write_register(t, rd, rc, true);
      do_znflags(rc);
      INC_SHIFT_CYCLES;
      return 0;
    }

    /* B(1) conditional branch variants: */
    /* (beq, bne, bcs, bcc, bmi, bpl, bvs, bvc, bhi, bls, bge, blt, bgt, ble) */
    case OP_BEQ: {
      THUMB_STAT(t->stats.branches)
      if(!t->zn_flags)
        write_register(t, 15, target, true);
      return 0;
    }

    case OP_BNE: {
      THUMB_STAT(t->stats.branches)
      if(t->zn_flags)
        write_register(t, 15, target, true);
      return 0;
    }

    case OP_BCS: {
      THUMB_STAT(t->stats.branches)
      if(t->c_flag)
        write_register(t, 15, target, true);
      return 0;
    }

    case OP_BCC: {
      THUMB_STAT(t->stats.branches)
      if(!t->c_flag)
        write_register(t, 15, target, true);
      return 0;
    }

    case OP_BMI: {
      THUMB_STAT(t->stats.branches)
      if(t->zn_flags & 0x80000000)
        write_register(t, 15, target, true);
      return 0;
    }

    case OP_BPL: {
      THUMB_STAT(t->stats.branches)
      if(!(t->zn_flags & 0x80000000))
        write_register(t, 15, target, true);
      return 0;
    }

    case OP_BVS: {
      THUMB_STAT(t->stats.branches)
      if(t->v_flag)
        write_register(t, 15, target, true);
      return 0;
    }

    case OP_BVC: {
      THUMB_STAT(t->stats.branches)
      if(!t->v_flag)
        write_register(t, 15, target, true);
      return 0;
    }

    case OP_BHI: {
      THUMB_STAT(t->stats.branches)
      if(t->c_flag && t->zn_flags)
        write_register(t, 15, target, true);
      return 0;
    }

    case OP_BLS: {
      THUMB_STAT(t->stats.branches)
      if(!t->zn_flags || !t->c_flag)
        write_register(t, 15, target, true);
      return 0;
    }

    case OP_BGE: {
      THUMB_STAT(t->stats.branches)
      if(((t->zn_flags & 0x80000000) && t->v_flag) ||
         ((!(t->zn_flags & 0x80000000)) && !t->v_flag))
        write_register(t, 15, target, true);
      return 0;
    }

    case OP_BLT: {
      THUMB_STAT(t->stats.branches)
      if((!(t->zn_flags & 0x80000000) && t->v_flag) ||
         (((t->zn_flags & 0x80000000)) && !t->v_flag))
        write_register(t, 15, target, true);
      return 0;
    }

    case OP_BGT: {
      THUMB_STAT(t->stats.branches)
      if(t->zn_flags)
      {
        if(((t->zn_flags & 0x80000000) && t->v_flag) ||
           ((!(t->zn_flags & 0x80000000)) && !t->v_flag))
          write_register(t, 15, target, true);      }
      return 0;
    }

    case OP_BLE: {
      THUMB_STAT(t->stats.branches)
      if(!t->zn_flags ||
         (!(t->zn_flags & 0x80000000) && t->v_flag) ||
         (((t->zn_flags & 0x80000000)) && !t->v_flag))
        write_register(t, 15, target, true);
      return 0;
    }

    /* B(2) unconditional branch */
    case OP_B2: {
      THUMB_STAT(t->stats.branches)
      write_register(t, 15, target, true);
      return 0;
    }

    /* BIC */
    case OP_BIC: {
      rd = (inst >> 0) & 0x7;
      rm = (inst >> 3) & 0x7;
      DO_DISS((t, "bics r%u,r%u\n", (unsigned)(rd), (unsigned)(rm)));
      ra = read_register(t, rd);
      rb = read_register(t, rm);
      rc = ra & (~rb);
      write_register(t, rd, rc, true);
      do_znflags(rc);
      return 0;
    }

#ifndef UNSAFE_OPTIMIZATIONS
    /* BKPT */
    case OP_BKPT: {
      rb = (inst >> 0) & 0xFF;
      thumb_trace(t, "bkpt 0x%02x\n", (unsigned)(rb));
      return 1;
    }
#endif

    /* BL/BLX(1) variants */
    /* (bl, blx_thumb, blx_arm) */
    case OP_BL: {
      /* branch to label */
      DO_DISS((t, "\n"));
      rb = inst & ((1 << 11) - 1);
      if(rb & 1 << 10) rb |= (~((1 << 11) - 1)); /* sign extend */
      rb <<= 12;
      rb += pc;
      write_register(t, 14, rb, true);
      return 0;
    }

    case OP_BLX_THUMB: {
      /* branch to label, switch to thumb */
      rb = read_register(t, 14);
      rb += (inst & ((1 << 11) - 1)) << 1;
      rb += 2;
      DO_DISS((t, "bl 0x%08x\n", (unsigned)((rb-3))));
      write_register(t, 14, (pc-2) | 1, true);
      write_register(t, 15, rb, true);
      return 0;
    }

    case OP_BLX_ARM: {
      /* branch to label, switch to arm */
      /* fprintf(stderr,"cannot branch to arm 0x%08X 0x%04X\n",pc,inst); */
      /* fxq: this should exit the code without having to detect it */
      /* TJ: seems to be not used */
      rb = read_register(t, 14);
      rb += (inst & ((1 << 11) - 1)) << 1;
      rb &= 0xFFFFFFFC;
      rb += 2;
      DO_DISS((t, "bl 0x%08x\n", (unsigned)((rb-3))));
      write_register(t, 14, (pc-2) | 1, true);
      write_register(t, 15, rb, true);
      return 0;
    }

    /* BLX(2) */
    case OP_BLX2: {
      rm = (inst >> 3) & 0xF;
      DO_DISS((t, "blx r%u\n", (unsigned)(rm)));
      rc = read_register(t, rm);
      /* fprintf(stderr,"blx r%u 0x%X 0x%X\n",rm,rc,pc); */
      rc += 2;
      if(rc & 1)
      {
        write_register(t, 14, (pc-2) | 1, true);
#ifdef UNSAFE_OPTIMIZATIONS
        rc &= ~1; /* not checked and corrected in write_register */
#endif
        write_register(t, 15, rc, true);
        return 0;
      }
      else
      {
        /* fprintf(stderr,"cannot branch to arm 0x%08X 0x%04X\n",pc,inst); */
        /* fxq: this could serve as exit code */
        return 1;
      }
    }

    /* BX */
    case OP_BX: {
      rm = (inst >> 3) & 0xF;
      DO_DISS((t, "bx r%u\n", (unsigned)(rm)));
      rc = read_register(t, rm);
      rc += 2;
      /* fprintf(stderr,"bx r%u 0x%X 0x%X\n",rm,rc,pc); */
      if(rc & 1)
      {
        /* branch to odd address denotes 16 bit ARM code */
        rc &= ~1;
        write_register(t, 15, rc, true);
        return 0;
      }
      else
      {
        /* branch to even address denotes 32 bit ARM code, which the Thumbulator */
        /* class does not support. So capture relevant information and hand it */
        /* off to the Cartridge class for it to handle. */

        bool handled = false;

        switch(t->configuration)
        {
          case THUMB_CONFIGURE_BUS: {
            /* this subroutine interface is used in the BUS driver, */
            /* it starts at address 0x000006d8 */
            /* _SetNote: */
            /*   ldr     r4, =NoteStore */
            /*   bx      r4   // bx instruction at 0x000006da */
            /* _ResetWave: */
            /*   ldr     r4, =ResetWaveStore */
            /*   bx      r4   // bx instruction at 0x000006de */
            /* _GetWavePtr: */
            /*   ldr     r4, =WavePtrFetch */
            /*   bx      r4   // bx instruction at 0x000006e2 */
            /* _SetWaveSize: */
            /*   ldr     r4, =WaveSizeStore */
            /*   bx      r4   // bx instruction at 0x000006e6 */

            /* address to test for is + 4 due to pipelining */
            static const uint32_t
                BUS_SetNote     = (0x000006da + 4),
                BUS_ResetWave   = (0x000006de + 4),
                BUS_GetWavePtr  = (0x000006e2 + 4),
                BUS_SetWaveSize = (0x000006e6 + 4);

            if      (pc == BUS_SetNote)
            {
              t->callback(t->callback_data, 0, read_register(t, 2), read_register(t, 3));
              handled = true;
            }
            else if (pc == BUS_ResetWave)
            {
              t->callback(t->callback_data, 1, read_register(t, 2), 0);
              handled = true;
            }
            else if (pc == BUS_GetWavePtr)
            {
              write_register(t, 2, t->callback(t->callback_data, 2, read_register(t, 2), 0), true);
              handled = true;
            }
            else if (pc == BUS_SetWaveSize)
            {
              t->callback(t->callback_data, 3, read_register(t, 2), read_register(t, 3));
              handled = true;
            }
            else if (pc == 0x0000083a)
            {
              /* exiting Custom ARM code, returning to BUS Driver control */
            }
            else
            {
  #if 0  /* uncomment this for testing */
              uint32_t r0 = read_register(t, 0);
              uint32_t r1 = read_register(t, 1);
              uint32_t r2 = read_register(t, 2);
              uint32_t r3 = read_register(t, 3);
              uint32_t r4 = read_register(t, 4);
  #endif
              t->callback(t->callback_data, 255, 0, 0);
            }

            break;
          }

          case THUMB_CONFIGURE_CDF: {
            /* this subroutine interface is used in the CDF driver, */
            /* it starts at address 0x000006e0 */
            /* _SetNote: */
            /*   ldr     r4, =NoteStore */
            /*   bx      r4   // bx instruction at 0x000006e2 */
            /* _ResetWave: */
            /*   ldr     r4, =ResetWaveStore */
            /*   bx      r4   // bx instruction at 0x000006e6 */
            /* _GetWavePtr: */
            /*   ldr     r4, =WavePtrFetch */
            /*   bx      r4   // bx instruction at 0x000006ea */
            /* _SetWaveSize: */
            /*   ldr     r4, =WaveSizeStore */
            /*   bx      r4   // bx instruction at 0x000006ee */

            /* address to test for is + 4 due to pipelining */
            static const uint32_t
                CDF_SetNote      = (0x000006e2 + 4),
                CDF_ResetWave    = (0x000006e6 + 4),
                CDF_GetWavePtr   = (0x000006ea + 4),
                CDF_SetWaveSize  = (0x000006ee + 4);

            if      (pc == CDF_SetNote)
            {
              t->callback(t->callback_data, 0, read_register(t, 2), read_register(t, 3));
              handled = true;
            }
            else if (pc == CDF_ResetWave)
            {
              t->callback(t->callback_data, 1, read_register(t, 2), 0);
              handled = true;
            }
            else if (pc == CDF_GetWavePtr)
            {
              write_register(t, 2, t->callback(t->callback_data, 2, read_register(t, 2), 0), true);
              handled = true;
            }
            else if (pc == CDF_SetWaveSize)
            {
              t->callback(t->callback_data, 3, read_register(t, 2), read_register(t, 3));
              handled = true;
            }
            else if (pc == 0x0000083a)
            {
              /* exiting Custom ARM code, returning to CDF Driver control */
            }
            else
            {
            #if 0  /* uncomment this for testing */
              uint32_t r0 = read_register(t, 0);
              uint32_t r1 = read_register(t, 1);
              uint32_t r2 = read_register(t, 2);
              uint32_t r3 = read_register(t, 3);
              uint32_t r4 = read_register(t, 4);
            #endif
              t->callback(t->callback_data, 255, 0, 0);
            }

            break;
          }

          case THUMB_CONFIGURE_CDF1:
          case THUMB_CONFIGURE_CDFJ:
          case THUMB_CONFIGURE_CDFJPLUS: {
            /* this subroutine interface is used in the CDF driver, */
            /* it starts at address 0x00000750 */
            /* _SetNote: */
            /*   ldr     r4, =NoteStore */
            /*   bx      r4   // bx instruction at 0x000006e2 */
            /* _ResetWave: */
            /*   ldr     r4, =ResetWaveStore */
            /*   bx      r4   // bx instruction at 0x000006e6 */
            /* _GetWavePtr: */
            /*   ldr     r4, =WavePtrFetch */
            /*   bx      r4   // bx instruction at 0x000006ea */
            /* _SetWaveSize: */
            /*   ldr     r4, =WaveSizeStore */
            /*   bx      r4   // bx instruction at 0x000006ee */

            /* address to test for is + 4 due to pipelining */
            static const uint32_t
                CDF1_SetNote     = (0x00000752 + 4),
                CDF1_ResetWave   = (0x00000756 + 4),
                CDF1_GetWavePtr  = (0x0000075a + 4),
                CDF1_SetWaveSize = (0x0000075e + 4);

            if      (pc == CDF1_SetNote)
            {
              t->callback(t->callback_data, 0, read_register(t, 2), read_register(t, 3));
              /* approximated cycles */
              INC_ARM_CYCLES(t->flash_cycles + 1);     /* this instruction */
              INC_ARM_CYCLES(6);                    /* ARM code NoteStore */
              INC_ARM_CYCLES(2 + t->flash_cycles + 2); /* ARM code ReturnC */
              handled = true;
            }
            else if (pc == CDF1_ResetWave)
            {
              t->callback(t->callback_data, 1, read_register(t, 2), 0);
              /* approximated cycles */
              INC_ARM_CYCLES(t->flash_cycles + 1);     /* this instruction */
              INC_ARM_CYCLES(6 + t->flash_cycles + 2); /* ARM code ResetWaveStore */
              INC_ARM_CYCLES(2 + t->flash_cycles + 2); /* ARM code ReturnC */
              handled = true;
            }
            else if (pc == CDF1_GetWavePtr)
            {
              write_register(t, 2, t->callback(t->callback_data, 2, read_register(t, 2), 0), true);
              /* approximated cycles */
              INC_ARM_CYCLES(t->flash_cycles + 1);     /* this instruction */
              INC_ARM_CYCLES(6 + t->flash_cycles + 2); /* ARM code WavePtrFetch */
              INC_ARM_CYCLES(2 + t->flash_cycles + 2); /* ARM code ReturnC */
              handled = true;
            }
            else if (pc == CDF1_SetWaveSize)
            {
              t->callback(t->callback_data, 3, read_register(t, 2), read_register(t, 3));
              /* approximated cycles */
              INC_ARM_CYCLES(t->flash_cycles + 1);           /* this instruction */
              INC_ARM_CYCLES(18 + t->flash_cycles * 3 + 2);  /* ARM code WaveSizeStore */
              INC_ARM_CYCLES(2 + t->flash_cycles + 2);       /* ARM code ReturnC */
              handled = true;
            }
            else if (pc == 0x0000083a)
            {
              /* exiting Custom ARM code, returning to CDFJ Driver control */
            }
            else
            {
  #if 0  /* uncomment this for testing */
              uint32_t r0 = read_register(t, 0);
              uint32_t r1 = read_register(t, 1);
              uint32_t r2 = read_register(t, 2);
              uint32_t r3 = read_register(t, 3);
              uint32_t r4 = read_register(t, 4);
  #endif
              t->callback(t->callback_data, 255, 0, 0);
            }

            break;
          }

          case THUMB_CONFIGURE_DPCPLUS:
            /* no 32-bit subroutines in DPC+ */
            break;
        }

        if (handled)
        {
          rc = read_register(t, 14); /* lr */
          rc += 2;
          /* rc &= ~1; */
          write_register(t, 15, rc, true);
          /* t->total_cycles += 100; // just a wild guess */
          return 0;
        }
        return 1;
      }
    }

    /* CMN */
    case OP_CMN: {
      rn = (inst >> 0) & 0x7;
      rm = (inst >> 3) & 0x7;
      DO_DISS((t, "cmns r%u,r%u\n", (unsigned)(rn), (unsigned)(rm)));
      ra = read_register(t, rn);
      rb = read_register(t, rm);
      rc = ra + rb;
      do_znflags(rc);
      do_cvflag(t, ra, rb, 0);
      return 0;
    }

    /* CMP(1) compare immediate */
    case OP_CMP1: {
      rb = (inst >> 0) & 0xFF;
      rn = (inst >> 8) & 0x07;
      DO_DISS((t, "cmp r%u,#0x%02x\n", (unsigned)(rn), (unsigned)(rb)));
      ra = read_register(t, rn);
      rc = ra - rb;
      /* fprintf(stderr,"0x%08X 0x%08X\n",ra,rb); */
      do_znflags(rc);
      do_cvflag(t, ra, ~rb, 1);
      return 0;
    }

    /* CMP(2) compare register */
    case OP_CMP2: {
      rn = (inst >> 0) & 0x7;
      rm = (inst >> 3) & 0x7;
      DO_DISS((t, "cmps r%u,r%u\n", (unsigned)(rn), (unsigned)(rm)));
      ra = read_register(t, rn);
      rb = read_register(t, rm);
      rc = ra - rb;
      /* fprintf(stderr,"0x%08X 0x%08X\n",ra,rb); */
      do_znflags(rc);
      do_cvflag(t, ra, ~rb, 1);
      return 0;
    }

    /* CMP(3) compare high register */
    case OP_CMP3: {
      if(((inst >> 6) & 3) == 0x0)
      {
        /* UNPREDICTABLE */
      }
      rn = (inst >> 0) & 0x7;
      rn |= (inst >> 4) & 0x8;
      if(rn == 0xF)
      {
        /* UNPREDICTABLE */
      }
      rm = (inst >> 3) & 0xF;
      DO_DISS((t, "cmps r%u,r%u\n", (unsigned)(rn), (unsigned)(rm)));
      ra = read_register(t, rn);
      rb = read_register(t, rm);
      rc = ra - rb;
      do_znflags(rc);
      do_cvflag(t, ra, ~rb, 1);
      return 0;
    }

#ifndef UNSAFE_OPTIMIZATIONS
    /* CPS */
    case OP_CPS: {
      DO_DISS((t, "cps TODO\n"));
      return 1;
    }
#endif

    /* CPY copy high register */
    case OP_CPY: {
      /* same as mov except you can use both low registers */
      /* going to let mov handle high registers */
      rd = (inst >> 0) & 0x7;
      rm = (inst >> 3) & 0x7;
      DO_DISS((t, "cpy r%u,r%u\n", (unsigned)(rd), (unsigned)(rm)));
      rc = read_register(t, rm);
      write_register(t, rd, rc, true);
      return 0;
    }

    /* EOR */
    case OP_EOR: {
      rd = (inst >> 0) & 0x7;
      rm = (inst >> 3) & 0x7;
      DO_DISS((t, "eors r%u,r%u\n", (unsigned)(rd), (unsigned)(rm)));
      ra = read_register(t, rd);
      rb = read_register(t, rm);
      rc = ra ^ rb;
      write_register(t, rd, rc, true);
      do_znflags(rc);
      return 0;
    }

    /* LDMIA */
    case OP_LDMIA: {
      rn = (inst >> 8) & 0x7;
    #if defined(THUMB_DISS)
      thumb_trace(t, "ldmia r%u!,{", (unsigned)(rn));
      for(ra=0,rb=0x01,rc=0;rb;rb=(rb<<1)&0xFF,++ra)
      {
        if(inst&rb)
        {
          if(rc) thumb_trace(t, ",");
          thumb_trace(t, "r%u", (unsigned)(ra));
          rc++;
        }
      }
      thumb_trace(t, "}\n");
    #endif
      first = true;

      sp = read_register(t, rn);
      for(ra = 0, rb = 0x01; rb; rb = (rb << 1) & 0xFF, ++ra)
      {
        if(inst & rb)
        {
          write_register(t, ra, read32(t, sp), true);
          if(first)
          {
            INC_N_CYCLES(sp, ACCESS_DATA);
            first = false;
          }
          else
          {
            INC_S_CYCLES(sp, ACCESS_DATA);
          }
          sp += 4;
        }
      }
      INC_I_CYCLES; /* Note: destination PC not possible, see pop instead */
      /* there is a write back exception. */
      if((inst & (1 << rn)) == 0)
        write_register(t, rn, sp, true);
      return 0;
    }

    /* LDR(1) two register immediate */
    case OP_LDR1: {
      rd = (inst >> 0) & 0x07;
      rn = (inst >> 3) & 0x07;
      rb = (inst >> 6) & 0x1F;
      rb <<= 2;
      DO_DISS((t, "ldr r%u,[r%u,#0x%02x]\n", (unsigned)(rd), (unsigned)(rn), (unsigned)(rb)));
      rb = read_register(t, rn) + rb;
      rc = read32(t, rb);
      write_register(t, rd, rc, true);
      INC_LDR_CYCLES;
      return 0;
    }

    /* LDR(2) three register */
    case OP_LDR2: {
      rd = (inst >> 0) & 0x7;
      rn = (inst >> 3) & 0x7;
      rm = (inst >> 6) & 0x7;
      DO_DISS((t, "ldr r%u,[r%u,r]\n", (unsigned)(rd), (unsigned)(rn)));
      rb = read_register(t, rn) + read_register(t, rm);
      rc = read32(t, rb);
      write_register(t, rd, rc, true);
      INC_LDR_CYCLES;
      return 0;
    }

    /* LDR(3) */
    case OP_LDR3: {
      rb = (inst >> 0) & 0xFF;
      rd = (inst >> 8) & 0x07;
      rb <<= 2;
      DO_DISS((t, "ldr r%u,[PC+#0x%02x] ", (unsigned)(rd), (unsigned)(rb)));
      ra = read_register(t, 15);
      ra &= ~3;
      rb += ra;
      DO_DISS((t, ";@ 0x%02x\n", (unsigned)(rb)));
      rc = read32(t, rb);
      write_register(t, rd, rc, true);
      INC_LDR_CYCLES;
      return 0;
    }

    /* LDR(4) */
    case OP_LDR4: {
      rb = (inst >> 0) & 0xFF;
      rd = (inst >> 8) & 0x07;
      rb <<= 2;
      DO_DISS((t, "ldr r%u,[SP+#0x%02x]\n", (unsigned)(rd), (unsigned)(rb)));
      ra = read_register(t, 13);
      /* ra&=~3; */
      rb += ra;
      rc = read32(t, rb);
      write_register(t, rd, rc, true);
      INC_LDR_CYCLES;
      return 0;
    }

    /* LDRB(1) */
    case OP_LDRB1: {
      rd = (inst >> 0) & 0x07;
      rn = (inst >> 3) & 0x07;
      rb = (inst >> 6) & 0x1F;
      DO_DISS((t, "ldrb r%u,[r%u,#0x%02x]\n", (unsigned)(rd), (unsigned)(rn), (unsigned)(rb)));
      rb = read_register(t, rn) + rb;
#ifndef UNSAFE_OPTIMIZATIONS
      rc = read16(t, rb & (~1U));
#else
      rc = read16(t, rb);
#endif
      if(rb & 1)
      {
        rc >>= 8;
      }
      else
      {
      }
      write_register(t, rd, rc & 0xFF, true);
      INC_LDRB_CYCLES;
      return 0;
    }

    /* LDRB(2) */
    case OP_LDRB2: {
      rd = (inst >> 0) & 0x7;
      rn = (inst >> 3) & 0x7;
      rm = (inst >> 6) & 0x7;
      DO_DISS((t, "ldrb r%u,[r%u,r%u]\n", (unsigned)(rd), (unsigned)(rn), (unsigned)(rm)));
      rb = read_register(t, rn) + read_register(t, rm);
#ifndef UNSAFE_OPTIMIZATIONS
      rc = read16(t, rb & (~1U));
#else
      rc = read16(t, rb);
#endif
      if(rb & 1)
      {
        rc >>= 8;
      }
      write_register(t, rd, rc & 0xFF, true);
      INC_LDRB_CYCLES;
      return 0;
    }

    /* LDRH(1) */
    case OP_LDRH1: {
      rd = (inst >> 0) & 0x07;
      rn = (inst >> 3) & 0x07;
      rb = (inst >> 6) & 0x1F;
      rb <<= 1;
      DO_DISS((t, "ldrh r%u,[r%u,#0x%02x]\n", (unsigned)(rd), (unsigned)(rn), (unsigned)(rb)));
      rb = read_register(t, rn) + rb;
      rc = read16(t, rb);
      write_register(t, rd, rc & 0xFFFF, true);
      INC_LDR_CYCLES;
      return 0;
    }

    /* LDRH(2) */
    case OP_LDRH2: {
      rd = (inst >> 0) & 0x7;
      rn = (inst >> 3) & 0x7;
      rm = (inst >> 6) & 0x7;
      DO_DISS((t, "ldrh r%u,[r%u,r%u]\n", (unsigned)(rd), (unsigned)(rn), (unsigned)(rm)));
      rb = read_register(t, rn) + read_register(t, rm);
      rc = read16(t, rb);
      write_register(t, rd, rc & 0xFFFF, true);
      INC_LDR_CYCLES;
      return 0;
    }

    /* LDRSB */
    case OP_LDRSB: {
      rd = (inst >> 0) & 0x7;
      rn = (inst >> 3) & 0x7;
      rm = (inst >> 6) & 0x7;
      DO_DISS((t, "ldrsb r%u,[r%u,r%u]\n", (unsigned)(rd), (unsigned)(rn), (unsigned)(rm)));
      rb = read_register(t, rn) + read_register(t, rm);
#ifndef UNSAFE_OPTIMIZATIONS
      rc = read16(t, rb & (~1U));
#else
      rc = read16(t, rb);
#endif
      if(rb & 1)
      {
        rc >>= 8;
      }
      rc &= 0xFF;
      if(rc & 0x80)
        rc |= ((~0U) << 8);
      write_register(t, rd, rc, true);
      INC_LDRB_CYCLES;
      return 0;
    }

    /* LDRSH */
    case OP_LDRSH: {
      rd = (inst >> 0) & 0x7;
      rn = (inst >> 3) & 0x7;
      rm = (inst >> 6) & 0x7;
      DO_DISS((t, "ldrsh r%u,[r%u,r%u]\n", (unsigned)(rd), (unsigned)(rn), (unsigned)(rm)));
      rb = read_register(t, rn) + read_register(t, rm);
      rc = read16(t, rb);
      rc &= 0xFFFF;
      if(rc & 0x8000)
        rc |= ((~0U) << 16);
      write_register(t, rd, rc, true);
      INC_LDR_CYCLES;
      return 0;
    }

    /* LSL(1) */
    case OP_LSL1: {
      rd = (inst >> 0) & 0x07;
      rm = (inst >> 3) & 0x07;
      rb = (inst >> 6) & 0x1F;
      DO_DISS((t, "lsls r%u,r%u,#0x%02x\n", (unsigned)(rd), (unsigned)(rm), (unsigned)(rb)));
      rc = read_register(t, rm);
      if(rb == 0)
      {
        /* if immed_5 == 0 */
        /* C unaffected */
        /* result not shifted */
      }
      else
      {
        /* else immed_5 > 0 */
        do_cflag_bit(rc & (1u << (32-rb)));
        rc <<= rb;
      }
      write_register(t, rd, rc, true);
      do_znflags(rc);
      INC_SHIFT_CYCLES;
      return 0;
    }

    /* LSL(2) two register */
    case OP_LSL2: {
      rd = (inst >> 0) & 0x07;
      rs = (inst >> 3) & 0x07;
      DO_DISS((t, "lsls r%u,r%u\n", (unsigned)(rd), (unsigned)(rs)));
      rc = read_register(t, rd);
      rb = read_register(t, rs);
      rb &= 0xFF;
      if(rb == 0)
      {
      }
      else if(rb < 32)
      {
        do_cflag_bit(rc & (1u << (32-rb)));
        rc <<= rb;
      }
      else if(rb == 32)
      {
        do_cflag_bit(rc & 1);
        rc = 0;
      }
      else
      {
        do_cflag_bit(0);
        rc = 0;
      }
      write_register(t, rd, rc, true);
      do_znflags(rc);
      INC_SHIFT_CYCLES;
      return 0;
    }

    /* LSR(1) two register immediate */
    case OP_LSR1: {
      rd = (inst >> 0) & 0x07;
      rm = (inst >> 3) & 0x07;
      rb = (inst >> 6) & 0x1F;
      DO_DISS((t, "lsrs r%u,r%u,#0x%02x\n", (unsigned)(rd), (unsigned)(rm), (unsigned)(rb)));
      rc = read_register(t, rm);
      if(rb == 0)
      {
        do_cflag_bit(rc & 0x80000000);
        rc = 0;
      }
      else
      {
        do_cflag_bit(rc & (1u << (rb-1)));
        rc >>= rb;
      }
      write_register(t, rd, rc, true);
      do_znflags(rc);
      INC_SHIFT_CYCLES;
      return 0;
    }

    /* LSR(2) two register */
    case OP_LSR2: {
      rd = (inst >> 0) & 0x07;
      rs = (inst >> 3) & 0x07;
      DO_DISS((t, "lsrs r%u,r%u\n", (unsigned)(rd), (unsigned)(rs)));
      rc = read_register(t, rd);
      rb = read_register(t, rs);
      rb &= 0xFF;
      if(rb == 0)
      {
      }
      else if(rb < 32)
      {
        do_cflag_bit(rc & (1u << (rb-1)));
        rc >>= rb;
      }
      else if(rb == 32)
      {
        do_cflag_bit(rc & 0x80000000);
        rc = 0;
      }
      else
      {
        do_cflag_bit(0);
        rc = 0;
      }
      write_register(t, rd, rc, true);
      do_znflags(rc);
      INC_SHIFT_CYCLES;
      return 0;
    }

    /* MOV(1) immediate */
    case OP_MOV1: {
      rb = (inst >> 0) & 0xFF;
      rd = (inst >> 8) & 0x07;
      DO_DISS((t, "movs r%u,#0x%02x\n", (unsigned)(rd), (unsigned)(rb)));
      write_register(t, rd, rb, true);
      do_znflags(rb);
      return 0;
    }

    /* MOV(2) two low registers */
    case OP_MOV2: {
      rd = (inst >> 0) & 7;
      rn = (inst >> 3) & 7;
      DO_DISS((t, "movs r%u,r%u\n", (unsigned)(rd), (unsigned)(rn)));
      rc = read_register(t, rn);
      /* fprintf(stderr,"0x%08X\n",rc); */
      write_register(t, rd, rc, true);
      do_znflags(rc);
      do_cflag_bit(0);
      do_vflag_bit(0);
      return 0;
    }

    /* MOV(3) */
    case OP_MOV3: {
      rd  = (inst >> 0) & 0x7;
      rd |= (inst >> 4) & 0x8;
      rm  = (inst >> 3) & 0xF;
      DO_DISS((t, "mov r%u,r%u\n", (unsigned)(rd), (unsigned)(rm)));
      rc = read_register(t, rm);
      if((rd == 14) && (rm == 15))
      {
        /* printf("mov lr,pc warning 0x%08X\n",pc-2); */
        /* rc|=1; */
      }
      if(rd == 15)
      {
        /* rc &= ~1; //write_register may do this as well */
        rc += 2;  /* The program counter is special */
      }
      write_register(t, rd, rc, true);
      return 0;
    }

    /* MUL */
    case OP_MUL: {
      rd = (inst >> 0) & 0x7;
      rm = (inst >> 3) & 0x7;
      DO_DISS((t, "muls r%u,r%u\n", (unsigned)(rd), (unsigned)(rm)));
      ra = read_register(t, rd);
      rb = read_register(t, rm);
      rc = ra * rb;
      write_register(t, rd, rc, true);
      do_znflags(rc);
      return 0;
    }

    /* MVN */
    case OP_MVN: {
      rd = (inst >> 0) & 0x7;
      rm = (inst >> 3) & 0x7;
      DO_DISS((t, "mvns r%u,r%u\n", (unsigned)(rd), (unsigned)(rm)));
      ra = read_register(t, rm);
      rc = (~ra);
      write_register(t, rd, rc, true);
      do_znflags(rc);
      return 0;
    }

    /* NEG */
    case OP_NEG: {
      rd = (inst >> 0) & 0x7;
      rm = (inst >> 3) & 0x7;
      DO_DISS((t, "negs r%u,r%u\n", (unsigned)(rd), (unsigned)(rm)));
      ra = read_register(t, rm);
      rc = 0 - ra;
      write_register(t, rd, rc, true);
      do_znflags(rc);
      do_cvflag(t, 0, ~ra, 1);
      return 0;
    }

    /* ORR */
    case OP_ORR: {
      rd = (inst >> 0) & 0x7;
      rm = (inst >> 3) & 0x7;
      DO_DISS((t, "orrs r%u,r%u\n", (unsigned)(rd), (unsigned)(rm)));
      ra = read_register(t, rd);
      rb = read_register(t, rm);
      rc = ra | rb;
      write_register(t, rd, rc, true);
      do_znflags(rc);
      return 0;
    }

    /* POP */
    case OP_POP: {
    #if defined(THUMB_DISS)
      thumb_trace(t, "pop {");
      for(ra=0,rb=0x01,rc=0;rb;rb=(rb<<1)&0xFF,++ra)
      {
        if(inst&rb)
        {
          if(rc) thumb_trace(t, ",");
          thumb_trace(t, "r%u", (unsigned)(ra));
          rc++;
        }
      }
      if(inst&0x100)
      {
        if(rc) thumb_trace(t, ",");
        thumb_trace(t, "pc");
      }
      thumb_trace(t, "}\n");
    #endif
      first = true;

      sp = read_register(t, 13);
      for(ra = 0, rb = 0x01; rb; rb = (rb << 1) & 0xFF, ++ra)
      {
        if(inst & rb)
        {
          write_register(t, ra, read32(t, sp), true);
          if(first)
          {
            INC_N_CYCLES(sp, ACCESS_DATA);
            first = false;
          }
          else
          {
            INC_S_CYCLES(sp, ACCESS_DATA);
          }
          sp += 4;
        }
      }
      INC_I_CYCLES; /* ??? (copied from ldmia) */
      if(inst & 0x100)
      {
        rc = read32(t, sp);
        if(first)
        {
          INC_N_CYCLES(sp, ACCESS_DATA);
        }
        else
        {
          INC_S_CYCLES(sp, ACCESS_DATA);
        }
        rc += 2;
        write_register(t, 15, rc, true);
        sp += 4;
      }
      write_register(t, 13, sp, true);
      return 0;
    }

    /* PUSH */
    case OP_PUSH: {
    #if defined(THUMB_DISS)
      thumb_trace(t, "push {");
      for(ra=0,rb=0x01,rc=0;rb;rb=(rb<<1)&0xFF,++ra)
      {
        if(inst&rb)
        {
          if(rc) thumb_trace(t, ",");
          thumb_trace(t, "r%u", (unsigned)(ra));
          rc++;
        }
      }
      if(inst&0x100)
      {
        if(rc) thumb_trace(t, ",");
        thumb_trace(t, "lr");
      }
      thumb_trace(t, "}\n");
    #endif

      sp = read_register(t, 13);
      /* fprintf(stderr,"sp 0x%08X\n",sp); */
      for(ra = 0, rb = 0x01, rc = 0; rb; rb = (rb << 1) & 0xFF, ++ra)
      {
        if(inst & rb)
        {
          ++rc;
        }
      }
      if(inst & 0x100) ++rc;
      rc <<= 2;
      sp -= rc;
      first = true;

      rd = sp;
      for(ra = 0, rb = 0x01; rb; rb = (rb << 1) & 0xFF, ++ra)
      {
        if(inst & rb)
        {
          write32(t, rd, read_register(t, ra));
          if(first)
          {
            INC_N_CYCLES(rd, ACCESS_DATA);
            first = false;
          }
          else
          {
            INC_S_CYCLES(rd, ACCESS_DATA);
          }
          rd += 4;
        }
      }
      if(inst & 0x100)
      {
        rc = read_register(t, 14);
        write32(t, rd, rc);
        if(first)
        {
          INC_N_CYCLES(rd, ACCESS_DATA);
        }
        else
        {
          INC_S_CYCLES(rd, ACCESS_DATA);
        }
        if((rc & 1) == 0)
        {
          /* FIXME fprintf(stderr,"push {lr} with an ARM address pc 0x%08X popped 0x%08X\n",pc,rc); */
        }
      }
      write_register(t, 13, sp, true);
      FETCH_TYPE_N; /* ??? (copied from stmia) */
      return 0;
    }

    /* REV */
    case OP_REV: {
      rd = (inst >> 0) & 0x7;
      rn = (inst >> 3) & 0x7;
      DO_DISS((t, "rev r%u,r%u\n", (unsigned)(rd), (unsigned)(rn)));
      ra = read_register(t, rn);
      rc  = ((ra >>  0) & 0xFF) << 24;
      rc |= ((ra >>  8) & 0xFF) << 16;
      rc |= ((ra >> 16) & 0xFF) <<  8;
      rc |= ((ra >> 24) & 0xFF) <<  0;
      write_register(t, rd, rc, true);
      return 0;
    }

    /* REV16 */
    case OP_REV16: {
      rd = (inst >> 0) & 0x7;
      rn = (inst >> 3) & 0x7;
      DO_DISS((t, "rev16 r%u,r%u\n", (unsigned)(rd), (unsigned)(rn)));
      ra = read_register(t, rn);
      rc  = ((ra >>  0) & 0xFF) <<  8;
      rc |= ((ra >>  8) & 0xFF) <<  0;
      rc |= ((ra >> 16) & 0xFF) << 24;
      rc |= ((ra >> 24) & 0xFF) << 16;
      write_register(t, rd, rc, true);
      return 0;
    }

    /* REVSH */
    case OP_REVSH: {
      rd = (inst >> 0) & 0x7;
      rn = (inst >> 3) & 0x7;
      DO_DISS((t, "revsh r%u,r%u\n", (unsigned)(rd), (unsigned)(rn)));
      ra = read_register(t, rn);
      rc  = ((ra >> 0) & 0xFF) << 8;
      rc |= ((ra >> 8) & 0xFF) << 0;
      if(rc & 0x8000) rc |= 0xFFFF0000;
      else            rc &= 0x0000FFFF;
      write_register(t, rd, rc, true);
      return 0;
    }

    /* ROR */
    case OP_ROR: {
      rd = (inst >> 0) & 0x7;
      rs = (inst >> 3) & 0x7;
      DO_DISS((t, "rors r%u,r%u\n", (unsigned)(rd), (unsigned)(rs)));
      rc = read_register(t, rd);
      ra = read_register(t, rs);
      ra &= 0xFF;
      if(ra == 0)
      {
      }
      else
      {
        ra &= 0x1F;
        if(ra == 0)
        {
          do_cflag_bit(rc & 0x80000000);
        }
        else
        {
          do_cflag_bit(rc & (1u << (ra-1)));
          rb = rc << (32-ra);
          rc >>= ra;
          rc |= rb;
        }
      }
      write_register(t, rd, rc, true);
      do_znflags(rc);
      INC_SHIFT_CYCLES;
      return 0;
    }

    /* SBC */
    case OP_SBC: {
      rd = (inst >> 0) & 0x7;
      rm = (inst >> 3) & 0x7;
      DO_DISS((t, "sbc r%u,r%u\n", (unsigned)(rd), (unsigned)(rm)));
      ra = read_register(t, rd);
      rb = read_register(t, rm);
      rc = ra - rb;
      if(!t->c_flag) --rc;
      write_register(t, rd, rc, true);
      do_znflags(rc);
      if(t->c_flag) do_cvflag(t, ra, ~rb, 1);
      else      do_cvflag(t, ra, ~rb, 0);
      return 0;
    }

#ifndef UNSAFE_OPTIMIZATIONS
    /* SETEND */
    case OP_SETEND: {
      thumb_trace(t, "setend not implemented\n");
      return 1;
    }
#endif

    /* STMIA */
    case OP_STMIA: {
      rn = (inst >> 8) & 0x7;
    #if defined(THUMB_DISS)
      thumb_trace(t, "stmia r%u!,{", (unsigned)(rn));
      for(ra=0,rb=0x01,rc=0;rb;rb=(rb<<1)&0xFF,++ra)
      {
        if(inst & rb)
        {
          if(rc) thumb_trace(t, ",");
          thumb_trace(t, "r%u", (unsigned)(ra));
          rc++;
        }
      }
      thumb_trace(t, "}\n");
    #endif
      first = true;

      sp = read_register(t, rn);
      for(ra = 0, rb = 0x01; rb; rb = (rb << 1) & 0xFF, ++ra)
      {
        if(inst & rb)
        {
          write32(t, sp, read_register(t, ra));
          if(first)
          {
            INC_N_CYCLES(sp, ACCESS_DATA);
            first = false;
          }
          else
          {
            INC_S_CYCLES(sp, ACCESS_DATA);
          }
          sp += 4;
        }
      }
      write_register(t, rn, sp, true);
      FETCH_TYPE_N;
      return 0;
    }

    /* STR(1) */
    case OP_STR1: {
      rd = (inst >> 0) & 0x07;
      rn = (inst >> 3) & 0x07;
      rb = (inst >> 6) & 0x1F;
      rb <<= 2;
      DO_DISS((t, "str r%u,[r%u,#0x%02x]\n", (unsigned)(rd), (unsigned)(rn), (unsigned)(rb)));
      rb = read_register(t, rn) + rb;
      rc = read_register(t, rd);
      write32(t, rb, rc);
      INC_STR_CYCLES;
      return 0;
    }

    /* STR(2) */
    case OP_STR2: {
      rd = (inst >> 0) & 0x7;
      rn = (inst >> 3) & 0x7;
      rm = (inst >> 6) & 0x7;
      DO_DISS((t, "str r%u,[r%u,r%u]\n", (unsigned)(rd), (unsigned)(rn), (unsigned)(rm)));
      rb = read_register(t, rn) + read_register(t, rm);
      rc = read_register(t, rd);
      write32(t, rb, rc);
      INC_STR_CYCLES;
      return 0;
    }

    /* STR(3) */
    case OP_STR3: {
      rb = (inst >> 0) & 0xFF;
      rd = (inst >> 8) & 0x07;
      rb <<= 2;
      DO_DISS((t, "str r%u,[SP,#0x%02x]\n", (unsigned)(rd), (unsigned)(rb)));
      rb = read_register(t, 13) + rb;
      /* fprintf(stderr,"0x%08X\n",rb); */
      rc = read_register(t, rd);
      write32(t, rb, rc);
      INC_STR_CYCLES;
      return 0;
    }

    /* STRB(1) */
    case OP_STRB1: {
      rd = (inst >> 0) & 0x07;
      rn = (inst >> 3) & 0x07;
      rb = (inst >> 6) & 0x1F;
      DO_DISS((t, "strb r%u,[r%u,#0x%08x]\n", (unsigned)(rd), (unsigned)(rn), (unsigned)(rb)));
      rb = read_register(t, rn) + rb;
      rc = read_register(t, rd);
#ifndef UNSAFE_OPTIMIZATIONS
      ra = read16(t, rb & (~1U));
#else
      ra = read16(t, rb);
#endif
      if(rb & 1)
      {
        ra &= 0x00FF;
        ra |= rc << 8;
      }
      else
      {
        ra &= 0xFF00;
        ra |= rc & 0x00FF;
      }
      write16(t, rb & (~1U), ra & 0xFFFF);
      INC_STRB_CYCLES;
      return 0;
    }

    /* STRB(2) */
    case OP_STRB2: {
      rd = (inst >> 0) & 0x7;
      rn = (inst >> 3) & 0x7;
      rm = (inst >> 6) & 0x7;
      DO_DISS((t, "strb r%u,[r%u,r%u]\n", (unsigned)(rd), (unsigned)(rn), (unsigned)(rm)));
      rb = read_register(t, rn) + read_register(t, rm);
      rc = read_register(t, rd);
#ifndef UNSAFE_OPTIMIZATIONS
      ra = read16(t, rb & (~1U));
#else
      ra = read16(t, rb);
#endif
      if(rb & 1)
      {
        ra &= 0x00FF;
        ra |= rc << 8;
      }
      else
      {
        ra &= 0xFF00;
        ra |= rc & 0x00FF;
      }
      write16(t, rb & (~1U), ra & 0xFFFF);
      INC_STRB_CYCLES;
      return 0;
    }

    /* STRH(1) */
    case OP_STRH1: {
      rd = (inst >> 0) & 0x07;
      rn = (inst >> 3) & 0x07;
      rb = (inst >> 6) & 0x1F;
      rb <<= 1;
      DO_DISS((t, "strh r%u,[r%u,#0x%02x]\n", (unsigned)(rd), (unsigned)(rn), (unsigned)(rb)));
      rb = read_register(t, rn) + rb;
      rc=  read_register(t, rd);
      write16(t, rb, rc & 0xFFFF);
      INC_STR_CYCLES;
      return 0;
    }

    /* STRH(2) */
    case OP_STRH2: {
      rd = (inst >> 0) & 0x7;
      rn = (inst >> 3) & 0x7;
      rm = (inst >> 6) & 0x7;
      DO_DISS((t, "strh r%u,[r%u,r%u]\n", (unsigned)(rd), (unsigned)(rn), (unsigned)(rm)));
      rb = read_register(t, rn) + read_register(t, rm);
      rc = read_register(t, rd);
      write16(t, rb, rc & 0xFFFF);
      INC_STR_CYCLES;
      return 0;
    }

    /* SUB(1) */
    case OP_SUB1: {
      rd = (inst >> 0) & 0x7;
      rn = (inst >> 3) & 0x7;
      rb = (inst >> 6) & 0x7;
      DO_DISS((t, "subs r%u,r%u,#0x%02x\n", (unsigned)(rd), (unsigned)(rn), (unsigned)(rb)));
      ra = read_register(t, rn);
      rc = ra - rb;
      write_register(t, rd, rc, true);
      do_znflags(rc);
      do_cvflag(t, ra, ~rb, 1);
      return 0;
    }

    /* SUB(2) */
    case OP_SUB2: {
      rb = (inst >> 0) & 0xFF;
      rd = (inst >> 8) & 0x07;
      DO_DISS((t, "subs r%u,#0x%02x\n", (unsigned)(rd), (unsigned)(rb)));
      ra = read_register(t, rd);
      rc = ra - rb;
      write_register(t, rd, rc, true);
      do_znflags(rc);
      do_cvflag(t, ra, ~rb, 1);
      return 0;
    }

    /* SUB(3) */
    case OP_SUB3: {
      rd = (inst >> 0) & 0x7;
      rn = (inst >> 3) & 0x7;
      rm = (inst >> 6) & 0x7;
      DO_DISS((t, "subs r%u,r%u,r%u\n", (unsigned)(rd), (unsigned)(rn), (unsigned)(rm)));
      ra = read_register(t, rn);
      rb = read_register(t, rm);
      rc = ra - rb;
      write_register(t, rd, rc, true);
      do_znflags(rc);
      do_cvflag(t, ra, ~rb, 1);
      return 0;
    }

    /* SUB(4) */
    case OP_SUB4: {
      rb = inst & 0x7F;
      rb <<= 2;
      DO_DISS((t, "sub SP,#0x%02x\n", (unsigned)(rb)));
      ra = read_register(t, 13);
      ra -= rb;
      write_register(t, 13, ra, true);
      return 0;
    }

    /* SWI */
    case OP_SWI: { /* never used */
/*      rb = inst & 0xFF;  // NOLINT: clang-analyzer-deadcode.DeadStores */
/*      DO_DISS((t, "swi 0x%02x\n", (unsigned)(rb))); */
/*      if(rb == 0xCC) */
/*      { */
/*        write_register(t, 0, cpsr, true); */
/*        return 0; */
/*      } */
/*      else */
/*      { */
/* #if defined(THUMB_DISS) */
/*        thumb_trace(t, "\n\nswi 0x%02x\n", (unsigned)(rb)); */
/* #endif */
          return 1;
/*      } */
    }

    /* SXTB */
    case OP_SXTB: {
      rd = (inst >> 0) & 0x7;
      rm = (inst >> 3) & 0x7;
      DO_DISS((t, "sxtb r%u,r%u\n", (unsigned)(rd), (unsigned)(rm)));
      ra = read_register(t, rm);
      rc = ra & 0xFF;
      if(rc & 0x80)
        rc |= (~0U) << 8;
      write_register(t, rd, rc, true);
      return 0;
    }

    /* SXTH */
    case OP_SXTH: {
      rd = (inst >> 0) & 0x7;
      rm = (inst >> 3) & 0x7;
      DO_DISS((t, "sxth r%u,r%u\n", (unsigned)(rd), (unsigned)(rm)));
      ra = read_register(t, rm);
      rc = ra & 0xFFFF;
      if(rc & 0x8000)
        rc |= (~0U) << 16;
      write_register(t, rd, rc, true);
      return 0;
    }

    /* TST */
    case OP_TST: {
      rn = (inst >> 0) & 0x7;
      rm = (inst >> 3) & 0x7;
      DO_DISS((t, "tst r%u,r%u\n", (unsigned)(rn), (unsigned)(rm)));
      ra = read_register(t, rn);
      rb = read_register(t, rm);
      rc = ra & rb;
      do_znflags(rc);
      return 0;
    }

    /* UXTB */
    case OP_UXTB: {
      rd = (inst >> 0) & 0x7;
      rm = (inst >> 3) & 0x7;
      DO_DISS((t, "uxtb r%u,r%u\n", (unsigned)(rd), (unsigned)(rm)));
      ra = read_register(t, rm);
      rc = ra & 0xFF;
      write_register(t, rd, rc, true);
      return 0;
    }

    /* UXTH */
    case OP_UXTH: {
      rd = (inst >> 0) & 0x7;
      rm = (inst >> 3) & 0x7;
      DO_DISS((t, "uxth r%u,r%u\n", (unsigned)(rd), (unsigned)(rm)));
      ra = read_register(t, rm);
      rc = ra & 0xFFFF;
      write_register(t, rd, rc, true);
      return 0;
    }

    /* Silence compiler */
    case OP_NUMOPS:
      break;

#ifndef UNSAFE_OPTIMIZATIONS
    case OP_INVALID:
      break;
#else
    default:
      break;
#endif
  }

#ifndef UNSAFE_OPTIMIZATIONS
  thumb_trace(t, "invalid instruction %08x %04x\n", (unsigned)(pc), (unsigned)(inst));
#endif
  return 1;
}

/* Take an instruction at 'address' of the ROM apart */
static void decode(thumb_code_t *code, uint16_t inst, uint32_t address)
{
  uint32_t list;
  uint32_t target = 0;

  code->op  = decode_instruction_word(inst, address, &target);
  code->rd  = inst & 7;
  code->rn  = (inst >> 3) & 7;
  code->rm  = (inst >> 6) & 7;
  code->imm = 0;

  switch(code->op)
  {
    case OP_ADD1:
    case OP_SUB1:
      code->imm = code->rm;
      break;

    case OP_ADD2:
    case OP_SUB2:
    case OP_MOV1:
    case OP_CMP1:
      code->rd  = (inst >> 8) & 7;
      code->imm = inst & 0xFF;
      break;

    case OP_ADD5: /* relative to PC, and so always the same */
    case OP_LDR3:
      code->rd  = (inst >> 8) & 7;
      code->imm = ((address + 4) & ~(uint32_t)3) + ((inst & 0xFF) << 2);
      break;

    case OP_ADD6:
    case OP_LDR4:
    case OP_STR3:
      code->rd  = (inst >> 8) & 7;
      code->imm = (inst & 0xFF) << 2;
      break;

    case OP_ADD7:
    case OP_SUB4:
      code->imm = (inst & 0x7F) << 2;
      break;

    case OP_ADD4:
    case OP_CMP3:
    case OP_MOV3:
    case OP_BX:
    case OP_BLX2:
      code->rd |= (inst >> 4) & 8;
      code->rn  = (inst >> 3) & 15;
      break;

    case OP_ASR1:
    case OP_LSL1:
    case OP_LSR1:
    case OP_LDRB1:
    case OP_STRB1:
      code->imm = (inst >> 6) & 0x1F;
      break;

    case OP_LDRH1:
    case OP_STRH1:
      code->imm = ((inst >> 6) & 0x1F) << 1;
      break;

    case OP_LDR1:
    case OP_STR1:
      code->imm = ((inst >> 6) & 0x1F) << 2;
      break;

    case OP_BL:
      code->imm = inst & 0x7FF;
      if(code->imm & 0x400)
        code->imm |= ~(uint32_t)0x7FF;
      code->imm = (code->imm << 12) + address + 4;
      break;

    case OP_BLX_THUMB:
      code->imm = ((inst & 0x7FF) << 1) + 2;
      break;

    case OP_LDMIA:
    case OP_STMIA:
    case OP_POP:
    case OP_PUSH:
      code->rn  = (inst >> 8) & 7;
      code->imm = inst & (code->op == OP_POP || code->op == OP_PUSH ? 0x1FF : 0xFF);
      code->rm  = 0;
      for(list = code->imm; list; list >>= 1)
        code->rm += list & 1;
      break;

    default:
      code->imm = target;
      break;
  }
}

#if !defined(UNSAFE_OPTIMIZATIONS) && !defined(THUMB_CYCLE_COUNT) && !defined(THUMB_DBUG) && \
    !defined(THUMB_DISS) && !defined(THUMB_STATS) && !defined(COUNT_OPS)
/* Run the program until it returns. As long as it runs from ROM and works with its
   memory, PC and the flags stay out of 't'. All else is left to thumb_execute(), which
   does the instruction from the start. */
static void run_program(thumbulator_t *t)
{
  uint32_t c  = 0;
  uint32_t v  = 0;
  uint32_t zn = 0;
  uint32_t ra, rb, rc;
  uint32_t next;
  const thumb_code_t *code;
  uint32_t *r                     = t->reg_norm;
  uint16_t *ram                   = t->ram;
  const uint16_t *rom             = t->rom;
  const thumb_code_t *const start = t->code;
  const uint32_t rom_start        = t->rom_start;
  const uint32_t rom_size         = t->rom_size;
  const uint32_t ram_start        = t->ram_start;
  const uint32_t ram_size         = t->ram_size;
  /* way more than would otherwise be possible */
  uint32_t left                   = 500002;

/* What PC reads as */
#define PC          ((uint32_t)(code - start) * 2 + 4)
/* 'v' has the flag in its highest bit, and 'c' is 0 or 1 */
#define FLAGS_ADD(a, b) \
  zn = rc; \
  c  = rc < (a); \
  v  = ((a) ^ rc) & ((b) ^ rc)
#define FLAGS_SUB(a, b) \
  zn = rc; \
  c  = (a) >= (b); \
  v  = ((a) ^ (b)) & ((a) ^ rc)
#define GO_TO(value) \
  { \
    next = (value) & ~(uint32_t)1; \
    if(next - 2 >= rom_size) \
      goto outside; \
    code = start + ((next - 2) >> 1); \
    continue; \
  }
#define GO_IF(condition) \
  if(condition) \
    GO_TO(code->imm) \
  break

/* For so many bytes from 'address', which leave the sum below 4 GB */
#define RAM_OFFSET(address) ((address) - 0x40000000)
#define LOAD16(address) \
  if(RAM_OFFSET(address) < ram_size && !((address) & 1)) \
    rc = CONV_RAMROM(ram[RAM_OFFSET(address) >> 1]); \
  else if((address) - rom_start < rom_size - rom_start && !((address) & 1)) \
    rc = CONV_RAMROM(rom[(address) >> 1]); \
  else \
    goto unusual
#define WORD_AT(data) \
  ((uint32_t)(CONV_RAMROM((data)[0])) | (uint32_t)(CONV_RAMROM((data)[1])) << 16)
#define LOAD32(address) \
  if(RAM_OFFSET(address) < ram_size && !((address) & 3)) \
    r[code->rd] = WORD_AT(ram + (RAM_OFFSET(address) >> 1)); \
  else if((address) - rom_start < rom_size - rom_start && !((address) & 3)) \
    r[code->rd] = WORD_AT(rom + ((address) >> 1)); \
  else \
    goto unusual
#define IS_WRITABLE(address, align) \
  (RAM_OFFSET(address) - ram_start < ram_size - ram_start && !((address) & (align)))
#define PUT_WORD(data, value) \
  (data)[0] = (uint16_t)(CONV_DATA(value)); \
  (data)[1] = (uint16_t)(CONV_DATA((value) >> 16))
#define STORE32(address) \
  if(!IS_WRITABLE(address, 3)) \
    goto unusual; \
  PUT_WORD(ram + (RAM_OFFSET(address) >> 1), r[code->rd])
#define STORE16(address) \
  if(!IS_WRITABLE(address, 1)) \
    goto unusual; \
  ram[RAM_OFFSET(address) >> 1] = (uint16_t)(CONV_DATA(r[code->rd]))
#define STORE8(address) \
  { \
    uint32_t at = RAM_OFFSET(address) >> 1; \
    if(!IS_WRITABLE(address, 0)) \
      goto unusual; \
    rc      = CONV_RAMROM(ram[at]); \
    rc      = (address) & 1 ? (rc & 0x00FF) | (r[code->rd] & 0xFF) << 8 \
                            : (rc & 0xFF00) | (r[code->rd] & 0xFF); \
    ram[at] = (uint16_t)(CONV_DATA(rc)); \
  }

  next = r[15];
  goto outside;

  for(;;)
  {
    if(!--left)
    {
      next = PC - 2;
      goto endless;
    }

    switch(code->op)
    {
      /* Sums */
      case OP_ADC:
        ra          = r[code->rd];
        rb          = r[code->rn];
        rc          = ra + rb + c;
        zn          = rc;
        c           = ((ra & rb) | ((ra | rb) & ~rc)) >> 31;
        v           = (ra ^ rc) & (rb ^ rc);
        r[code->rd] = rc;
        break;
      case OP_SBC:
        ra          = r[code->rd];
        rb          = ~r[code->rn];
        rc          = ra + rb + c;
        zn          = rc;
        c           = ((ra & rb) | ((ra | rb) & ~rc)) >> 31;
        v           = (ra ^ rc) & (rb ^ rc);
        r[code->rd] = rc;
        break;
      case OP_ADD1:
        ra = r[code->rn];
        rc = ra + code->imm;
        FLAGS_ADD(ra, code->imm);
        r[code->rd] = rc;
        break;
      case OP_ADD2:
        ra = r[code->rd];
        rc = ra + code->imm;
        FLAGS_ADD(ra, code->imm);
        r[code->rd] = rc;
        break;
      case OP_ADD3:
        ra = r[code->rn];
        rb = r[code->rm];
        rc = ra + rb;
        FLAGS_ADD(ra, rb);
        r[code->rd] = rc;
        break;
      case OP_ADD4:
        r[15] = PC;
        rc    = r[code->rd] + r[code->rn];
        if(code->rd == 15)
        {
          if(!(rc & 1))
            goto unusual;
          GO_TO(rc + 2)
        }
        r[code->rd] = rc;
        break;
      case OP_ADD5:
        r[code->rd] = code->imm;
        break;
      case OP_ADD6:
        r[code->rd] = r[13] + code->imm;
        break;
      case OP_ADD7:
        r[13] += code->imm;
        break;
      case OP_SUB1:
        ra = r[code->rn];
        rc = ra - code->imm;
        FLAGS_SUB(ra, code->imm);
        r[code->rd] = rc;
        break;
      case OP_SUB2:
        ra = r[code->rd];
        rc = ra - code->imm;
        FLAGS_SUB(ra, code->imm);
        r[code->rd] = rc;
        break;
      case OP_SUB3:
        ra = r[code->rn];
        rb = r[code->rm];
        rc = ra - rb;
        FLAGS_SUB(ra, rb);
        r[code->rd] = rc;
        break;
      case OP_SUB4:
        r[13] -= code->imm;
        break;
      case OP_NEG:
        rb = r[code->rn];
        rc = 0 - rb;
        FLAGS_SUB(0, rb);
        r[code->rd] = rc;
        break;
      case OP_MUL:
        zn = r[code->rd] *= r[code->rn];
        break;

      /* Comparisons */
      case OP_CMN:
        ra = r[code->rd];
        rb = r[code->rn];
        rc = ra + rb;
        FLAGS_ADD(ra, rb);
        break;
      case OP_CMP1:
        ra = r[code->rd];
        rc = ra - code->imm;
        FLAGS_SUB(ra, code->imm);
        break;
      case OP_CMP3:
        r[15] = PC;
        /* fall through */
      case OP_CMP2:
        ra = r[code->rd];
        rb = r[code->rn];
        rc = ra - rb;
        FLAGS_SUB(ra, rb);
        break;
      case OP_TST:
        zn = r[code->rd] & r[code->rn];
        break;

      /* Bits */
      case OP_AND:
        zn = r[code->rd] &= r[code->rn];
        break;
      case OP_BIC:
        zn = r[code->rd] &= ~r[code->rn];
        break;
      case OP_EOR:
        zn = r[code->rd] ^= r[code->rn];
        break;
      case OP_ORR:
        zn = r[code->rd] |= r[code->rn];
        break;
      case OP_MVN:
        zn = r[code->rd] = ~r[code->rn];
        break;

      /* Moves */
      case OP_MOV1:
        zn = r[code->rd] = code->imm;
        break;
      case OP_MOV2:
        zn = r[code->rd] = r[code->rn];
        c  = 0;
        v  = 0;
        break;
      case OP_MOV3:
        r[15] = PC;
        rc    = r[code->rn];
        if(code->rd == 15)
          GO_TO(rc + 2)
        r[code->rd] = rc;
        break;

      /* Shifts; a constant 0 is 32 if they go to the right */
      case OP_LSL1:
        rc = r[code->rn];
        if(code->imm)
        {
          c    = (rc >> (32 - code->imm)) & 1;
          rc <<= code->imm;
        }
        zn = r[code->rd] = rc;
        break;
      case OP_LSR1:
        rc = r[code->rn];
        if(code->imm)
        {
          c    = (rc >> (code->imm - 1)) & 1;
          rc >>= code->imm;
        }
        else
        {
          c  = rc >> 31;
          rc = 0;
        }
        zn = r[code->rd] = rc;
        break;
      case OP_ASR1:
        rc = r[code->rn];
        ra = 0 - (rc >> 31);
        if(code->imm)
        {
          c  = (rc >> (code->imm - 1)) & 1;
          rc = (rc >> code->imm) | (ra << (32 - code->imm));
        }
        else
        {
          c  = ra & 1;
          rc = ra;
        }
        zn = r[code->rd] = rc;
        break;
      case OP_LSL2:
        rc = r[code->rd];
        rb = r[code->rn] & 0xFF;
        if(rb)
        {
          c  = rb <= 32 ? (rc >> (32 - rb)) & 1 : 0;
          rc = rb < 32 ? rc << rb : 0;
        }
        zn = r[code->rd] = rc;
        break;
      case OP_LSR2:
        rc = r[code->rd];
        rb = r[code->rn] & 0xFF;
        if(rb)
        {
          c  = rb <= 32 ? (rc >> (rb - 1)) & 1 : 0;
          rc = rb < 32 ? rc >> rb : 0;
        }
        zn = r[code->rd] = rc;
        break;
      case OP_ASR2:
        rc = r[code->rd];
        rb = r[code->rn] & 0xFF;
        ra = 0 - (rc >> 31);
        if(rb >= 32)
        {
          c  = ra & 1;
          rc = ra;
        }
        else if(rb)
        {
          c  = (rc >> (rb - 1)) & 1;
          rc = (rc >> rb) | (ra << (32 - rb));
        }
        zn = r[code->rd] = rc;
        break;

      /* Branches */
      case OP_BEQ: GO_IF(!zn);
      case OP_BNE: GO_IF(zn);
      case OP_BCS: GO_IF(c);
      case OP_BCC: GO_IF(!c);
      case OP_BMI: GO_IF(zn >> 31);
      case OP_BPL: GO_IF(!(zn >> 31));
      case OP_BVS: GO_IF(v >> 31);
      case OP_BVC: GO_IF(!(v >> 31));
      case OP_BHI: GO_IF(c && zn);
      case OP_BLS: GO_IF(!c || !zn);
      case OP_BGE: GO_IF(!((zn ^ v) >> 31));
      case OP_BLT: GO_IF((zn ^ v) >> 31);
      case OP_BGT: GO_IF(zn && !((zn ^ v) >> 31));
      case OP_BLE: GO_IF(!zn || (zn ^ v) >> 31);
      case OP_B2:
        GO_TO(code->imm)
      case OP_BL:
        r[14] = code->imm;
        break;
      case OP_BLX_THUMB:
        rb    = r[14] + code->imm;
        r[14] = (PC - 2) | 1;
        GO_TO(rb)
      case OP_BX:
      case OP_BLX2:
        r[15] = PC;
        rc    = r[code->rn] + 2;
        /* To an ARM routine, or the end */
        if(!(rc & 1))
          goto unusual;
        if(code->op == OP_BLX2)
          r[14] = (PC - 2) | 1;
        GO_TO(rc)

      /* Memory */
      case OP_LDR1:
        rb = r[code->rn] + code->imm;
        LOAD32(rb);
        break;
      case OP_LDR2:
        rb = r[code->rn] + r[code->rm];
        LOAD32(rb);
        break;
      case OP_LDR3:
        LOAD32(code->imm);
        break;
      case OP_LDR4:
        rb = r[13] + code->imm;
        LOAD32(rb);
        break;
      case OP_LDRH1:
        rb = r[code->rn] + code->imm;
        LOAD16(rb);
        r[code->rd] = rc;
        break;
      case OP_LDRH2:
        rb = r[code->rn] + r[code->rm];
        LOAD16(rb);
        r[code->rd] = rc;
        break;
      case OP_LDRSH:
        rb = r[code->rn] + r[code->rm];
        LOAD16(rb);
        r[code->rd] = rc | (0 - (rc >> 15)) << 16;
        break;
      case OP_LDRB1:
        rb = r[code->rn] + code->imm;
        ra = rb & ~(uint32_t)1;
        LOAD16(ra);
        r[code->rd] = (rc >> ((rb & 1) << 3)) & 0xFF;
        break;
      case OP_LDRB2:
        rb = r[code->rn] + r[code->rm];
        ra = rb & ~(uint32_t)1;
        LOAD16(ra);
        r[code->rd] = (rc >> ((rb & 1) << 3)) & 0xFF;
        break;
      case OP_LDRSB:
        rb = r[code->rn] + r[code->rm];
        ra = rb & ~(uint32_t)1;
        LOAD16(ra);
        rc          = (rc >> ((rb & 1) << 3)) & 0xFF;
        r[code->rd] = rc | (0 - (rc >> 7)) << 8;
        break;
      case OP_STR1:
        rb = r[code->rn] + code->imm;
        STORE32(rb);
        break;
      case OP_STR2:
        rb = r[code->rn] + r[code->rm];
        STORE32(rb);
        break;
      case OP_STR3:
        rb = r[13] + code->imm;
        STORE32(rb);
        break;
      case OP_STRH1:
        rb = r[code->rn] + code->imm;
        STORE16(rb);
        break;
      case OP_STRH2:
        rb = r[code->rn] + r[code->rm];
        STORE16(rb);
        break;
      case OP_STRB1:
        rb = r[code->rn] + code->imm;
        STORE8(rb);
        break;
      case OP_STRB2:
        rb = r[code->rn] + r[code->rm];
        STORE8(rb);
        break;

      /* Lists of registers, if all of them are in the RAM */
      case OP_LDMIA:
      case OP_POP:
      {
        uint32_t list      = code->imm & 0xFF;
        const uint8_t base = code->op == OP_POP ? 13 : code->rn;
        const uint16_t *data;

        rb = r[base];
        if(RAM_OFFSET(rb) >= ram_size || (rb & 3)
              || RAM_OFFSET(rb) + code->rm * 4 > ram_size)
          goto unusual;
        data = ram + (RAM_OFFSET(rb) >> 1);
        for(ra = 0; list; list >>= 1, ra++)
          if(list & 1)
          {
            r[ra] = WORD_AT(data);
            data += 2;
          }
        rb += code->rm * 4;
        if(code->op == OP_POP)
        {
          r[13] = rb;
          if(code->imm & 0x100)
            GO_TO(WORD_AT(data) + 2)
        }
        else if(!(code->imm & (1u << base)))
          r[base] = rb;
        break;
      }
      case OP_STMIA:
      case OP_PUSH:
      {
        uint16_t *data;
        uint32_t list      = code->imm & 0xFF;
        const uint8_t base = code->op == OP_PUSH ? 13 : code->rn;

        rb = r[base];
        if(code->op == OP_PUSH)
          rb -= code->rm * 4;
        if(!IS_WRITABLE(rb, 3) || RAM_OFFSET(rb) + code->rm * 4 > ram_size)
          goto unusual;
        data = ram + (RAM_OFFSET(rb) >> 1);
        for(ra = 0; list; list >>= 1, ra++)
          if(list & 1)
          {
            PUT_WORD(data, r[ra]);
            data += 2;
          }
        if(code->imm & 0x100)
        {
          PUT_WORD(data, r[14]);
        }
        r[base] = code->op == OP_PUSH ? rb : rb + code->rm * 4;
        break;
      }

      default:
        goto unusual;
    }
    code++;
    continue;

unusual:
    next = PC - 2;
    left++;
outside:
    r[15]       = next;
    t->zn_flags = zn;
    t->c_flag   = c;
    t->v_flag   = v >> 31;
    do
    {
      if(!--left)
        goto too_many;
      if(thumb_execute(t))
        return;
      next = r[15] & ~(uint32_t)1;
    } while(next - 2 >= rom_size);

    code = start + ((next - 2) >> 1);
    zn   = t->zn_flags;
    c    = t->c_flag != 0;
    v    = t->v_flag ? 0x80000000 : 0;
  }

endless:
  r[15]       = next;
  t->zn_flags = zn;
  t->c_flag   = c;
  t->v_flag   = v >> 31;
too_many:
  thumb_abort(t, "instructions > 500000");

#undef PC
#undef FLAGS_ADD
#undef FLAGS_SUB
#undef GO_TO
#undef GO_IF
#undef RAM_OFFSET
#undef LOAD16
#undef LOAD32
#undef WORD_AT
#undef IS_WRITABLE
#undef PUT_WORD
#undef STORE32
#undef STORE16
#undef STORE8
}
#else
static void run_program(thumbulator_t *t)
{
#ifndef UNSAFE_OPTIMIZATIONS
  uint32_t left = 500000;
#endif

  while(!thumb_execute(t))
  {
#ifndef UNSAFE_OPTIMIZATIONS
    /* way more than would otherwise be possible */
    if(!left--)
      thumb_abort(t, "instructions > 500000");
#endif
  }
}
#endif

static int thumb_reset(thumbulator_t *t)
{
  memset(t->reg_norm, 0, sizeof(t->reg_norm));

  t->reg_norm[13] = t->c_stack;              /* SP */
  t->reg_norm[14] = t->c_base;               /* LR */
  t->reg_norm[15] = (t->c_start + 2) | 1;    /* PC (+2 for pipeline, lower bit for THUMB) */

  t->zn_flags = t->c_flag = t->v_flag = 0;
  t->handler_mode = false;

  t->systick_ctrl = 0x00000004;
  t->systick_reload = 0x00000000;
  t->systick_count = 0x00000000;
  t->systick_calibrate = 0x00ABCDEF;

  /* fxq: don't care about below so much (maybe to guess timing???) */
#ifndef UNSAFE_OPTIMIZATIONS
  t->status_length = 0;
  t->status_msg[0] = '\0';
#endif
#ifdef THUMB_STATS
  t->stats.reads = t->stats.writes
    = t->stats.nCylces = t->stats.sCylces = t->stats.iCylces
    = t->stats.branches = t->stats.taken
    = t->stats.mamPrefetchHits = t->stats.mamPrefetchMisses
    = t->stats.mamBranchHits = t->stats.mamBranchMisses
    = t->stats.mamDataHits = t->stats.mamDataMisses = 0;
#endif
#ifdef THUMB_CYCLE_COUNT
  t->total_cycles = 0;
 #ifdef EMULATE_PIPELINE
  t->fetch_pipeline = t->memory0_pipeline = t->memory1_pipeline = 0;
 #endif
#endif
#ifdef COUNT_OPS
  /* memset(t->op_count, 0, sizeof(t->op_count)); */
#endif
  return 0;
}

thumb_chip_props_t thumbulator_set_chip_type(thumbulator_t *t, int type)
{
  thumb_chip_props_t props;

  if(type < THUMB_CHIP_AUTO || type >= THUMB_CHIP_NUM_TYPES)
    type = THUMB_CHIP_AUTO;

  if(type == THUMB_CHIP_AUTO)
  {
    if(t->chip_type != THUMB_CHIP_AUTO)
      type = t->chip_type;
    else if(search_pattern(t, 0x3016E5C0, 3)) /* alternate bus location (standard = 0x3015E5C0) */
      type = THUMB_CHIP_LPC213X;
    else if(t->rom_size <= 0x8000)            /* LPC2104.. is always > 32K */
      type = THUMB_CHIP_LPC2101;
    else if(search_pattern(t, 0x1026E3A0, 1))    /* 70 MHz pattern (60 MHZ = 0x1025E3A0) */
      type = THUMB_CHIP_LPC2104_OC;
    else
      type = THUMB_CHIP_LPC2104;
  }

  props = chip_props[type];

  t->chip_type = type;
  t->mhz = props.mhz;
#ifdef THUMB_CYCLE_COUNT
  t->flash_cycles = props.flash_cycles;
  t->flash_banks = props.flash_banks;
#endif

  thumbulator_set_console_timing(t, t->console_timing);

  return props;
}

#ifdef THUMB_CYCLE_COUNT
/* Notes: */
/* For exact cylce counting we have to */
/* - emulate the LPC21xx prefetch, branch and data buffers */
/* - differentiate between S and N cycles */
/* - simulation the pipeline (including stalls) */

/*
  This simulates the MAM of the LPC2101_02_03. It has three 128-bits buffers:
  - prefetch buffer
  - branch trail buffer
  - data buffer

  Instruction prefetches are checking the prefetch and the branch trail buffer.
  - If a prefetch cannot be found in the two buffers a new line of 128 bits is read from memory
    and put into the prefetch buffer. This causes wait states.
  - If a branch target cannot be found in the two buffers a new line of 128 bits is read from
    memory and put into the branch trail buffer. This causes wait states.

  Data access is only checking and updating the data buffer.

  The function returns true in case of a buffer hit.
*/
static bool is_mam_buffered(thumbulator_t *t, uint32_t addr, uint8_t accessType)
{
  if(t->flash_banks == 1) /* e.g. LPC2101_02_03 */
  {
    /* single Flash bank */
    addr &= ~0x7F; /* 128-bit address line */

    switch(accessType)
    {
      case ACCESS_PREFETCH:
        if(addr != t->prefetch_buffer_addr[0] && addr != t->branch_buffer_addr[0])
        {
          THUMB_STAT(t->stats.mamPrefetchMisses)
          t->prefetch_buffer_addr[0] = addr;
          return false;
        }
        THUMB_STAT(t->stats.mamPrefetchHits)
        break;

      case ACCESS_BRANCH:
        if(addr != t->prefetch_buffer_addr[0] && addr != t->branch_buffer_addr[0])
        {
          THUMB_STAT(t->stats.mamBranchMisses)
          t->branch_buffer_addr[0] = addr;
          return false;
        }
        THUMB_STAT(t->stats.mamBranchHits)
        break;

      default: /* ACCESS_DATA */
        if(addr != t->data_buffer_addr)
        {
          THUMB_STAT(t->stats.mamDataMisses)
          t->data_buffer_addr = addr;
          return false;
        }
        THUMB_STAT(t->stats.mamDataHits)
        break;
    }
  }
  else /* e.g. LPC2104_05_06 */
  {
    /* dual Flash bank */
    const uint32_t bank = (addr & 0x80) ? 1 : 0;

    addr &= ~0x7F; /* 128-bit address line */

    switch(accessType)
    {
      case ACCESS_PREFETCH:
        /* speculative load, executed after last instrucution has been executed */
        t->prefetch_buffer_addr[bank ^ 1] = addr + 0x80;
        if(addr != t->prefetch_buffer_addr[bank] && addr != t->branch_buffer_addr[bank])
        {
          THUMB_STAT(t->stats.mamPrefetchMisses)
          t->prefetch_buffer_addr[bank] = addr;
          return false;
        }
        THUMB_STAT(t->stats.mamPrefetchHits)
        break;

      case ACCESS_BRANCH:
        if(addr != t->prefetch_buffer_addr[bank] && addr != t->branch_buffer_addr[bank])
        {
          THUMB_STAT(t->stats.mamBranchMisses)
          /* load both branch trail buffers at once */
          t->branch_buffer_addr[bank] = addr;
          t->branch_buffer_addr[bank ^ 1] = addr + 0x80;
          return false;
        }
        THUMB_STAT(t->stats.mamBranchHits)
        break;

      default: /* ACCESS_DATA */
        if(addr != t->data_buffer_addr)
        {
          THUMB_STAT(t->stats.mamDataMisses)
          t->data_buffer_addr = addr;
          return false;
        }
        THUMB_STAT(t->stats.mamDataHits)
        break;
    }
  }
  return true;
}

static void inc_cycles(thumbulator_t *t, uint8_t accessType, uint32_t cycles)
{
  (void)accessType;
#ifdef EMULATE_PIPELINE
  /* simulate the pipeline effects */
  /* if(t->memory0_pipeline) */
  /* { */
  /*  --t->memory0_pipeline; // == 0 */
  /*  ++t->fetch_pipeline; */
  /* } */
  if(t->memory1_pipeline)
  {
    --t->memory1_pipeline;
    ++t->memory0_pipeline; /* == 1 */
  }

  switch(accessType)
  {
    case ACCESS_BRANCH:
      t->fetch_pipeline = t->memory0_pipeline = t->memory1_pipeline = 0; /* flush pipeline */
      break;

    case ACCESS_DATA:
      if(cycles == 1) /* no Flash access */
        ++t->fetch_pipeline;
      else
        t->memory1_pipeline += cycles;
      break;

    default: /* ACCESS_PREFETCH */
    {
      /* Reduce cycles by pipelined cycles */
      /* Cart (Turbo start sequence): 1F0AC */
      /* None:      1FF2E @ 90% (22989 @ 100%) */
    #if 1
      /* Version 1: 1ECFC @ 90% (223C3 @ 100%) */
      if(cycles == t->flash_cycles)
      {
        if(!t->memory1_pipeline) /* there must be no pending memory access */
        {
          uint32_t newCycles = MAX(1, (int32_t)(cycles - t->fetch_pipeline));

          t->fetch_pipeline -= (cycles - newCycles);
          cycles = newCycles;
        }
      }
    #endif
    #if 0
      /* Version 2: 1ED23 @ 90% (223EF @ 100%) */
      /*   considers that partial fetches are not allowed */
      if(cycles == t->flash_cycles)
      {
        /* t->memory0_pipeline = t->memory1_pipeline = 0; */
        if(!t->memory1_pipeline && t->fetch_pipeline >= t->flash_cycles)
        {
          t->fetch_pipeline -= (t->flash_cycles - 1);
          cycles = 1;
        }
        /* else */
        /* t->fetch_pipeline = 0; // Flash prefetch abort (makes 0 difference!) */
      }
    #endif
      break;
    }
  };
#endif

/* #ifdef MERGE_I_S */
/*   TODO */
/*  if(accessType == ACCESS_BRANCH) */
/*    t->last_cycle_type[2] = t->last_cycle_type[1] = t->last_cycle_type[0] = CYCLE_S; */
/* #endif */

  t->total_cycles += cycles;
}

static void inc_scycles(thumbulator_t *t, uint32_t addr, uint8_t accessType)
{
  uint32_t cycles = 0;

  THUMB_STAT(t->stats.sCylces)

  if(addr & 0xC0000000) /* RAM, peripherals */
    cycles = 1;
  else /* Flash */
  {
    if(t->mamcr == THUMB_MAM_MODE0 ||
       (t->mamcr == THUMB_MAM_MODE1 && accessType == ACCESS_DATA))
    {
      cycles = t->flash_cycles; /* 3|4 */
    }
    else
    {
      if(is_mam_buffered(t, addr, accessType) || t->mamcr == THUMB_MAM_MODEX)
        cycles = 1;
      else
        cycles = t->flash_cycles;
    }
  }

#ifdef MERGE_I_S
  /* if(accessType != ACCESS_PREFETCH) */
  /* { */
  /*  if(t->last_cycle_type[0] == CYCLE_I) */
  /*  { */
  /*    t->last_cycle_type[0] = CYCLE_S; // merge cannot be used twice! */
  /*    --cycles; */
  /*  } */
  /* } */
  /* else if(t->last_cycle_type[2] == CYCLE_I) */
  /*  --cycles; */

  /* if(accessType == ACCESS_PREFETCH && */
  /*  t->last_cycle_type[t->pipe_idx] == CYCLE_I) */
  /*  --cycles; */


  t->last_cycle_type[2] = t->last_cycle_type[1];
  t->last_cycle_type[1] = t->last_cycle_type[0];
  t->last_cycle_type[0] = CYCLE_S;
  /* t->last_cycle_type[t->pipe_idx] = CYCLE_S; */
#endif
  inc_cycles(t, accessType, cycles);


#ifdef MERGE_I_S
  if(accessType == ACCESS_BRANCH)
  {
    if(t->last_cycle_type[1] == CYCLE_I || t->last_cycle_type[2] == CYCLE_I)
    t->last_cycle_type[1] = t->last_cycle_type[2] = CYCLE_S;
    /* if(t->last_cycle_type[t->pipe_idx ^ 1] == CYCLE_I || t->last_cycle_type[t->pipe_idx ^ 2] == CYCLE_I) */
    /*  t->last_cycle_type[t->pipe_idx ^ 1] = t->last_cycle_type[t->pipe_idx ^ 2] = CYCLE_S; */
  }
#endif /* MERGE_I_S */
}

static void inc_ncycles(thumbulator_t *t, uint32_t addr, uint8_t accessType)
{
  uint32_t cycles = 0;

  THUMB_STAT(t->stats.nCylces)

  if(addr & 0xC0000000) /* RAM, peripherals */
    cycles = 1;
  else /* Flash */
  {
    if(t->mamcr < THUMB_MAM_MODE2)
      cycles = t->flash_cycles; /* 3|4 */
    else
      if(is_mam_buffered(t, addr, accessType) || t->mamcr == THUMB_MAM_MODEX)
        cycles = 1;
      else
        cycles = t->flash_cycles;
  }
#ifdef MERGE_I_S
  t->last_cycle_type[2] = t->last_cycle_type[1];
  t->last_cycle_type[1] = t->last_cycle_type[0];
  t->last_cycle_type[0] = CYCLE_N;
  /* t->last_cycle_type[t->pipe_idx] = CYCLE_N; */
#endif
  inc_cycles(t, accessType, cycles);
}

static void inc_icycles(thumbulator_t *t, uint32_t m)
{
  THUMB_STAT(t->stats.iCylces)

 #ifdef EMULATE_PIPELINE
  t->fetch_pipeline += m;
  /* if(t->memory0_pipeline) */
  /* { */
  /*  --t->memory0_pipeline; // == 0 */
  /*  ++t->fetch_pipeline; */
  /* } */

  /* TODO: m! */
  if(t->memory1_pipeline)
  {
    --t->memory1_pipeline;
    ++t->memory0_pipeline; /* == 1 */
  }
 #endif
#ifdef MERGE_I_S
  t->last_cycle_type[2] = t->last_cycle_type[1];
  t->last_cycle_type[1] = t->last_cycle_type[0];
  t->last_cycle_type[0] = CYCLE_I;
  /* t->last_cycle_type[t->pipe_idx] = CYCLE_I; */
#endif
  t->total_cycles += m;
}

#endif /* THUMB_CYCLE_COUNT */

static bool search_pattern(thumbulator_t *t, uint32_t pattern, uint32_t repeats)
{
  /* Note: The pattern is defined in 1-0-3-2 byte order! */
  const uint16_t patternLo = pattern >> 16;
  const uint16_t patternHi = pattern & 0xffff;
  uint32_t count = 0;
  uint32_t i;

  /* The pattern is always aligned to 4 */
  for(i = 0; i < t->rom_size/2 - 2; i += 2)
  {
    if(t->rom[i] == patternLo && t->rom[i + 1] == patternHi)
      if(++count == repeats)
        return true;
  }
  return false;
}

thumbulator_t *thumbulator_new(const uint16_t *rom, uint16_t *ram, uint32_t rom_size,
                               uint32_t c_base, uint32_t c_start, uint32_t c_stack,
                               bool trap_on_fatal, double cycle_factor,
                               enum thumb_configure configure_for,
                               thumb_callback_t callback, void *callback_data)
{
   uint32_t i;
   thumbulator_t *t = (thumbulator_t*)calloc(1, sizeof(*t));

   if (!t)
      return NULL;

   t->code = (thumb_code_t*)calloc(rom_size / 2 + 1, sizeof(*t->code));
   if (!t->code)
   {
      thumbulator_free(t);
      return NULL;
   }

   switch (configure_for)
   {
      case THUMB_CONFIGURE_DPCPLUS:
         t->ram_start = 0xc00;
         break;
      case THUMB_CONFIGURE_BUS:
         t->ram_start = 0x6d8;
         break;
      default:
         t->ram_start = 0x800;
         break;
   }
   t->rom_start = configure_for == THUMB_CONFIGURE_DPCPLUS ? 0xc00 : 0x750;
   t->ram_size  = rom_size == 0x10000 || rom_size == 0x20000 ? 0x4000 :
         rom_size == 0x40000 || rom_size == 0x80000 ? 0x8000 : 0x2000;

   t->rom           = rom;
   t->ram           = ram;
   t->rom_size      = rom_size;
   t->c_base        = c_base;
   t->c_start       = c_start;
   t->c_stack       = c_stack;
   t->configuration = configure_for;
   t->callback      = callback;
   t->callback_data = callback_data;

   t->mhz          = 70.0;
   t->flash_cycles = 4;
   t->flash_banks  = 1;
   t->chip_type    = THUMB_CHIP_AUTO;
   t->mamcr        = THUMB_MAM_MODE0;
#ifdef THUMB_CYCLE_COUNT
   t->arm_cycles_factor = 1.05;
#endif

   for (i = 0; i < rom_size / 2; ++i)
      decode(&t->code[i], CONV_RAMROM(rom[i]), i * 2);
   for (i = 0; i < 0x50 / 2; ++i)
      t->code[i].op = OP_LEAVE;
   t->code[rom_size / 2].op = OP_LEAVE;

   thumbulator_set_console_timing(t, 0);
#ifndef UNSAFE_OPTIMIZATIONS
   t->trap_on_fatal = trap_on_fatal;
#else
   (void)trap_on_fatal;
#endif
   (void)cycle_factor;
   thumb_reset(t);

   return t;
}

void thumbulator_free(thumbulator_t *t)
{
   if (!t)
      return;
   free(t->code);
   free(t);
}

bool thumbulator_run(thumbulator_t *t, uint32_t *cycles, bool irq_driven_audio)
{
   update_timer(t, *cycles);

#ifndef UNSAFE_OPTIMIZATIONS
   if (setjmp(t->abort_env))
      return false;
#endif

   t->irq_driven_audio = irq_driven_audio;
   thumb_reset(t);
   run_program(t);
#ifdef THUMB_CYCLE_COUNT
   t->total_cycles *= t->arm_cycles_factor;

   /* assuming 10% per scanline is spend in audio updates
      (equals 5 cycles 6507 code + ~130-155 cycles ARM code) */
   if (t->irq_driven_audio)
      t->total_cycles *= 1.10;

   *cycles = t->total_cycles / t->timing_factor;
#else
   *cycles = 0;
#endif

   return true;
}
