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

#include <compat/strl.h>
#include <features/features_cpu.h>

#include "app.h"
#include "app_gui.h"
#include "event_source_sdl.h"
#include "logger.h"
#include "platform_sdl.h"
#include "rom_file.h"
#include "serial_port.h"
#include "stella_db.h"
#include "tia.h"
#include "version.h"
#ifdef RETRON77
#include "settings_r77.h"
#endif

/* ---------------------------------------------------------------------- */
/* Paths                                                                  */
/* ---------------------------------------------------------------------- */

/* An empty path is none. */
static void set_path(fs_node_t *node, const char *path)
{
   if (*path)
      fs_node_init(node, path);
   else
      fs_node_free(node);
}

static void set_directory(fs_node_t *node, const char *path)
{
   set_path(node, path);
   if (!fs_node_is_directory(node))
      fs_node_make_directory(node);
}

static void set_in_base(app_t *app, fs_node_t *node, const char *name, bool is_directory)
{
   fs_node_copy(node, &app->base_directory);
   fs_node_append(node, name);
   if (is_directory && !fs_node_is_directory(node))
      fs_node_make_directory(node);
}

void app_update_paths(app_t *app)
{
   set_in_base(app, &app->state_directory, "state", true);
   set_in_base(app, &app->nvram_directory, "nvram", true);
#ifdef DEBUGGER_SUPPORT
   set_in_base(app, &app->cfg_directory, "cfg", true);
#endif
   set_in_base(app, &app->cheat_file, "stella.cht", false);
   set_in_base(app, &app->palette_file, "stella.pal", false);
}

void app_set_user_directory(app_t *app, const char *path)
{
   settings_set(&app->settings, "userdir", path);
   set_path(&app->user_directory, path);
}

static const fs_node_t *directory_of(app_t *app, fs_node_t *node, const char *key)
{
   const char *path = settings_get(&app->settings, key);

   if (*path)
      set_path(node, path);
   else
      fs_node_copy(node, &app->user_directory);
   if (!fs_node_is_directory(node))
      fs_node_make_directory(node);
   return node;
}

const fs_node_t *app_snapshot_save_directory(app_t *app)
{
   return directory_of(app, &app->snapshot_save_directory, "snapsavedir");
}

const fs_node_t *app_snapshot_load_directory(app_t *app)
{
   return directory_of(app, &app->snapshot_load_directory, "snaploaddir");
}

const fs_node_t *app_bezel_directory(app_t *app)
{
   return directory_of(app, &app->bezel_directory, "bezel.dir");
}

bool app_has_user_palette(const app_t *app, bool say_error)
{
   bool is_valid;
   fs_data_t file;

   if (fs_node_open(&app->palette_file, &file, 0))
      return false;
   is_valid = file.size == PALETTE_FILE_SIZE;
   fs_data_close(&file);
   if (!is_valid && say_error)
      fprintf(stderr, "ERROR: invalid palette file %s\n", fs_node_path(&app->palette_file));
   return is_valid;
}

/* ---------------------------------------------------------------------- */
/* Beginning and end                                                      */
/* ---------------------------------------------------------------------- */

static void load_config(app_t *app, const app_options_t *options)
{
   char *base = NULL;
   char *home = NULL;
   const char *user;

   fs_system_directories(&base, &home, options->base_directory, options->is_base_in_program);
   set_directory(&app->base_directory, base ? base : "");
   set_directory(&app->home_directory, home ? home : "");

   app->store            = stella_db_open(fs_node_path(&app->base_directory));
   app->known_roms.store = app->store;
   settings_load(&app->settings, app->store, options->settings, options->num_settings);

   /* This one doesn't depend on the options for the base directory. */
   user = settings_get(&app->settings, "userdir");
   set_directory(&app->user_directory, *user || !home ? user : home);
   free(base);
   free(home);

   logger_set_parameters(settings_get_int(&app->settings, "loglevel"),
         settings_get_bool(&app->settings, "logtoconsole"));
   logger_debug("Loading config options ...");
   app_update_paths(app);
}

