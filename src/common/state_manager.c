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

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "state_manager.h"

#define say(states, text, is_wind) (states)->message((states)->message_data, text, is_wind)

bool state_manager_init(state_manager_t *states, settings_t *settings, const char *directory,
      void (*message)(void *data, const char *text, bool is_wind), void *data)
{
   memset(states, 0, sizeof(*states));
   states->settings     = settings;
   states->message      = message;
   states->message_data = data;
   if (!rewind_init(&states->rewind, settings) ||
         !(states->directory = (char*)malloc(strlen(directory) + 1)))
   {
      state_manager_free(states);
      return false;
   }
   strcpy(states->directory, directory);
   state_manager_reset(states);
   return true;
}

void state_manager_free(state_manager_t *states)
{
   rewind_free(&states->rewind);
   free(states->directory);
   states->directory = NULL;
}

void state_manager_reset(state_manager_t *states)
{
   rewind_clear(&states->rewind);
   states->is_recording = settings_mode_get_bool(states->settings, "timemachine");
}

void state_manager_mode_changed(state_manager_t *states)
{
   rewind_setup(&states->rewind, states->settings);
   states->is_recording = settings_mode_get_bool(states->settings, "timemachine");
}

/* ---------------------------------------------------------------------- */
/* Time machine                                                           */
/* ---------------------------------------------------------------------- */

void state_manager_update(state_manager_t *states, console_t *console)
{
   if (states->is_recording && console)
      rewind_add(&states->rewind, console->machine, "Time Machine", true);
}

void state_manager_toggle_recording(state_manager_t *states, console_t *console)
{
   states->is_recording = !states->is_recording;
   settings_mode_set(states->settings, "timemachine", states->is_recording ? "1" : "0");
   say(states, states->is_recording ? "Time Machine enabled" : "Time Machine disabled", false);
   if (console)
      tia_set_audio_rewind_mode(&console->machine->tia, states->is_recording);
}

bool state_manager_add(state_manager_t *states, console_t *console, const char *message)
{
   return states->is_recording && console &&
      rewind_add(&states->rewind, console->machine, message, false);
}

unsigned state_manager_back(state_manager_t *states, console_t *console, unsigned count)
{
   char text[REWIND_TEXT_SIZE];

   if (!console)
      return 0;
   count = rewind_back(&states->rewind, console->machine, count, text);
   say(states, text, true);
   return count;
}

unsigned state_manager_forward(state_manager_t *states, console_t *console, unsigned count)
{
   char text[REWIND_TEXT_SIZE];

   if (!console)
      return 0;
   count = rewind_forward(&states->rewind, console->machine, count, text);
   say(states, text, true);
   return count;
}

/* ---------------------------------------------------------------------- */
/* Files                                                                  */
/* ---------------------------------------------------------------------- */

/* To be freed. 'slot' is -1 for that with all states. */
static char *make_path(const state_manager_t *states, const console_t *console, int slot)
{
   const char *name = properties_get(console->config.properties, PROP_CART_NAME);
   char *path       = (char*)malloc(strlen(states->directory) + strlen(name) + 20);

   if (path && slot < 0)
      sprintf(path, "%s%s.sta", states->directory, name);
   else if (path)
      sprintf(path, "%s%s.st%d", states->directory, name, slot);
   return path;
}

static bool open_file(const state_manager_t *states, const console_t *console, int slot,
      serializer_t *file, enum serializer_mode mode)
{
   char *path      = make_path(states, console, slot);
   const bool open = path && serializer_open(file, path, mode);

   free(path);
   return open;
}

bool state_manager_save(state_manager_t *states, console_t *console, int slot)
{
   serializer_t file;
   char text[80];
   bool saved = false;

   if (!console)
      return false;
   if (slot < 0)
      slot = states->slot;

   if (!open_file(states, console, slot, &file, SERIALIZER_READ_WRITE_TRUNC))
      sprintf(text, "Can't open/save to state file %d", slot);
   else
   {
      saved = machine_save_state(console->machine, &file);
      serializer_free(&file);
      if (!saved)
         sprintf(text, "Error saving state %d", slot);
      else if (settings_get_bool(states->settings, "autoslot"))
      {
         states->slot = (slot + 1) % STATE_NUM_SLOTS;
         sprintf(text, "State %d saved, switching to slot %d", slot, states->slot);
      }
      else
         sprintf(text, "State %d saved", slot);
   }
   say(states, text, false);
   return saved;
}

bool state_manager_load(state_manager_t *states, console_t *console, int slot)
{
   serializer_t file;
   char text[80];
   char header[sizeof(MACHINE_STATE_HEADER) + 1];
   bool loaded = false;

   if (!console)
      return false;
   if (slot < 0)
      slot = states->slot;

   if (!open_file(states, console, slot, &file, SERIALIZER_READ_ONLY))
      sprintf(text, "Can't open/load from state file %d", slot);
   else
   {
      serializer_get_string(&file, header, sizeof(header));
      if (!serializer_ok(&file) || strcmp(header, MACHINE_STATE_HEADER) != 0)
         sprintf(text, "Incompatible state %d file", slot);
      else if ((loaded = machine_load(console->machine, &file) && serializer_ok(&file)))
         sprintf(text, "State %d loaded", slot);
      else
         sprintf(text, "Invalid data in state %d file", slot);
      serializer_free(&file);
   }
   say(states, text, false);
   return loaded;
}

bool state_manager_save_all(state_manager_t *states, console_t *console)
{
   char text[REWIND_TEXT_SIZE] = "Error saving all states";
   char *path;
   bool saved;

   if (!console)
      return false;
   path  = make_path(states, console, -1);
   saved = path && rewind_save_all(&states->rewind, path, text);
   free(path);
   say(states, text, false);
   return saved;
}

bool state_manager_load_all(state_manager_t *states, console_t *console)
{
   char text[REWIND_TEXT_SIZE] = "Error loading all states";
   char *path;
   bool loaded;

   if (!console)
      return false;
   path   = make_path(states, console, -1);
   loaded = path && rewind_load_all(&states->rewind, console->machine, path, text);
   free(path);
   say(states, text, false);
   return loaded;
}

void state_manager_change_slot(state_manager_t *states, int direction)
{
   char text[40];

   states->slot = (states->slot + STATE_NUM_SLOTS + direction) % STATE_NUM_SLOTS;
   sprintf(text, direction ? "Changed to state slot %d" : "State slot %d", states->slot);
   say(states, text, false);
}

void state_manager_toggle_auto_slot(state_manager_t *states)
{
   const bool enabled = !settings_get_bool(states->settings, "autoslot");

   settings_set(states->settings, "autoslot", enabled ? "1" : "0");
   say(states, enabled ? "Automatic slot change enabled" : "Automatic slot change disabled",
         false);
}
