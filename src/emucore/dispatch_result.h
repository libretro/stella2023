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
#ifndef DISPATCH_RESULT_H
#define DISPATCH_RESULT_H

#include <stdint.h>

#include <boolean.h>
#include <compat/strl.h>

/**
  How a run of the CPU ended: with the cycles used up or the frame complete
  (ok), in the debugger, or with an error the program can't recover from.
*/
enum dispatch_status
{
   DISPATCH_INVALID,
   DISPATCH_OK,
   DISPATCH_DEBUGGER,
   DISPATCH_FATAL
};

typedef struct dispatch_result
{
   uint64_t cycles;
   int32_t address;       /* debugger: what was hit, or -1                 */
   uint8_t status;        /* enum dispatch_status                          */
   bool was_read_trap;
   char message[512];     /* debugger and fatal                            */
   char tooltip[64];
} dispatch_result_t;

#define dispatch_result_init(result) \
   ((void)((result)->cycles = 0, (result)->address = 0, \
           (result)->status = DISPATCH_INVALID, (result)->was_read_trap = false, \
           (result)->message[0] = '\0', (result)->tooltip[0] = '\0'))

#define dispatch_result_is_success(result) \
   ((result)->status == DISPATCH_DEBUGGER || (result)->status == DISPATCH_OK)

#define dispatch_result_set_ok(result, used) \
   ((void)((result)->status = DISPATCH_OK, (result)->cycles = (used)))

#define dispatch_result_set_fatal(result, used) \
   ((void)((result)->cycles = (used), (result)->status = DISPATCH_FATAL))

/* Something the debugger was told to stop at; the texts are cut to fit */
#define dispatch_result_set_debugger(result, used, text, tip, addr, read_trap) \
   ((void)((result)->status = DISPATCH_DEBUGGER, (result)->cycles = (used), \
           (result)->address = (addr), (result)->was_read_trap = (read_trap), \
           strlcpy((result)->message, text, sizeof((result)->message)), \
           strlcpy((result)->tooltip, tip, sizeof((result)->tooltip))))

#endif /* DISPATCH_RESULT_H */
