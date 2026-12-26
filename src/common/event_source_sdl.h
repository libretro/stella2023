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

#ifndef EVENT_SOURCE_SDL_H
#define EVENT_SOURCE_SDL_H

#include <boolean.h>
#include <retro_common_api.h>

#include "event_handler.h"

RETRO_BEGIN_DECLS

/* Gets what happens to the window, the keyboard, the mouse and the joysticks
   from SDL. All of this is for the main thread only. */

void event_source_init(void);
/* Before the event handler, whose joysticks are gone then */
void event_source_free(void);
/* On the keyboard, Y and Z are swapped. */
bool event_source_is_qwertz(void);

/* All that happened since the last time */
void event_source_poll(event_handler_t *handler);
/* What is typed also comes as text, for dialogs. */
void event_source_enable_text(bool enable);

/* How the user knows a key, by its number; lent until the next call */
const char *event_source_key_name(int key);

void event_source_copy_text(const char *text);
/* NULL if there is none; to be given back with event_source_free_text() */
char *event_source_paste_text(void);
void event_source_free_text(char *text);

RETRO_END_DECLS

#endif /* EVENT_SOURCE_SDL_H */
