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

#ifndef APP_H
#define APP_H

#include <stddef.h>
#include <stdint.h>

#include <boolean.h>
#include <retro_common_api.h>

#include "audio_settings.h"
#ifdef CHEATCODE_SUPPORT
#include "cheats.h"
#endif
#include "console.h"
#include "display.h"
#include "emulation_worker.h"
#include "event_handler.h"
#include "fps_meter.h"
#include "fs_node.h"
#include "high_scores.h"
#include "image_file.h"
#include "md5_text.h"
#include "properties.h"
#include "rng.h"
#include "settings.h"
#include "snapshot.h"
#include "sound.h"
#include "state_manager.h"
#include "store.h"

RETRO_BEGIN_DECLS

struct app_gui;
struct app_dialogs;

typedef struct app_options
{
   const settings_option_t *settings;        /* these replace the ones in the store */
   size_t num_settings;
   const char *base_directory;               /* NULL for the usual one */
   bool is_base_in_program;                  /* it is where the program is */
} app_options_t;

/**
  The whole program: everything there is for the emulation of a ROM, and for
  the choice of one. It is for the main thread only.
*/
typedef struct app
{
   settings_t settings;
   store_t *store;                    /* NULL if nothing is kept */
   properties_set_t known_roms;

   display_t display;
   event_handler_t events;
   audio_settings_t audio_settings;
   sound_t *sound;
   state_manager_t states;
   rng_t rng;                         /* every console seeds it again */
#ifdef CHEATCODE_SUPPORT
   cheats_t cheats;
#endif
   image_reader_t images;
   snapshots_t snapshots;

   struct app_gui *gui;
   struct app_dialogs *dialogs;       /* those that are shown, or NULL */

   /* What is played; all of this belongs to the console. */
   console_t *console;                /* NULL if there is none */
   properties_t properties;
   fs_node_t rom;
   char rom_md5[MD5_TEXT_SIZE];       /* of the whole file */

   fs_node_t base_directory;
   fs_node_t state_directory;
   fs_node_t nvram_directory;
   fs_node_t cfg_directory;           /* of Distella */
   fs_node_t home_directory;
   fs_node_t user_directory;
   fs_node_t snapshot_save_directory; /* get these three with their functions */
   fs_node_t snapshot_load_directory;
   fs_node_t bezel_directory;
   fs_node_t cheat_file;
   fs_node_t palette_file;

   emulation_worker_t worker;         /* only in app_run() */
   fps_meter_t fps;
   bool has_used_launcher;
   bool has_lost_focus;               /* the launcher; not if it has just been closed */
   bool is_quitting;

   char error[256];
   char features[64];                 /* what was compiled in */
   char build[128];
} app_t;

/* What went wrong goes to the log. */
app_t *app_new(const app_options_t *options);
/* Does not save anything. */
void app_free(app_t *app);
void app_save(app_t *app);
/* Until the user quits */
void app_run(app_t *app);

/* Play a ROM. Returns NULL, or why that isn't possible, which is in the log then.
   'md5' may be NULL if it isn't known. */
const char *app_open_rom(app_t *app, const fs_node_t *rom, const char *md5);
/* The same one, or the next or previous one if there are several in the file */
const char *app_reload_rom(app_t *app, bool next);
/* In this directory, or for "" in the one of the settings */
bool app_open_launcher(app_t *app, const char *directory);
/* What is known about a ROM, or an error */
void app_describe_rom(app_t *app, const fs_node_t *rom, char *text, size_t size);

/* A console that isn't just what the launcher has left */
#define app_has_console(app) \
   ((app)->console && (app)->events.state != EVENT_STATE_LAUNCHER)

/* There is a window of the right kind for what the program does now. */
enum display_status app_open_window(app_t *app);
/* The one for the emulation, whatever it does */
enum display_status app_open_picture(app_t *app);

bool app_enter_debugger(app_t *app);
void app_leave_debugger(app_t *app);

/* Whether there are high scores for the current ROM, and where it has them; to be
   freed in any case */
bool app_read_high_score_props(app_t *app, high_score_props_t *props);
bool app_has_high_scores(app_t *app);

void app_take_snapshot(app_t *app, uint32_t number);

/* Directories: they are made if they aren't there. Those that are returned are as
   the settings say, and lent until the next call. */
void app_update_paths(app_t *app);
void app_set_user_directory(app_t *app, const char *path);
const fs_node_t *app_snapshot_save_directory(app_t *app);
const fs_node_t *app_snapshot_load_directory(app_t *app);
const fs_node_t *app_bezel_directory(app_t *app);
/* The user has colors of his own. */
bool app_has_user_palette(const app_t *app, bool say_error);

/* ---------------------------------------------------------------------- */
/* In app_host.c: what the parts need of each other                       */
/* ---------------------------------------------------------------------- */

display_host_t app_display_host(app_t *app);
event_host_t app_event_host(void);
sound_host_t app_sound_host(app_t *app);
console_host_t app_console_host(app_t *app);
/* For state_manager_init() */
void app_state_message(void *data, const char *text, bool is_wind);

/* The controllers are other ones. */
void app_controllers_changed(app_t *app);

RETRO_END_DECLS

#endif /* APP_H */
