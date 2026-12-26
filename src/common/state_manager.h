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

#ifndef STATE_MANAGER_H
#define STATE_MANAGER_H

#include <boolean.h>
#include <retro_common_api.h>

#include "console.h"
#include "rewind.h"
#include "settings.h"

RETRO_BEGIN_DECLS

#define STATE_NUM_SLOTS 10

/**
  The states of the player: those in files, of which each game has ten, and
  those of the time machine.
*/
typedef struct state_manager
{
   settings_t *settings;            /* lent */
   char *directory;
   /* For the player. 'is_wind' is one about the time machine, which shows that
      by itself as well. */
   void (*message)(void *data, const char *text, bool is_wind);
   void *message_data;

   rewind_buffer_t rewind;
   int slot;
   bool is_recording;               /* for the time machine */
} state_manager_t;

/* 'directory' is what the names of the files are put behind. False if there is
   no memory. */
bool state_manager_init(state_manager_t *states, settings_t *settings, const char *directory,
      void (*message)(void *data, const char *text, bool is_wind), void *data);
void state_manager_free(state_manager_t *states);

/* Without any state, and recording if the settings say so. */
void state_manager_reset(state_manager_t *states);
/* The other set of settings (developer or player) is in use now. */
void state_manager_mode_changed(state_manager_t *states);

/* All of these do nothing if 'console' is NULL */

/* Once per frame */
void state_manager_update(state_manager_t *states, console_t *console);
void state_manager_toggle_recording(state_manager_t *states, console_t *console);
/* One more for the time machine, if it is recording */
bool state_manager_add(state_manager_t *states, console_t *console, const char *message);
/* Go back or forward, and return how far */
unsigned state_manager_back(state_manager_t *states, console_t *console, unsigned count);
unsigned state_manager_forward(state_manager_t *states, console_t *console, unsigned count);

/* A slot of -1 is the current one. */
bool state_manager_save(state_manager_t *states, console_t *console, int slot);
bool state_manager_load(state_manager_t *states, console_t *console, int slot);
bool state_manager_save_all(state_manager_t *states, console_t *console);
bool state_manager_load_all(state_manager_t *states, console_t *console);

/* 1 or -1 for another slot, and 0 just tells the current one. */
void state_manager_change_slot(state_manager_t *states, int direction);
/* Whether saving a state goes on to the next slot */
void state_manager_toggle_auto_slot(state_manager_t *states);

RETRO_END_DECLS

#endif /* STATE_MANAGER_H */
