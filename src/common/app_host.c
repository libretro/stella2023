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

#include "app.h"
#include "app_gui.h"
#include "eeprom.h"
#include "event_source_sdl.h"
#include "file_lend.h"
#include "serial_port.h"

#define app_of(data)          ((app_t*)(data))
/* That of the event handler, whose functions get itself */
#define app_of_events(data)   ((app_t*)((event_handler_t*)(data))->owner)

/* ---------------------------------------------------------------------- */
/* Messages, for all of them                                              */
/* ---------------------------------------------------------------------- */

static void say(void *data, const char *text)
{
   display_say(&app_of(data)->display, text);
}

static void show_gauge(void *data, const char *what, const char *text, int value, int min,
      int max)
{
   display_gauge(&app_of(data)->display, what, text, (float)value, (float)min, (float)max);
}

/* ---------------------------------------------------------------------- */
/* The display                                                            */
/* ---------------------------------------------------------------------- */

static enum event_state display_state(void *data)
{
   return app_of(data)->events.state;
}

static console_t *display_console(void *data)
{
   return app_of(data)->console;
}

static bool pause_sound(void *data, bool pause)
{
   return sound_pause(app_of(data)->sound, pause);
}

static void reopen_window(void *data)
{
   app_open_window(app_of(data));
}

static void end_playback(void *data)
{
   event_handler_enter_menu(&app_of(data)->events, EVENT_STATE_TIME_MACHINE);
}

static void load_palette(void *data, palette_t *palette)
{
   app_t *app = app_of(data);
   fs_data_t file;

   if (app_has_user_palette(app, true) && !fs_node_open(&app->palette_file, &file, 0))
   {
      palette_load_user(palette, file.data, file.size);
      fs_data_close(&file);
   }
}

static const char *bezel_directory(void *data)
{
   return fs_node_path(app_bezel_directory(app_of(data)));
}

static void take_snapshot(void *data)
{
#ifdef IMAGE_SUPPORT
   app_take_snapshot(app_of(data), 0);
#else
   (void)data;
#endif
}

static bool load_image(void *data, const char *path, video_surface_t *surface)
{
#ifdef IMAGE_SUPPORT
   return !image_load(&app_of(data)->images, path, surface, NULL, 0);
#else
   (void)data;
   (void)path;
   (void)surface;
   return false;
#endif
}

#ifdef GUI_SUPPORT
static bool update_dialogs(void *data)
{
   return app_dialogs_update(app_of(data)->dialogs);
}

static void draw_dialogs(void *data, bool all)
{
   app_dialogs_draw(app_of(data)->dialogs, all);
}

static void render_dialogs(void *data)
{
   app_dialogs_render(app_of(data)->dialogs);
}

static bool can_resize_dialogs(void *data)
{
   return app_dialogs_can_resize(app_of(data)->dialogs);
}
#else
static bool update_dialogs(void *data)          { (void)data; return false; }
static void draw_dialogs(void *data, bool all)  { (void)data; (void)all; }
static void render_dialogs(void *data)          { (void)data; }
static bool can_resize_dialogs(void *data)      { (void)data; return true; }
#endif

display_host_t app_display_host(app_t *app)
{
   display_host_t host;

   memset(&host, 0, sizeof(host));
   host.data               = app;
   host.audio_settings     = &app->audio_settings;
   host.states             = &app->states;
   host.state              = display_state;
   host.console            = display_console;
   host.pause_sound        = pause_sound;
   host.reopen             = reopen_window;
   host.end_playback       = end_playback;
   host.load_palette       = load_palette;
   host.bezel_directory    = bezel_directory;
   host.take_snapshot      = take_snapshot;
   host.load_image         = load_image;
   host.update_dialogs     = update_dialogs;
   host.draw_dialogs       = draw_dialogs;
   host.render_dialogs     = render_dialogs;
   host.can_resize_dialogs = can_resize_dialogs;
   return host;
}

/* ---------------------------------------------------------------------- */
/* The sound and the states                                               */
/* ---------------------------------------------------------------------- */

static void sound_enabled(void *data)
{
   if (app_of(data)->console)
      console_open_audio(app_of(data)->console);
}

sound_host_t app_sound_host(app_t *app)
{
   sound_host_t host;

   host.data    = app;
   host.message = say;
   host.gauge   = show_gauge;
   host.enabled = sound_enabled;
   return host;
}

void app_state_message(void *data, const char *text, bool is_wind)
{
   enum event_state state = app_of(data)->events.state;

   /* The time machine shows it by itself. */
   if (!is_wind || (state != EVENT_STATE_TIME_MACHINE && state != EVENT_STATE_PLAYBACK))
      say(data, text);
}

/* ---------------------------------------------------------------------- */
/* The console                                                            */
/* ---------------------------------------------------------------------- */

