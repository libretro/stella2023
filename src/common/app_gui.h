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

#ifndef APP_GUI_H
#define APP_GUI_H

#include <retro_common_api.h>

#include "app.h"
#include "dispatch_result.h"

/**
  What the program needs of its dialogs, its launcher and its debugger. The
  functions for 'dialogs' are for the ones of a state of the program.

  Without GUI_SUPPORT there are none, and without DEBUGGER_SUPPORT there is no
  debugger.
*/
typedef struct app_gui app_gui_t;
typedef struct app_dialogs app_dialogs_t;

#ifdef GUI_SUPPORT

RETRO_BEGIN_DECLS

/* The display has its fonts after that. The dialogs need everything else. */
app_gui_t *app_gui_new(app_t *app);
void app_gui_create_dialogs(app_gui_t *gui);
void app_gui_free(app_gui_t *gui);

/* app->console is a new one, will be gone, or has other controllers. */
void app_gui_console_opened(app_gui_t *gui);
void app_gui_console_closing(app_gui_t *gui);
void app_gui_controllers_changed(app_gui_t *gui);

/* NULL if that state has none */
app_dialogs_t *app_gui_dialogs(app_gui_t *gui, enum event_state state);

enum display_status app_gui_open_launcher(app_gui_t *gui);
void app_gui_close_launcher(app_gui_t *gui);
/* Of the ROM that is selected there; lent */
const char *app_gui_selected_md5(app_gui_t *gui);

void app_gui_ask_exit(app_gui_t *gui, bool loses_progress);
bool app_gui_is_confirmed(app_gui_t *gui);
void app_gui_set_winds(app_gui_t *gui, int winds);

void app_dialogs_show(app_dialogs_t *dialogs);
void app_dialogs_close(app_dialogs_t *dialogs);
void app_dialogs_reload(app_dialogs_t *dialogs);
/* Whether they must be drawn */
bool app_dialogs_update(app_dialogs_t *dialogs);
void app_dialogs_draw(app_dialogs_t *dialogs, bool all);
void app_dialogs_render(app_dialogs_t *dialogs);
bool app_dialogs_can_resize(app_dialogs_t *dialogs);

void app_dialogs_time(app_dialogs_t *dialogs, uint64_t time);
void app_dialogs_key(app_dialogs_t *dialogs, int key, int modifiers, bool is_pressed,
      bool is_repeated);
void app_dialogs_text(app_dialogs_t *dialogs, char text);
void app_dialogs_button(app_dialogs_t *dialogs, int stick, int button, bool is_pressed);
void app_dialogs_axis(app_dialogs_t *dialogs, int stick, int axis, int dir, int button);
void app_dialogs_hat(app_dialogs_t *dialogs, int stick, int hat, int dir, int button);
void app_dialogs_mouse_move(app_dialogs_t *dialogs, int x, int y);
void app_dialogs_mouse_button(app_dialogs_t *dialogs, enum mouse_button button,
      bool is_pressed, int x, int y);

#ifdef DEBUGGER_SUPPORT
enum display_status app_gui_open_debugger(app_gui_t *gui);
/* Before it is entered, and when it is left */
void app_debugger_begin(app_gui_t *gui);
void app_debugger_end(app_gui_t *gui);
bool app_debugger_can_leave(app_gui_t *gui);
void app_debugger_save(app_gui_t *gui);
/* The emulation has stopped at something, or can't go on. */
void app_debugger_stopped(app_gui_t *gui, const dispatch_result_t *result);
void app_debugger_break_at(app_gui_t *gui, const char *address);
#endif

RETRO_END_DECLS

#endif /* GUI_SUPPORT */

#endif /* APP_GUI_H */