static void describe_program(app_t *app)
{
   char library[48];

   strcpy(app->features, ""
#ifdef SOUND_SUPPORT
         "Sound "
#endif
#ifdef JOYSTICK_SUPPORT
         "Joystick "
#endif
#ifdef DEBUGGER_SUPPORT
         "Debugger "
#endif
#ifdef CHEATCODE_SUPPORT
         "Cheats "
#endif
#ifdef IMAGE_SUPPORT
         "Images "
#endif
#ifdef ZIP_SUPPORT
         "ZIP"
#endif
         );
   platform_describe(library, sizeof(library));
   sprintf(app->build, "Build %.20s, using %s [%s]", STELLA_BUILD, library, STELLA_PROCESSOR);
}

static void add_path(char *text, size_t size, const char *what, const fs_node_t *node)
{
   char *path = fs_node_short_path(node);

   strlcat(text, what, size);
   strlcat(text, "'", size);
   strlcat(text, path ? path : "", size);
   strlcat(text, "'\n", size);
   free(path);
}

static void log_config(const app_t *app)
{
   fs_node_t store = { NULL, NULL, 0, 0, FS_NOTHING };
   char text[4096];

   if (app->store)
      fs_node_init(&store, stella_db_path(app->store));
   strlcpy(text, "Stella " STELLA_VERSION "\n  Features: ", sizeof(text));
   strlcat(text, app->features, sizeof(text));
   strlcat(text, "\n  ", sizeof(text));
   strlcat(text, app->build, sizeof(text));
   strlcat(text, "\n\n", sizeof(text));
   add_path(text, sizeof(text), "Base directory:     ", &app->base_directory);
   add_path(text, sizeof(text), "State directory:    ", &app->state_directory);
   add_path(text, sizeof(text), "NVRam directory:    ", &app->nvram_directory);
   if (app->store)
      add_path(text, sizeof(text), "Persistence:        ", &store);
   else
      strlcat(text, "Persistence:        'none'\n", sizeof(text));
   add_path(text, sizeof(text), "Cheat file:         ", &app->cheat_file);
   add_path(text, sizeof(text), "Palette file:       ", &app->palette_file);
   logger_info(text);
   fs_node_free(&store);
}

/* Everything but the settings; the order matters. */
static bool create_parts(app_t *app)
{
   display_host_t display_host = app_display_host(app);
   event_host_t event_host     = app_event_host();
   sound_host_t sound_host     = app_sound_host(app);

   /* The size of the dialogs depends on the display. */
   if (!display_init(&app->display, &app->settings, &display_host))
   {
      logger_error("ERROR: Couldn't initialize SDL video");
      return false;
   }
#ifdef GUI_SUPPORT
   if (!(app->gui = app_gui_new(app)))
      return false;
#endif

   event_source_init();
   event_handler_init(&app->events, &event_host, app, &app->settings, &app->states,
         event_source_is_qwertz());
   console_load_controller_settings(&app->settings);
   properties_set_default_blend(settings_get(&app->settings, PHOSPHOR_SETTING_BLEND));

   if (!state_manager_init(&app->states, &app->settings, fs_node_path(&app->state_directory),
            app_state_message, app))
      return false;

   /* The sound device isn't opened until it is needed. */
   audio_settings_init(&app->audio_settings, &app->settings);
   if (!(app->sound = sound_new(&app->audio_settings, &sound_host)))
      return false;
#ifndef SOUND_SUPPORT
   audio_settings_set(&app->audio_settings, SETTING_AUDIO_ENABLED, false);
#endif

#ifdef CHEATCODE_SUPPORT
   cheats_read_file(&app->cheats, fs_node_path(&app->cheat_file));
#endif
   snapshots_init(&app->snapshots, &app->display);
#ifdef GUI_SUPPORT
   app_gui_create_dialogs(app->gui);
#endif

   /* The first port that is found is for the AtariVox-USB. */
   if (!*settings_get(&app->settings, "avoxport"))
   {
      char ports[SERIAL_PORT_MAX_NAMES][SERIAL_PORT_NAME_SIZE];

      if (serial_port_list(ports) > 0)
         settings_set(&app->settings, "avoxport", ports[0]);
   }
   return true;
}

app_t *app_new(const app_options_t *options)
{
   app_t *app = (app_t*)calloc(1, sizeof(*app));

   if (!app)
      return NULL;
   app->events.state   = EVENT_STATE_NONE;
   app->has_lost_focus = true;
   properties_init(&app->properties);
   properties_set_init(&app->known_roms);
   if (!settings_init(&app->settings))
   {
      free(app);
      return NULL;
   }
#ifdef RETRON77
   settings_r77_init(&app->settings);
#endif
   describe_program(app);
   logger_set_parameters(LOGGER_MAX, false);

   logger_always("Creating the OSystem ...");
   load_config(app, options);
   log_config(app);
   if (!create_parts(app))
   {
      logger_error("ERROR: Couldn't create OSystem");
      app_free(app);
      return NULL;
   }
   return app;
}