static void open_picture(void *data)
{
   if (app_of(data)->console)
      app_open_picture(app_of(data));
}

static bool format_changed(void *data)
{
   app_t *app = app_of(data);

   if (!app->console || !event_handler_has_picture(&app->events))
      return false;
   app_open_picture(app);
   fps_meter_reset(&app->fps, 0);
   return true;
}

static void filter_changed(void *data)
{
   tia_view_update_scaling(&app_of(data)->display);
}

static void set_phosphor(void *data, bool enable, int blend)
{
   picture_enable_phosphor(&app_of(data)->display.view.picture, enable, blend);
}

static bool has_phosphor(void *data)
{
   return app_of(data)->display.view.picture.phosphor;
}

static void phosphor_detected(void *data, bool enable)
{
   set_phosphor(data, enable, -1);
}

static void open_audio(void *data, audio_queue_t *queue, const emulation_timing_t *timing)
{
   sound_open(app_of(data)->sound, queue, timing);
}

static void map_controller(void *data, enum controller_type type, enum controller_jack jack,
      enum controller_type first, enum controller_type second)
{
   event_handler_t *events = &app_of(data)->events;

   input_controllers_define(&events->keyboard.controllers, type, jack, first, second);
   input_controllers_define(&events->joysticks.controllers, type, jack, first, second);
}

void app_controllers_changed(app_t *app)
{
   keyboard_enable_controllers(&app->events.keyboard);
   joysticks_enable_controllers(&app->events.joysticks);
   event_handler_use_mouse(&app->events, settings_get(&app->settings, "usemouse"));
}

static void controllers_changed(void *data)
{
   app_t *app = app_of(data);

   /* The first ones of a console are there before it is handed over. */
   if (!app->console)
      return;
#ifdef GUI_SUPPORT
   app_gui_controllers_changed(app->gui);
#endif
   app_controllers_changed(app);
}

static void mode_changed(void *data)
{
   app_t *app = app_of(data);

   display_show_stats(&app->display, settings_mode_get_bool(&app->settings, "stats"));
   state_manager_mode_changed(&app->states);
}

static bool is_recording(void *data)
{
   return app_of(data)->states.is_recording;
}

/* ---------------------------------------------------------------------- */

static void controller_message(void *data, const char *text, bool force)
{
   if (force || settings_mode_get_bool(&app_of(data)->settings, "extaccess"))
      say(data, text);
}

/* A file that comes with a controller; to be freed */
static char *path_in(const fs_node_t *directory, const char *file)
{
   const char *path = fs_node_path(directory);
   char *whole      = (char*)malloc(strlen(path) + strlen(file) + 1);

   if (whole)
   {
      strcpy(whole, path);
      strcat(whole, file);
   }
   return whole;
}

static void play_wav(void *data, const char *file, uint32_t position, uint32_t length)
{
   char *path = path_in(&app_of(data)->base_directory, file);

   if (path)
      sound_play_wav(app_of(data)->sound, path, position, length);
   free(path);
}

static void stop_wav(void *data)
{
   sound_stop_wav(app_of(data)->sound);
}

static uint32_t wav_size(void *data)
{
   return sound_wav_size(app_of(data)->sound);
}

static bool file_exists(void *data, const char *file)
{
   char *path = path_in(&app_of(data)->base_directory, file);
   bool is_there = path && fs_system_can_access(path, 0);

   free(path);
   return is_there;
}

static void picture_place(void *data, int rect[4])
{
   const video_rect_t *image = &app_of(data)->display.mode.image;

   rect[0] = image->x;
   rect[1] = image->y;
   rect[2] = image->w;
   rect[3] = image->h;
}

static char *eeprom_path(void *data, enum controller_type type)
{
   return path_in(&app_of(data)->nvram_directory, type == CONTROLLER_ATARIVOX ?
         "atarivox_eeprom.dat" : "savekey_eeprom.dat");
}

static bool read_eeprom(void *data, enum controller_type type, uint8_t *contents)
{
   char *path = eeprom_path(data, type);
   struct file_lend file;
   bool is_valid = false;

   if (path && file_lend_open(&file, path))
   {
      /* Only a complete one */
      if ((is_valid = file.size == EEPROM_SIZE))
         memcpy(contents, file.data, EEPROM_SIZE);
      file_lend_close(&file);
   }
   free(path);
   return is_valid;
}

static void write_eeprom(void *data, enum controller_type type, const uint8_t *contents)
{
   char *path        = eeprom_path(data, type);
   intfstream_t *out = path ? file_create(path) : NULL;
   bool is_done      = false;

   if (out)
   {
      is_done = intfstream_write(out, contents, EEPROM_SIZE) == EEPROM_SIZE;
      is_done = intfstream_close(out) == 0 && is_done;
      free(out);
   }
   free(path);
   if (!is_done)
      fprintf(stderr, "ERROR writing the EEPROM of a SaveKey or AtariVox\n");
}

