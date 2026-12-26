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

#ifndef EVENTS_H
#define EVENTS_H

#include <retro_atomic.h>
#include <retro_common_api.h>

RETRO_BEGIN_DECLS

/* Settings of another version have other numbers for the events: update it only
   if those of existing(!) events change. */
#define EVENT_LIST_VERSION 6

enum event_type
{
#define STELLA_EVENT(name) EVENT_##name,
#include "event_list.h"
#undef STELLA_EVENT
   EVENT_LAST_TYPE
};

/* The value of each event, 0 for what isn't happening. Each stands on its own */
typedef struct events
{
   retro_atomic_int_t values[EVENT_LAST_TYPE];
} events_t;

#define events_get(events, type) retro_atomic_load_relaxed_int(&(events)->values[type])
#define events_set(events, type, value) \
   retro_atomic_store_relaxed_int(&(events)->values[type], value)

RETRO_END_DECLS

#endif