void app_save(app_t *app)
{
   display_save(&app->display);
   logger_debug("Saving config options ...");
   settings_save(&app->settings);
}

/* ---------------------------------------------------------------------- */
/* Consoles                                                               */
/* ---------------------------------------------------------------------- */

static void cart_message(void *data, const char *text)
{
   app_t *app = (app_t*)data;

   if (settings_mode_get_bool(&app->settings, "extaccess"))
      display_say(&app->display, text);
}

/* NULL if it isn't possible, for the reason in app->error. 'md5' is found if it is
   empty. */
static console_t *open_console(app_t *app, const fs_node_t *rom, char *md5,
      properties_t *properties)
{
   const char *error;
   console_config_t config;
   cart_source_t source;
   console_t *console = NULL;
   fs_data_t image;
   char *name;

   if ((error = rom_file_open(rom, &image)))
   {
      strlcpy(app->error, error, sizeof(app->error));
      return NULL;
   }
   if (!*md5)
      md5_text(image.data, image.size, md5);
   rom_file_load_properties(rom, md5, &app->known_roms);

   memset(&source, 0, sizeof(source));
   source.image    = image.data;
   source.size     = image.size;
   source.path     = fs_node_path(rom);
   source.settings = &app->settings;
   source.message  = cart_message;
   source.data     = app;
   strlcpy(source.md5, md5, sizeof(source.md5));

   memset(&config, 0, sizeof(config));
   name        = fs_node_name_with(rom, "");
   config.cart = console_open_cart(&source, name ? name : "", &app->known_roms, properties);
   free(name);
   fs_data_close(&image);
   if (!config.cart)
   {
      strlcpy(app->error, source.error, sizeof(app->error));
      return NULL;
   }

   /* Nothing is seen or heard while the format of the picture is detected. */
   sound_stop_wav(app->sound);
   sound_pause(app->sound, true);
   video_clear(&app->display.video);

   config.host           = app_console_host(app);
   config.settings       = &app->settings;
   config.audio_settings = &app->audio_settings;
   config.properties     = properties;
   config.events         = &app->events.events;
   config.rng            = &app->rng;
   config.seed           = (uint32_t)platform_ticks();
   config.rom_name       = fs_node_name(rom);
   if (!(console = console_new(&config)))
   {
      cartridge_delete(config.cart);
      strcpy(app->error, "Not enough memory for the console");
      return NULL;
   }

   if (config.cart->ops->set_nvram_file)
   {
      const char *directory = fs_node_path(&app->nvram_directory);
      const char *game      = properties_get(properties, PROP_CART_NAME);
      char *path            = (char*)malloc(strlen(directory) + strlen(game) + 1);

      if (path)
      {
         strcpy(path, directory);
         strcat(path, game);
         config.cart->ops->set_nvram_file(config.cart, path);
      }
      free(path);
   }
   return console;
}

static void delete_console(app_t *app, console_t *console)
{
   cartridge_t *cart = console->config.cart;

   /* It must not run again before another console has opened the sound device. */
   sound_pause(app->sound, true);
   console_delete(console);
   cartridge_delete(cart);
}

static void close_console(app_t *app)
{
   if (!app->console)
      return;
#ifdef CHEATCODE_SUPPORT
   cheats_close(&app->cheats, properties_get(&app->properties, PROP_CART_MD5));
#endif
#ifdef GUI_SUPPORT
   app_gui_console_closing(app->gui);
#endif
   delete_console(app, app->console);
   app->console = NULL;
}

