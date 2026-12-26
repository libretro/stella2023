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

#include "machine.h"

machine_t *machine_new(rng_t *rng, system_device_t *cart, const system_host_t *host)
{
   machine_t *machine = (machine_t*)calloc(1, sizeof(*machine));

   if (!machine)
      return NULL;

   m6502_init(&machine->cpu);
   m6532_init(&machine->riot);
   system_init(&machine->system, rng, &machine->cpu, &machine->riot, &machine->tia, cart, host);
   machine->system.switches = &machine->switches;

   tia_init(&machine->tia, &machine->system);
   frame_manager_init(&machine->frame_manager, FRAME_MANAGER_DISPLAY);
   tia_set_frame_manager(&machine->tia, &machine->frame_manager, false);

   return machine;
}

void machine_delete(machine_t *machine)
{
   if (machine)
      tia_free(&machine->tia);
   free(machine);
}

void machine_plug(machine_t *machine, controller_t *left, controller_t *right)
{
   machine->system.left  = left;
   machine->system.right = right;
   tia_bind_controllers(&machine->tia);
}

void machine_run(machine_t *machine, dispatch_result_t *result, uint64_t max_cycles)
{
   m6502_execute(&machine->cpu, max_cycles, result);
}

void machine_run_scanline(machine_t *machine)
{
   const uint32_t line = tia_scanlines(&machine->tia);

   while (line == tia_scanlines(&machine->tia) && m6502_execute(&machine->cpu, 1, NULL));
}

bool machine_save(machine_t *machine, serializer_t *out)
{
   if (!system_save(&machine->system, out)
         || !controller_save(machine->system.left, out)
         || !controller_save(machine->system.right, out))
      return false;

   serializer_put_byte(out, machine->switches.value);
   return serializer_ok(out);
}

bool machine_load(machine_t *machine, serializer_t *in)
{
   if (!system_load(&machine->system, in)
         || !controller_load(machine->system.left, in)
         || !controller_load(machine->system.right, in))
      return false;

   machine->switches.value = serializer_get_byte(in);
   return serializer_ok(in);
}

bool machine_save_state(machine_t *machine, serializer_t *out)
{
   if (!serializer_is_open(out))
      return false;

   serializer_put_string(out, MACHINE_STATE_HEADER, strlen(MACHINE_STATE_HEADER));
   return machine_save(machine, out) && serializer_ok(out);
}

bool machine_load_state(machine_t *machine, serializer_t *in)
{
   char header[sizeof(MACHINE_STATE_HEADER) + 1];

   if (!serializer_is_open(in))
      return false;

   serializer_get_string(in, header, sizeof(header));
   return serializer_ok(in) && !strcmp(header, MACHINE_STATE_HEADER) &&
      machine_load(machine, in) && serializer_ok(in);
}