console_host_t app_console_host(app_t *app)
{
   console_host_t host;

   memset(&host, 0, sizeof(host));
   host.data                     = app;
   host.message                  = say;
   host.gauge                    = show_gauge;
   host.open_video               = open_picture;
   host.format_changed           = format_changed;
   host.filter_changed           = filter_changed;
   host.set_phosphor             = set_phosphor;
   host.has_phosphor             = has_phosphor;
   host.phosphor_detected        = phosphor_detected;
   host.open_audio               = open_audio;
   host.map_controller           = map_controller;
   host.controllers_changed      = controllers_changed;
   host.mode_changed             = mode_changed;
   host.is_recording             = is_recording;

   host.controllers.data         = app;
   host.controllers.message      = controller_message;
   host.controllers.play_wav     = play_wav;
   host.controllers.stop_wav     = stop_wav;
   host.controllers.wav_size     = wav_size;
   host.controllers.file_exists  = file_exists;
   host.controllers.picture      = picture_place;
   host.controllers.serial_open  = serial_port_open;
   host.controllers.serial_close = serial_port_close;
   host.controllers.serial_cts   = serial_port_cts;
   host.controllers.serial_read  = serial_port_read;
   host.controllers.serial_write = serial_port_write;
   host.controllers.eeprom_read  = read_eeprom;
   host.controllers.eeprom_write = write_eeprom;
   return host;
}

/* ---------------------------------------------------------------------- */
/* The input                                                              */
/* ---------------------------------------------------------------------- */

static console_t *input_console(void *data)
{
   return app_of_events(data)->console;
}

static void input_message(void *data, const char *text)
{
   say(app_of_events(data), text);
}

static void input_gauge(void *data, const char *what, const char *text, int value, int min,
      int max)
{
   show_gauge(app_of_events(data), what, text, value, min, max);
}

static bool has_dialog(void *data)
{
   return app_of_events(data)->dialogs != NULL;
}

#ifdef GUI_SUPPORT
static void dialog_key(void *data, int key, int modifiers, bool is_pressed, bool is_repeated)
{
   app_dialogs_key(app_of_events(data)->dialogs, key, modifiers, is_pressed, is_repeated);
}

static void dialog_button(void *data, int stick, int button, bool is_pressed)
{
   app_dialogs_button(app_of_events(data)->dialogs, stick, button, is_pressed);
}

static void dialog_axis(void *data, int stick, int axis, int dir, int button)
{
   app_dialogs_axis(app_of_events(data)->dialogs, stick, axis, dir, button);
}

static void dialog_hat(void *data, int stick, int hat, int dir, int button)
{
   app_dialogs_hat(app_of_events(data)->dialogs, stick, hat, dir, button);
}

static void dialog_text(void *data, char text)
{
   app_dialogs_text(app_of_events(data)->dialogs, text);
}

static void dialog_mouse_move(void *data, int x, int y)
{
   app_dialogs_mouse_move(app_of_events(data)->dialogs, x, y);
}

static void dialog_mouse_button(void *data, enum mouse_button button, bool is_pressed, int x,
      int y)
{
   app_dialogs_mouse_button(app_of_events(data)->dialogs, button, is_pressed, x, y);
}

static void dialog_update(void *data, uint64_t time)
{
   app_dialogs_time(app_of_events(data)->dialogs, time);
}
#endif

static void frame_begins(void *data, uint64_t time)
{
   app_t *app = app_of_events(data);

#ifdef CHEATCODE_SUPPORT
   cheats_update(&app->cheats);
#endif
#ifdef IMAGE_SUPPORT
   /* A part of the time makes the names differ. */
   if (snapshots_is_due(&app->snapshots))
      app_take_snapshot(app, (uint32_t)time >> 10);
#endif
   (void)app;
   (void)time;
}

static void state_changed(void *data, enum event_state state)
{
   app_t *app = app_of_events(data);

   if (state == EVENT_STATE_EMULATION || state == EVENT_STATE_PLAYBACK)
      sound_pause(app->sound, false);
   else if (state == EVENT_STATE_PAUSE)
      sound_pause(app->sound, true);

#ifdef GUI_SUPPORT
   app->dialogs = app_gui_dialogs(app->gui, state);
#endif
   /* In the emulation, the keyboard is just one large joystick. */
   if (state != EVENT_STATE_NONE)
      event_source_enable_text(app->dialogs != NULL);
   display_state_changed(&app->display);
   display_update_cursor(&app->display);
}

static bool enter_debugger(void *data)
{
   return app_enter_debugger(app_of_events(data));
}

