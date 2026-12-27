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
/*
  Checks the ARM of the Harmony and Melody cartridges: programs in ROM and in
  RAM, what a comparison means to each branch, and programs that go wrong.

  Build and run, from the top of the tree:

    cc -std=c89 -D_GNU_SOURCE -Isrc/emucore -Ilibretro-common/include \
       test/libretro/thumbulator_test.c src/emucore/thumbulator.c \
       -o thumbulator_test && ./thumbulator_test
*/
#include <stdio.h>
#include <string.h>

#include "thumbulator.h"

#define ROM_SIZE 0x8000
#define RAM      0x40000000
#define PROGRAM  0xc00
#define RESULT   0x1000

static int failures;
static uint16_t rom[ROM_SIZE / 2];
static uint16_t ram[0x8000 / 2];

static void check(bool ok, const char *what)
{
   if (ok)
      return;
   printf("FAILED: %s\n", what);
   failures++;
}

static uint32_t callback(void *data, uint8_t function, uint32_t value1, uint32_t value2)
{
   (void)data; (void)function; (void)value1; (void)value2;
   return 0;
}

static thumbulator_t *start(uint32_t address, bool trap)
{
   return thumbulator_new(rom, ram, ROM_SIZE, 0, address, RAM + 0x1fb4, trap, 1.0,
         THUMB_CONFIGURE_DPCPLUS, callback, NULL);
}

static bool run(thumbulator_t *thumb)
{
   uint32_t cycles = 0;
   return thumbulator_run(thumb, &cycles, false);
}

/* A loop, and its result in RAM */
static void test_places(void)
{
   static const uint16_t program[] = {
      0x2005,         /*       movs r0, #5    */
      0x3103,         /* loop: adds r1, #3    */
      0x3801,         /*       subs r0, #1    */
      0xd1fc,         /*       bne loop       */
      0x4a01,         /*       ldr r2, result */
      0x6011,         /*       str r1, [r2]   */
      0x4770, 0,      /*       bx lr          */
      RESULT, 0x4000  /* result               */
   };
   int in_ram;

   for (in_ram = 0; in_ram < 2; in_ram++)
   {
      thumbulator_t *thumb;

      memset(rom, 0, sizeof(rom));
      memset(ram, 0, sizeof(ram));
      memcpy((in_ram ? ram : rom) + PROGRAM / 2, program, sizeof(program));
      thumb = start((in_ram ? RAM : 0) + PROGRAM, true);
      check(run(thumb), in_ram ? "a program in RAM" : "a program in ROM");
      check(ram[RESULT / 2] == 15 && !ram[RESULT / 2 + 1], "its result");
      thumbulator_free(thumb);
   }
}

static bool branches(unsigned condition, uint32_t a, uint32_t b, bool add)
{
   const uint32_t result = add ? a + b : a - b;
   const bool n          = (result >> 31) != 0;
   const bool z          = !result;
   const bool c          = add ? result < a : a >= b;
   const bool v          = add ? (a >> 31) == (b >> 31) && n != (a >> 31)
                               : (a >> 31) != (b >> 31) && n != (a >> 31);
   bool is_taken         = false;

   switch (condition >> 1)
   {
      case 0: is_taken = z;            break;
      case 1: is_taken = c;            break;
      case 2: is_taken = n;            break;
      case 3: is_taken = v;            break;
      case 4: is_taken = c && !z;      break;
      case 5: is_taken = n == v;       break;
      case 6: is_taken = !z && n == v; break;
   }
   return is_taken != (condition & 1);
}

/* All conditions after a comparison */
static void test_conditions(void)
{
   static const uint32_t values[] = {
      0, 1, 2, 0x7ffffffe, 0x7fffffff, 0x80000000, 0x80000001, 0xfffffffe, 0xffffffff
   };
   uint16_t program[] = {
      0x4805, 0x4906, 0x4a06,  /* ldr r0, a; ldr r1, b; ldr r2, result */
      0, 0,                    /* cmp or cmn r0, r1; b<condition> seen */
      0x4770,                  /* bx lr                                */
      0x6012, 0x4770,          /* seen: str r2, [r2]; bx lr            */
      0, 0, 0, 0,
      0, 0, 0, 0, RESULT, 0x4000
   };
   unsigned a, b, condition, add;
   const unsigned count = sizeof(values) / sizeof(values[0]);
   int wrong            = 0;
   thumbulator_t *thumb = start(RAM + PROGRAM, true);

   for (add = 0; add < 2; add++)
      for (condition = 0; condition < 14; condition++)
         for (a = 0; a < count; a++)
            for (b = 0; b < count; b++)
            {
               program[3]  = add ? 0x42c8 : 0x4288;
               program[4]  = (uint16_t)(0xd000 | condition << 8);
               program[12] = (uint16_t)values[a];
               program[13] = (uint16_t)(values[a] >> 16);
               program[14] = (uint16_t)values[b];
               program[15] = (uint16_t)(values[b] >> 16);
               memcpy(ram + PROGRAM / 2, program, sizeof(program));
               ram[RESULT / 2] = 0;
               wrong += !run(thumb) || (ram[RESULT / 2] != 0)
                     != branches(condition, values[a], values[b], add != 0);
            }
   check(!wrong, "conditions of branches");
   thumbulator_free(thumb);
}

static void test_errors(void)
{
   thumbulator_t *thumb;
   static const uint16_t into_driver[] = {
      0x4801, 0x6000, 0x4770, 0,  /* ldr r0, address; str r0, [r0]; bx lr */
      0x0100, 0x4000
   };

   memset(rom, 0, sizeof(rom));
   memset(ram, 0, sizeof(ram));
   memcpy(rom + PROGRAM / 2, into_driver, sizeof(into_driver));
   thumb = start(PROGRAM, true);
   check(!run(thumb) && strstr(thumbulator_message(thumb), "driver area"),
         "a write into the driver");
   check(!ram[0x100 / 2], "the driver is still as it was");
   thumbulator_free(thumb);

   thumb = start(PROGRAM, false);
   check(run(thumb) && ram[0x100 / 2] == 0x100, "the same if errors aren't trapped");
   thumbulator_free(thumb);

   rom[PROGRAM / 2]     = 0x4800; /* ldr r0, address; bx r0 */
   rom[PROGRAM / 2 + 1] = 0x4700;
   rom[PROGRAM / 2 + 2] = 0x0001;
   rom[PROGRAM / 2 + 3] = 0x8000;
   thumb                = start(PROGRAM, false);
   check(!run(thumb) && strstr(thumbulator_message(thumb), "fetch16(80000000)"),
         "a program that leaves its memory");
   thumbulator_free(thumb);

   rom[PROGRAM / 2] = 0xe7fe;     /* b to itself */
   thumb            = start(PROGRAM, false);
   check(!run(thumb) && strstr(thumbulator_message(thumb), "instructions"),
         "a program that never ends");
   thumbulator_free(thumb);
}

int main(void)
{
   test_places();
   test_conditions();
   test_errors();

   printf(failures ? "%d failures\n" : "all passed\n", failures);
   return failures != 0;
}