void app_free(app_t *app)
{
   if (!app)
      return;
#ifdef GUI_SUPPORT
   if (app->gui)
      app_gui_free(app->gui);
   app->gui     = NULL;
   app->dialogs = NULL;
#endif
   if (app->console)
   {
      /* Their files are written with the help of the rest. */
      console_close_controllers(app->console);
      delete_console(app, app->console);
      app->console = NULL;
   }
   state_manager_free(&app->states);
   snapshots_free(&app->snapshots);
   image_reader_free(&app->images);
#ifdef CHEATCODE_SUPPORT
   cheats_free(&app->cheats);
#endif
   if (app->sound)
      sound_free(app->sound);
   display_free(&app->display);
   event_source_free();
   event_handler_free(&app->events);

   properties_free(&app->properties);
   properties_set_free(&app->known_roms);
   settings_free(&app->settings);
   if (app->store)
      app->store->close(app->store->data);

   fs_node_free(&app->rom);
   fs_node_free(&app->base_directory);
   fs_node_free(&app->state_directory);
   fs_node_free(&app->nvram_directory);
   fs_node_free(&app->cfg_directory);
   fs_node_free(&app->home_directory);
   fs_node_free(&app->user_directory);
   fs_node_free(&app->snapshot_save_directory);
   fs_node_free(&app->snapshot_load_directory);
   fs_node_free(&app->bezel_directory);
   fs_node_free(&app->cheat_file);
   fs_node_free(&app->palette_file);
   free(app);
}

static void describe_console(console_t *console, char *text, size_t size)
{
   const properties_t *properties = console->config.properties;
   bool is_swapped = !strcmp(properties_get(properties, PROP_CONSOLE_SWAP_PORTS), "YES");
   char controller[128];
   int i;

   strlcat(text, "  Cart Name:       ", size);
   strlcat(text, properties_get(properties, PROP_CART_NAME), size);
   strlcat(text, "\n  Cart MD5:        ", size);
   strlcat(text, properties_get(properties, PROP_CART_MD5), size);
   for (i = 0; i < 2; i++)
   {
      strlcat(text, i ? "\n  Controller 1:    " : "\n  Controller 0:    ", size);
      controller_describe(console->controllers[i], is_swapped, controller, sizeof(controller));
      strlcat(text, controller, size);
   }
   strlcat(text, "\n  Display Format:  ", size);
   strlcat(text, console_format_text(console), size);
   strlcat(text, "\n  Bankswitch Type: ", size);
   strlcat(text, console->config.cart->about, size);
   strlcat(text, "\n", size);
}

void app_describe_rom(app_t *app, const fs_node_t *rom, char *text, size_t size)
{
   char md5[MD5_TEXT_SIZE];
   properties_t properties;
   console_t *console;

   text[0] = md5[0] = '\0';
   properties_init(&properties);
   if ((console = open_console(app, rom, md5, &properties)))
   {
      describe_console(console, text, size);
      delete_console(app, console);
   }
   else
   {
      strlcpy(text, "ERROR: Couldn't get ROM info (", size);
      strlcat(text, app->error, size);
      strlcat(text, ")", size);
   }
   properties_free(&properties);
}

static void log_console(app_t *app)
{
   fs_node_t properties = { NULL, NULL, 0, 0, FS_NOTHING };
   char *path           = fs_node_short_path(&app->rom);
   char text[4096];

   strlcpy(text, "Game console created:\n  ROM file: ", sizeof(text));
   strlcat(text, path ? path : "", sizeof(text));
   strlcat(text, "\n", sizeof(text));
   free(path);

   path = fs_node_path_with(&app->rom, ".pro");
   if (path && fs_node_init(&properties, path) && fs_node_exists(&properties))
   {
      free(path);
      path = fs_node_short_path(&properties);
      strlcat(text, "  PRO file: ", sizeof(text));
      strlcat(text, path ? path : "", sizeof(text));
      strlcat(text, "\n", sizeof(text));
   }
   free(path);
   fs_node_free(&properties);

   strlcat(text, "\n", sizeof(text));
   describe_console(app->console, text, sizeof(text));
   logger_info(text);
}

/* What the player is told about the new console */
static void say_console(app_t *app, bool is_new)
{
   const console_t *console = app->console;
   const cartridge_t *cart  = console->config.cart;
   char text[256];

   if (!is_new)
   {
      if (cart->game[0])
         sprintf(text, "Multicart %.60s, loading ROM%.60s",
               bankswitch_list[cart->image_type].name, cart->game);
      else
         strcpy(text, "New console created");
   }
   else if (settings_mode_get_bool(&app->settings, "detectedinfo"))
      sprintf(text, "%.40s/%.40s - %.40s%s - %.20s", console->controllers[0]->name,
            console->controllers[1]->name, bankswitch_list[cart->image_type].name,
            plus_rom_is_valid(&cart->plus_rom) ? " PlusROM " : "",
            display_format_name(console->format));
   else if (!app->has_used_launcher)
      strcpy(text, "Stella " STELLA_VERSION);
   else
      return;
   display_say(&app->display, text);
}

