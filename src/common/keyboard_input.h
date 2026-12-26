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

#ifndef KEYBOARD_INPUT_H
#define KEYBOARD_INPUT_H

#include <stddef.h>
#include <stdint.h>

#include <boolean.h>
#include <retro_common_api.h>

#include "input_host.h"
#include "input_map.h"
#include "settings.h"

RETRO_BEGIN_DECLS

/**
  The keys of the keyboard, and which events they are for.
*/
typedef struct keyboard_input
{
   const input_host_t *host;     /* lent */
   settings_t *settings;         /* lent */
   input_map_t map;
   input_controllers_t controllers;

   /* Whether modifiers make another key of a key. Without it, Ctrl can be a
      fire button that is held while other keys are pressed. */
   bool use_modifiers;
   /* Y and Z are swapped. */
   bool is_qwertz;

   /* Some window managers send a Tab when the program gets the focus back
      after an Alt-Tab, which must not do anything. The latter sets this to 1,
      and the former has to make it 2 then. */
   uint8_t alt_tab_count;
} keyboard_input_t;

/* With what the settings have */
void keyboard_init(keyboard_input_t *keyboard, const input_host_t *host, settings_t *settings,
      bool is_qwertz);
void keyboard_free(keyboard_input_t *keyboard);
void keyboard_save(keyboard_input_t *keyboard);

void keyboard_event(keyboard_input_t *keyboard, int key, int modifiers, bool is_pressed,
      bool is_repeated);

int keyboard_find_event(const keyboard_input_t *keyboard, int mode, int key, int modifiers);
/* Whether there is one for just these modifiers */
bool keyboard_is_mapped(const keyboard_input_t *keyboard, int mode, int key, int modifiers);

/* False if this event can't be on a key */
bool keyboard_map(keyboard_input_t *keyboard, int event, int mode, int key, int modifiers);
void keyboard_erase(keyboard_input_t *keyboard, int event, int mode);
/* EVENT_NoType is for all of the mode. */
void keyboard_set_default(keyboard_input_t *keyboard, int event, int mode);

/* The keys of an event, as "Ctrl+A, F1"; empty if there are none */
void keyboard_describe(const keyboard_input_t *keyboard, int event, int mode, char *text,
      size_t size);

#define keyboard_enable_controllers(keyboard) \
   input_controllers_enable(&(keyboard)->controllers, &(keyboard)->map, true)

/* 'change' is false to only tell the player how it is. */
void keyboard_toggle_modifiers(keyboard_input_t *keyboard, bool change);

RETRO_END_DECLS

#endif /* KEYBOARD_INPUT_H */