static void adjust(void *data, enum adjustment what, int direction)
{
   app_t *app = app_of_events(data);

   if (what == ADJUST_VOLUME)
      sound_change_volume(app->sound, direction);
   else if (what == ADJUST_MUTE)
      sound_toggle_mute(app->sound);
   else
      display_adjust(&app->display, what, direction);
}

static bool ask(void *data, enum event_question question)
{
   app_t *app = app_of_events(data);

   switch (question)
   {
      case ASK_IS_FULLSCREEN:
         return video_is_fullscreen(&app->display.video);
      case ASK_CAN_GRAB_MOUSE:
         return display_can_grab_mouse(&app->display);
      case ASK_IS_MESSAGE_SHOWN:
         return app->display.message.is_shown;
      case ASK_HAS_LAUNCHER:
         return app->has_used_launcher;
      case ASK_HAS_LOST_FOCUS:
      {
         bool had_lost_focus = app->has_lost_focus;

         app->has_lost_focus = true;
         return had_lost_focus;
      }
      case ASK_HAS_HIGH_SCORES:
#ifdef GUI_SUPPORT
         return app_has_high_scores(app);
      case ASK_IS_CONFIRMED:
         return app_gui_is_confirmed(app->gui);
#endif
#ifdef DEBUGGER_SUPPORT
      case ASK_CAN_LEAVE_DEBUGGER:
         return app_debugger_can_leave(app->gui);
#endif
      default:
         break;
   }
   return false;
}

static void request(void *data, enum event_request what, int value)
{
   app_t *app         = app_of_events(data);
   display_t *display = &app->display;

   switch (what)
   {
      case REQUEST_PAUSE_SOUND:
         sound_pause(app->sound, value != 0);
         break;
      case REQUEST_UPDATE_PICTURE:
         display_update(display, DISPLAY_RERENDER);
         break;
      case REQUEST_UPDATE_CURSOR:
         display_update_cursor(display);
         break;
      case REQUEST_UPDATE_PALETTE:
         display_set_ui_palette(display);
         display_update(display, DISPLAY_REDRAW);
         break;
      case REQUEST_SNAPSHOT:
         display->view.has_snapshot = true;
         break;
      case REQUEST_LOAD_ROM:
         app_reload_rom(app, value != 0);
         break;
      case REQUEST_LEAVE_DEBUGGER:
         app_leave_debugger(app);
         break;
      case REQUEST_OPEN_LAUNCHER:
         app_open_launcher(app, "");
         break;
      case REQUEST_QUIT:
         app->is_quitting = true;
         break;
#ifdef IMAGE_SUPPORT
      case REQUEST_SNAPSHOTS:
         snapshots_toggle(&app->snapshots, value != 0);
         break;
      case REQUEST_STOP_SNAPSHOTS:
         snapshots_stop(&app->snapshots);
         break;
#endif
#ifdef DEBUGGER_SUPPORT
      case REQUEST_SAVE_DEBUGGER:
         app_debugger_save(app->gui);
         break;
#endif
#ifdef GUI_SUPPORT
      case REQUEST_SHOW_DIALOG:
         app_dialogs_show(app->dialogs);
         break;
      case REQUEST_CLOSE_DIALOG:
         app_dialogs_close(app->dialogs);
         break;
      case REQUEST_RELOAD_DIALOG:
         if (app->dialogs)
            app_dialogs_reload(app->dialogs);
         break;
      case REQUEST_CLOSE_LAUNCHER:
         app_gui_close_launcher(app->gui);
         break;
      case REQUEST_TIME_MACHINE:
         app_gui_set_winds(app->gui, value);
         break;
      case REQUEST_ASK_EXIT:
         app_gui_ask_exit(app->gui, value != 0);
         break;
#endif
      default:
         break;
   }
}

event_host_t app_event_host(void)
{
   event_host_t host;

   memset(&host, 0, sizeof(host));
   host.input.console       = input_console;
   host.input.message       = input_message;
   host.input.gauge         = input_gauge;
   host.input.key_name      = event_source_key_name;
   host.input.has_dialog    = has_dialog;
#ifdef GUI_SUPPORT
   host.input.dialog_key    = dialog_key;
   host.input.dialog_button = dialog_button;
   host.input.dialog_axis   = dialog_axis;
   host.input.dialog_hat    = dialog_hat;
   host.dialog_text         = dialog_text;
   host.dialog_mouse_move   = dialog_mouse_move;
   host.dialog_mouse_button = dialog_mouse_button;
   host.dialog_update       = dialog_update;
#endif
   host.frame               = frame_begins;
   host.state_changed       = state_changed;
   host.enter_debugger      = enter_debugger;
   host.adjust              = adjust;
   host.ask                 = ask;
   host.request             = request;
   return host;
}