/* A PlusROM is known by its nick and its ID on the server. */
static void check_plus_rom(app_t *app)
{
   static const char digits[] = "0123456789ABCDEF";
   const char *id;
   char text[256];

   if (!plus_rom_is_valid(&app->console->config.cart->plus_rom))
      return;
   if (!*settings_get(&app->settings, "plusroms.fixedid"))
   {
      char new_id[33];
      rng_t rng;
      int i;

      rng_seed(&rng, platform_ticks());
      for (i = 0; i < 32; i++)
         new_id[i] = digits[rng_next(&rng) % 16];
      new_id[32] = '\0';
      settings_set(&app->settings, "plusroms.fixedid", new_id);
      event_handler_change_state(&app->events, EVENT_PlusRomsSetupMode);
   }
   id = settings_get(&app->settings, "plusroms.id");
   if (!*id)
      id = settings_get(&app->settings, "plusroms.fixedid");
   sprintf(text, "PlusROM Nick: %.100s, ID: %.100s",
         settings_get(&app->settings, "plusroms.nick"), id);
   logger_info(text);
}

static const char *open_rom(app_t *app, bool is_new)
{
   properties_free(&app->properties);
   properties_init(&app->properties);
   if (!(app->console = open_console(app, &app->rom, app->rom_md5, &app->properties)))
   {
      char reason[sizeof(app->error)];

      strcpy(reason, app->error);
      strcpy(app->error, "ERROR: ");
      strlcat(app->error, reason, sizeof(app->error));
      logger_error(app->error);
      return app->error;
   }
   app_controllers_changed(app);
   app->events.allow_all_directions = settings_get_bool(&app->settings, "joyallow4");
#ifdef GUI_SUPPORT
   app_gui_console_opened(app->gui);
#endif

#ifdef CHEATCODE_SUPPORT
   cheats_open(&app->cheats, app->console, properties_get(&app->properties, PROP_CART_MD5),
         settings_get(&app->settings, "cheat"));
   /* Those that were on the command line are only meant for the first ROM. */
   if (*settings_get(&app->settings, "cheat"))
      settings_set(&app->settings, "cheat", "");
#endif
   event_handler_reset(&app->events, EVENT_STATE_EMULATION);
   event_handler_use_mouse(&app->events, settings_get(&app->settings, "usemouse"));
   if (app_open_window(app) != DISPLAY_OK)
   {
      event_handler_reset(&app->events, EVENT_STATE_LAUNCHER);
      strcpy(app->error, "ERROR: Couldn't create framebuffer for console");
      logger_error(app->error);
      return app->error;
   }
   console_open_audio(app->console);

   if (!strcmp(settings_get(&app->settings, "saveonexit"), "all")
         && settings_mode_get_bool(&app->settings, "timemachine"))
      event_handler_send(&app->events, EVENT_LoadAllStates, 1, false);

   if (!is_new)
      say_console(app, false);
   log_console(app);

   display_update_cursor(&app->display);
   event_handler_send_startup(&app->events);
   m6532_update(&app->console->machine->riot);
#ifdef DEBUGGER_SUPPORT
   if (settings_get_bool(&app->settings, "debug"))
      app_enter_debugger(app);
#endif
   if (is_new)
      say_console(app, true);
   check_plus_rom(app);
   return NULL;
}

const char *app_open_rom(app_t *app, const fs_node_t *rom, const char *md5)
{
   char new_md5[MD5_TEXT_SIZE];

   /* What is lent may belong to the old one. */
   strlcpy(new_md5, md5 ? md5 : "", sizeof(new_md5));
   event_handler_send_startup(&app->events);
   close_console(app);
   if (rom != &app->rom)
      fs_node_copy(&app->rom, rom);
   strcpy(app->rom_md5, new_md5);

   /* Some cartridges count how often they were switched on since they have been
      plugged in. */
   settings_set_int(&app->settings, "romloadcount", -1);
   return open_rom(app, true);
}

const char *app_reload_rom(app_t *app, bool next)
{
   settings_set_int(&app->settings, "romloadprev", next ? 0 : 1);
   event_handler_send_startup(&app->events);
   close_console(app);
   return open_rom(app, false);
}

