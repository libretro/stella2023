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

#ifndef MACHINE_H
#define MACHINE_H

#include <stdint.h>

#include <boolean.h>
#include <retro_common_api.h>

#include "controller.h"
#include "dispatch_result.h"
#include "m6502.h"
#include "m6532.h"
#include "switches.h"
#include "system.h"
#include "tia.h"
#include "frame-manager/frame_manager.h"

/*
  A whole 2600: its chips, what connects them, and its switches. Only the
  cartridge and the controllers are plugged in from outside.
*/

RETRO_BEGIN_DECLS

typedef struct machine
{
   system_t system;
   m6502_t cpu;
   m6532_t riot;
   tia_t tia;
   frame_manager_t frame_manager;
   switches_t switches;
} machine_t;

/* More than any frame takes */
#define MACHINE_FRAME_CYCLES 50000

/* NULL if there is no memory. The controllers have to be plugged in before it
   is reset. */
machine_t *machine_new(rng_t *rng, system_device_t *cart, const system_host_t *host);
void machine_delete(machine_t *machine);

/* They stay with the caller */
void machine_plug(machine_t *machine, controller_t *left, controller_t *right);

/* Until a frame is complete or 'max_cycles' are used up. 'result' may be
   NULL. */
void machine_run(machine_t *machine, dispatch_result_t *result, uint64_t max_cycles);
/* To the end of the scanline */
void machine_run_scanline(machine_t *machine);

bool machine_save(machine_t *machine, serializer_t *out);
bool machine_load(machine_t *machine, serializer_t *in);

/* The same with a text in front that is different for each format of a state */
#define MACHINE_STATE_HEADER "06070002state"

bool machine_save_state(machine_t *machine, serializer_t *out);
bool machine_load_state(machine_t *machine, serializer_t *in);

RETRO_END_DECLS

#endif