bool app_open_launcher(app_t *app, const char *directory)
{
   bool is_open = false;

   close_console(app);
   sound_pause(app->sound, true);
   settings_set(&app->settings, "tmpromdir", directory);
#ifdef GUI_SUPPORT
   event_handler_reset(&app->events, EVENT_STATE_LAUNCHER);
   if (app_open_window(app) == DISPLAY_OK)
   {
      app_dialogs_show(app->dialogs);
      display_update_cursor(&app->display);
      is_open = true;
   }
   else
      logger_error("ERROR: Couldn't create launcher");
#endif
   if (is_open)
      app->has_used_launcher = true;
   app->has_lost_focus = !is_open;
   return is_open;
}

/* ---------------------------------------------------------------------- */
/* Windows                                                                */
/* ---------------------------------------------------------------------- */

enum display_status app_open_picture(app_t *app)
{
   const tia_t *tia = &app->console->machine->tia;
   bool is_wide     = settings_get_bool(&app->settings, "tia.correct_aspect");
   const char *name = properties_get(&app->properties, PROP_CART_NAME);
   enum display_status status;
   char title[256];

   sprintf(title, "Stella %s: \"%.200s\"", STELLA_VERSION, name);
   status = display_open(&app->display, title, DISPLAY_EMULATOR,
         is_wide ? TIA_VIEWABLE_WIDTH  : 2 * tia_width(tia),
         is_wide ? TIA_VIEWABLE_HEIGHT : tia_height(tia), false);
   if (status == DISPLAY_OK)
      display_show_stats(&app->display, settings_mode_get_bool(&app->settings, "stats"));
   return status;
}

enum display_status app_open_window(app_t *app)
{
   switch (app->events.state)
   {
      case EVENT_STATE_EMULATION:
      case EVENT_STATE_PAUSE:
      case EVENT_STATE_PLAYBACK:
      case EVENT_STATE_OPTIONS_MENU:
      case EVENT_STATE_COMMAND_MENU:
      case EVENT_STATE_TIME_MACHINE:
         return app_open_picture(app);
#ifdef GUI_SUPPORT
      case EVENT_STATE_LAUNCHER:
         return app_gui_open_launcher(app->gui);
#endif
#ifdef DEBUGGER_SUPPORT
      case EVENT_STATE_DEBUGGER:
         return app_gui_open_debugger(app->gui);
#endif
      default:
         logger_error("ERROR: Unknown emulation state in createFrameBuffer()");
         return DISPLAY_NOT_SUPPORTED;
   }
}

bool app_enter_debugger(app_t *app)
{
#ifdef DEBUGGER_SUPPORT
   enum display_status status;

   if (app->events.state == EVENT_STATE_DEBUGGER || !app_has_console(app))
      return false;

   /* This locks what it is going to change, so it has to be first. */
   app_debugger_begin(app->gui);
   event_handler_set_state(&app->events, EVENT_STATE_DEBUGGER);
   if ((status = app_open_window(app)) != DISPLAY_OK)
   {
      app_debugger_end(app->gui);
      event_handler_set_state(&app->events, EVENT_STATE_EMULATION);
      if (status == DISPLAY_TOO_LARGE)
         display_say_at(&app->display, "Debugger window too large for screen",
               MESSAGE_BOTTOM_CENTER, true);
      return false;
   }
   app_dialogs_show(app->dialogs);
   sound_mute(app->sound, true);
#else
   display_say_at(&app->display, "Debugger support not included", MESSAGE_BOTTOM_CENTER, true);
#endif
   return true;
}

void app_leave_debugger(app_t *app)
{
#ifdef DEBUGGER_SUPPORT
   if (app->events.state != EVENT_STATE_DEBUGGER)
      return;
   app_debugger_end(app->gui);
   event_handler_set_state(&app->events, EVENT_STATE_EMULATION);
   app_open_window(app);
   sound_mute(app->sound, false);
#else
   (void)app;
#endif
}

/* ---------------------------------------------------------------------- */

bool app_read_high_score_props(app_t *app, high_score_props_t *props)
{
   if (app_has_console(app))
      return high_score_props_read(props, properties_get(&app->properties, PROP_CART_HIGHSCORE));
#ifdef GUI_SUPPORT
   {
      properties_t properties;
      bool is_defined;

      properties_init(&properties);
      properties_set_find(&app->known_roms, app_gui_selected_md5(app->gui), &properties, false);
      is_defined = high_score_props_read(props, properties_get(&properties, PROP_CART_HIGHSCORE));
      properties_free(&properties);
      return is_defined;
   }
#else
   return high_score_props_read(props, "");
#endif
}

bool app_has_high_scores(app_t *app)
{
   high_score_props_t props;
   bool has_them = app_read_high_score_props(app, &props);

   high_score_props_free(&props);
   return has_them;
}

void app_take_snapshot(app_t *app, uint32_t number)
{
   snapshots_take(&app->snapshots, fs_node_path(app_snapshot_save_directory(app)), &app->rom,
         number);
}

/* ---------------------------------------------------------------------- */
/* The main loop                                                          */
/* ---------------------------------------------------------------------- */

/* Emulates until the picture is on the screen, and returns the microseconds that
   have passed for the console. */
static double run_emulation(app_t *app)
{
   console_t *console              = app->console;
   tia_t *tia                      = &console->machine->tia;
   const dispatch_result_t *result = &app->worker.result;
   bool has_frame                  = tia_new_frame_pending(tia);
   double cycles_per_second        = (double)console->timing.cycles_per_second;
   uint64_t cycles;

   /* The frame is taken before the worker goes on. */
   if (has_frame)
   {
      fps_meter_add(&app->fps, tia_frames_since_last_render(tia), cpu_features_get_time_usec());
      tia_render_to_frame_buffer(tia);
   }

   /* To show it may block, but the worker goes on until it is stopped, as the
      sound needs it. */
   emulation_worker_start(&app->worker, &console->timing, console->machine);
   if (has_frame)
      display_show_frame(&app->display, app->fps.fps);
   cycles = emulation_worker_stop(&app->worker);

   if (result->status == DISPATCH_OK)
   {
      if (app->events.is_frying)
         console_fry(console);
   }
   else
   {
#ifdef DEBUGGER_SUPPORT
      app_debugger_stopped(app->gui, result);
#else
      if (result->status == DISPATCH_FATAL)
         fprintf(stderr, "%s\n", result->message);
#endif
   }
   return (double)cycles * 1e6 / cycles_per_second;
}

void app_run(app_t *app)
{
   /* The time of the console, in microseconds */
   double console_time = (double)cpu_features_get_time_usec();
   /* Nobody signals this one, it is there to park on until a frame is due. */
   retro_eventcount_t frame_due;

   if (!retro_eventcount_init_lock_free(&frame_due) || !emulation_worker_init(&app->worker))
   {
      logger_error("ERROR: failed to initialize main loop");
      return;
   }
   fps_meter_reset(&app->fps, TIA_INITIAL_GARBAGE_FRAMES);

   for (;;)
   {
      bool was_emulation = app->events.state == EVENT_STATE_EMULATION;
      double max_lag     = 0;
      double now;

      event_source_poll(&app->events);
      event_handler_update(&app->events, platform_ticks());
      if (app->is_quitting)
         break;

      if (!was_emulation && app->events.state == EVENT_STATE_EMULATION)
      {
         fps_meter_reset(&app->fps, 0);
         console_time = (double)cpu_features_get_time_usec();
      }

      if (app->events.state == EVENT_STATE_EMULATION && app->console)
         console_time += run_emulation(app);
      else
      {
         /* States are played back as fast as they were made, and everything else
            has 60 Hz. */
         if (app->events.state == EVENT_STATE_PLAYBACK)
            console_time += tia_scanlines_last_frame(&app->console->machine->tia) * 76 * 1e6
                  / (double)app->console->timing.cycles_per_second;
         else
            console_time += 1e6 / 60;
         display_update(&app->display, 0);
      }

      now = (double)cpu_features_get_time_usec();
      if (app->console)
         max_lag = (double)app->console->timing.cycles_per_frame * 1e6
               / (double)app->console->timing.cycles_per_second;
      /* What is more than a frame late is never caught up with. */
      if (now - console_time > max_lag)
         console_time = now;
      else if (console_time > now)
      {
         int key = retro_eventcount_prepare_wait(&frame_due);

         retro_eventcount_commit_wait_deadline(&frame_due, key, (int64_t)(console_time - now));
      }
   }

   emulation_worker_free(&app->worker);
   retro_eventcount_free(&frame_due);
#ifdef CHEATCODE_SUPPORT
   if (app->console)
      cheats_close(&app->cheats, properties_get(&app->properties, PROP_CART_MD5));
   cheats_write_file(&app->cheats, fs_node_path(&app->cheat_file));
#endif
}
