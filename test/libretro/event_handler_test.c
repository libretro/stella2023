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
/*
  Checks what events do: the hotkeys for the settings, the states of the program,
  combos, and what the console gets.

  Build and run, from the top of the tree:

    cc -std=c89 -D_GNU_SOURCE -DHAVE_THREADS -DGUI_SUPPORT -DDEBUGGER_SUPPORT \
       -Isrc/emucore -Isrc/emucore/tia -Isrc/common -Isrc/common/tv_filters \
       -Ilibretro-common/include test/libretro/event_handler_test.c \
       src/common/adjustments.c src/common/event_actions.c \
       src/common/event_handler.c src/common/mouse_control.c \
       src/common/input_map.c src/common/input_names.c \
       src/common/input_tuning.c src/common/joystick_input.c \
       src/common/keyboard_input.c \
       src/common/combo_map.c src/common/json_text.c \
       src/common/rewind.c src/common/state_manager.c \
       src/emucore/console.c src/emucore/cart*.c \
       src/emucore/emulation_timing.c src/common/audio_queue.c \
       src/emucore/plus_rom.c src/emucore/controller_type.c \
       src/emucore/bankswitch.c src/emucore/rom_detect.c \
       src/emucore/md5_text.c src/emucore/thumbulator.c \
       src/emucore/properties.c src/emucore/def_props.c \
       src/emucore/machine.c \
       src/emucore/system.c src/emucore/switches.c src/emucore/m6502.c \
       src/emucore/m6532.c src/emucore/serializer.c \
       src/emucore/controller.c src/emucore/ctrl_*.c src/emucore/eeprom.c \
       src/emucore/tia/tia.c src/emucore/tia/tia_audio.c \
       src/emucore/tia/tia_input.c src/emucore/tia/delay_queue.c \
       src/emucore/tia/draw_counter_decodes.c \
       src/emucore/tia/frame-manager/frame_manager.c \
       src/emucore/settings.c src/common/audio_settings.c src/common/logger.c \
       libretro-common/formats/json/rjson.c \
       libretro-common/compat/compat_strcasestr.c \
       libretro-common/rthreads/rthreads.c \
       libretro-common/rthreads/retro_eventcount.c \
       libretro-common/queues/retro_spsc.c libretro-common/utils/md5.c \
       libretro-common/string/stdstring.c libretro-common/string/rstrtod.c \
       libretro-common/compat/compat_strl.c \
       libretro-common/encodings/encoding_utf.c -lpthread -lm -o event_handler_test \
       && ./event_handler_test
*/
#include <stdio.h>
#include <string.h>

#include "cart_create.h"
#include "event_actions.h"
#include "event_handler.h"
#include "input_names.h"

static int failures;
static settings_t settings;
static audio_settings_t audio;
static properties_t properties;
static state_manager_t states;
static event_handler_t handler;
static console_t *current;
static rng_t rng;
static uint8_t image[4096];
static char said[2000];
static bool is_message_shown;
static bool is_fullscreen;
static bool has_dialog;
static bool is_confirmed;
static enum event_request last_request;
static int last_winds;

static void check(bool ok, const char *what)
{
   if (ok)
      return;
   printf("FAILED: %s (\"%s\")\n", what, said);
   failures++;
}

static void check_said(const char *text)
{
   check(!strcmp(said, text), text);
   said[0] = '\0';
}

static void on_message(void *data, const char *text)
{
   (void)data;
   sprintf(said + strlen(said), "%s;", text);
}

static void on_gauge(void *data, const char *what, const char *text, int value, int min, int max)
{
   (void)data; (void)value; (void)min; (void)max;
   sprintf(said + strlen(said), "%s: %s;", what, text);
}
static void on_nothing(void *data)                     { (void)data; }
static bool on_question(void *data)                   { (void)data; return false; }
static bool on_format(void *data)                     { (void)data; return true; }
static void on_phosphor(void *data, bool enable, int blend)
{
   (void)data; (void)enable; (void)blend;
}
static void on_detected(void *data, bool enable)      { (void)data; (void)enable; }
static void on_audio(void *data, audio_queue_t *queue, const emulation_timing_t *timing)
{
   (void)data; (void)queue; (void)timing;
}
static void on_map(void *data, enum controller_type type, enum controller_jack jack,
      enum controller_type first, enum controller_type second)
{
   (void)data; (void)type; (void)jack; (void)first; (void)second;
}

/* 262 lines per frame, which are counted at $80 */
static console_t *make_console(cartridge_t **cart)
{
   static const uint8_t program[] = {
      0x78, 0xd8, 0xa2, 0xff, 0x9a,             /* sei; cld; ldx #$ff; txs */
      0xa9, 0x02, 0x85, 0x02, 0x85, 0x00,       /* lda #2; sta WSYNC; sta VSYNC */
      0x85, 0x02, 0x85, 0x02, 0x85, 0x02,       /* sta WSYNC (3 times) */
      0xa9, 0x00, 0x85, 0x00,                   /* lda #0; sta VSYNC */
      0xa2, 0xc8, 0x85, 0x02, 0xca, 0xd0, 0xfb, /* ldx #200; sta WSYNC; dex; bne */
      0xa2, 0x3a, 0x85, 0x02, 0xca, 0xd0, 0xfb, /* ldx #58; sta WSYNC; dex; bne */
      0xe6, 0x80, 0x4c, 0x05, 0xf0              /* inc $80; jmp */
   };
   cart_source_t source;
   console_config_t config;

   memset(image, 0xea, sizeof(image));
   memcpy(image, program, sizeof(program));
   image[4092] = 0x00;
   image[4093] = 0xf0;

   memset(&source, 0, sizeof(source));
   source.image    = image;
   source.size     = sizeof(image);
   source.path     = "game.bin";
   source.type     = "4K";
   source.settings = &settings;
   source.message  = on_message;
   strcpy(source.md5, "0123456789abcdef0123456789abcdef");
   *cart = cart_create(&source);

   memset(&config, 0, sizeof(config));
   config.host.message             = on_message;
   config.host.gauge               = on_gauge;
   config.host.open_video          = on_nothing;
   config.host.format_changed      = on_format;
   config.host.filter_changed      = on_nothing;
   config.host.set_phosphor        = on_phosphor;
   config.host.has_phosphor        = on_question;
   config.host.phosphor_detected   = on_detected;
   config.host.open_audio          = on_audio;
   config.host.map_controller      = on_map;
   config.host.controllers_changed = on_nothing;
   config.host.mode_changed        = on_nothing;
   config.host.is_recording        = on_question;
   config.settings                 = &settings;
   config.audio_settings           = &audio;
   config.properties               = &properties;
   config.cart                     = *cart;
   config.events                   = &handler.events;
   config.rng                      = &rng;
   config.seed                     = 1;
   config.rom_name                 = "game.bin";
   return console_new(&config);
}

static const char *const names[] = {
#define ADJUSTMENT(name, repeats, kind, value, change) #name,
#include "adjustment_list.h"
#undef ADJUSTMENT
   NULL
};

static console_t *on_console(void *data)    { (void)data; return current; }
static const char *on_key_name(int key)     { return key_name(key); }
static bool on_has_dialog(void *data)       { (void)data; return has_dialog; }
static void on_frame(void *data, uint64_t time) { (void)data; (void)time; }
static void on_update(void *data, uint64_t time) { (void)data; (void)time; }
static bool on_enter_debugger(void *data)   { (void)data; strcat(said, "debugger;"); return true; }

static void on_states(void *data, const char *text, bool is_wind)
{
   (void)data; (void)is_wind;
   sprintf(said + strlen(said), "%s;", text);
}

static void on_state(void *data, enum event_state state)
{
   (void)data;
   sprintf(said + strlen(said), "state %d;", (int)state);
}

static void on_adjust(void *data, enum adjustment what, int direction)
{
   (void)data;
   sprintf(said + strlen(said), "%s %d;", names[what], direction);
}

static bool on_ask(void *data, enum event_question question)
{
   (void)data;
   switch (question)
   {
      case ASK_IS_FULLSCREEN:
         return is_fullscreen;
      case ASK_IS_MESSAGE_SHOWN:
         return is_message_shown;
      case ASK_IS_CONFIRMED:
         return is_confirmed;
      default:
         return true;
   }
}

static void on_request(void *data, enum event_request request, int value)
{
   (void)data;
   last_request = request;
   if (request == REQUEST_TIME_MACHINE)
      last_winds = value;
}

static void make_handler(void)
{
   event_host_t host;

   memset(&host, 0, sizeof(host));
   host.input.console    = on_console;
   host.input.message    = on_message;
   host.input.gauge      = on_gauge;
   host.input.key_name   = on_key_name;
   host.input.has_dialog = on_has_dialog;
   host.dialog_update    = on_update;
   host.frame            = on_frame;
   host.state_changed    = on_state;
   host.enter_debugger   = on_enter_debugger;
   host.adjust           = on_adjust;
   host.ask              = on_ask;
   host.request          = on_request;
   event_handler_init(&handler, &host, NULL, &settings, &states, false);
}

static void press(int event)
{
   event_handler_send(&handler, event, 1, false);
   event_handler_send(&handler, event, 0, false);
}

#define get(event) events_get(&handler.events, event)

static void check_actions(void)
{
   int i, group, count = 0;
   const event_action_t *action;
   static uint8_t seen[EVENT_LAST_TYPE];

   for (i = 0; (action = event_action_get(EVENT_GROUP_EMULATION, i)); i++)
   {
      strcpy(said, action->text);
      check(!seen[action->event]++, "an event is listed once");
      check(action->group > EVENT_GROUP_EMULATION, "and is in a group");
   }
   for (group = EVENT_GROUP_MISC; group <= EVENT_GROUP_COMBO; group++)
   {
      int j;

      for (j = 0; event_action_get((enum event_group)group, j); j++)
         count++;
      check(j > 0, "no group is empty");
   }
   check(count == i, "all of them are in the groups");
   check(!event_action_get(EVENT_GROUP_MENU, -1), "there is none before the first");
   check(event_action_get(EVENT_GROUP_MENU, 0) != NULL, "the menu has some");
   said[0] = '\0';
}

static void check_no_console(void)
{
   int i, state;

   /* Whatever is pressed, wherever */
   for (state = 0; state <= EVENT_STATE_NONE; state++)
      for (i = 0; i < EVENT_LAST_TYPE; i++)
      {
         handler.state = (enum event_state)state;
         event_handler_send(&handler, i, 1, false);
         event_handler_send(&handler, i, 1, true);
         event_handler_send(&handler, i, 0, false);
         said[0] = '\0';
      }
}

static void check_joystick(void)
{
   event_handler_send(&handler, EVENT_LeftJoystickUp, 1, false);
   event_handler_send(&handler, EVENT_LeftJoystickLeft, 1, false);
   event_handler_send(&handler, EVENT_LeftJoystickDown, 1, false);
   check(!get(EVENT_LeftJoystickUp) && get(EVENT_LeftJoystickDown) && get(EVENT_LeftJoystickLeft),
         "not up and down at once");
   event_handler_send(&handler, EVENT_QTJoystickFourRight, 1, false);
   event_handler_send(&handler, EVENT_QTJoystickFourLeft, 1, false);
   check(!get(EVENT_QTJoystickFourRight) && get(EVENT_QTJoystickFourLeft), "the last joystick");
   handler.allow_all_directions = true;
   event_handler_send(&handler, EVENT_LeftJoystickUp, 1, false);
   check(get(EVENT_LeftJoystickUp) && get(EVENT_LeftJoystickDown), "unless it is allowed");
   handler.allow_all_directions = false;

   event_handler_set_state(&handler, EVENT_STATE_EMULATION);
   check(!get(EVENT_LeftJoystickUp), "nothing is held in another state");
   said[0] = '\0';

   settings_set(&settings, "holdjoy1", "uF");
   settings_set(&settings, "holdreset", "1");
   event_handler_send_startup(&handler);
   check(get(EVENT_RightJoystickUp) && get(EVENT_RightJoystickFire) && get(EVENT_ConsoleReset) &&
         !get(EVENT_RightJoystickLeft) && !get(EVENT_LeftJoystickUp), "what is held at the start");
   event_handler_reset(&handler, EVENT_STATE_EMULATION);
   said[0] = '\0';
}

static void check_switches(void)
{
   press(EVENT_ConsoleBlackWhite);
   check_said("B/W Mode;");
   check(!switches_is_set(&current->machine->switches, SWITCH_COLOR), "it is black and white");
   press(EVENT_ConsoleColorToggle);
   check_said("Color Mode;");
   press(EVENT_ConsoleLeftDiffToggle);
   press(EVENT_ConsoleLeftDiffToggle);
   check(strstr(said, "Left difficulty A;") && strstr(said, "Left difficulty B;"), "difficulties");
   said[0] = '\0';
}

static void check_hotkeys(void)
{
   is_message_shown = true;

   press(EVENT_VolumeIncrease);
   check_said("VOLUME 1;");
   event_handler_send(&handler, EVENT_VolumeDecrease, 1, true);
   check_said("VOLUME -1;");
   event_handler_send(&handler, EVENT_VidmodeRGB, 1, true);
   check_said("");
   press(EVENT_VidmodeRGB);
   check_said("NTSC_SELECT 1;");

   /* The one that was adjusted, the one after it that makes sense */
   press(EVENT_VolumeIncrease);
   press(EVENT_SettingDecrease);
   press(EVENT_NextSetting);
   press(EVENT_SettingIncrease);
   check_said("VOLUME 1;VOLUME -1;ZOOM 0;ZOOM 1;");
   press(EVENT_PreviousSetting);
   press(EVENT_PreviousSetting);
   check(strstr(said, "VOLUME 0;") == said, "back");
   said[0] = '\0';

   /* Only shown the first time */
   is_message_shown = false;
   handler.adjustment = ADJUST_VOLUME;
   event_handler_send(&handler, EVENT_SettingIncrease, 1, false);
   check_said("VOLUME 0;");
   is_message_shown = true;
   press(EVENT_SettingIncrease);
   check_said("VOLUME 1;");

   is_fullscreen = true;
   press(EVENT_VidmodeIncrease);
   check(handler.adjustment == ADJUST_FS_ASPECT, "there is no zoom in full screen");
   press(EVENT_ToggleGrabMouse);
   is_fullscreen = false;
   check_said("ZOOM 1;");

   /* One of its own, until something else is pressed */
   press(EVENT_NextPaletteAttribute);
   press(EVENT_SettingIncrease);
   press(EVENT_SettingIncrease);
   check_said("PALETTE_ATTRIBUTE_SELECT 1;PALETTE_ATTRIBUTE 1;PALETTE_ATTRIBUTE 1;");

   press(EVENT_NextSettingGroup);
   check_said("Input Devices & Ports settings;");
   press(EVENT_NextSettingGroup);
   press(EVENT_NextSettingGroup);
   press(EVENT_PreviousSettingGroup);
   check_said("Debug settings;Audio & Video settings;Debug settings;");
   press(EVENT_ToggleP0Bit);
   check_said("P0 disabled;");
   press(EVENT_ToggleColorLoss);
   check(handler.adjustment == ADJUST_COLOR_LOSS, "color loss is what is adjusted");
   said[0] = '\0';
   press(EVENT_IncreaseMouseAxesRange);
   check(strstr(said, "ange") != NULL, "the range of the mouse can be changed");
   said[0] = '\0';

   settings_set(&settings, "usemouse", "nonsense");
   press(EVENT_NextMouseAsController);
   check(last_request == REQUEST_UPDATE_CURSOR, "the cursor depends on it");
   check(strstr(said, "Mouse controls analog devices;") != NULL, "analog");
   said[0] = '\0';
   press(EVENT_PrevMouseAsController);
   check(strstr(said, "Mouse controls all devices;") != NULL, "all");
   said[0] = '\0';
   press(EVENT_NextState);
   check(handler.direct == ADJUST_STATE, "states are their own");
   said[0] = '\0';

   {
      int i, group;

      /* All of them can be reached and shown */
      for (group = 0; group < 3; group++)
      {
         for (i = 0; i < 60; i++)
            event_handler_send(&handler, EVENT_NextSetting, 1, false), said[0] = '\0';
         press(EVENT_NextSettingGroup);
         said[0] = '\0';
      }
   }
}

static void check_states(void)
{
   event_handler_set_state(&handler, EVENT_STATE_EMULATION);
   said[0] = '\0';
   press(EVENT_TogglePauseMode);
   check(!get(EVENT_TogglePauseMode) || handler.state == EVENT_STATE_EMULATION,
         "the keyboard and joysticks do that one");
   event_handler_change_state(&handler, EVENT_TogglePauseMode);
   check(handler.state == EVENT_STATE_PAUSE, "paused");
   press(EVENT_ExitMode);
   check(handler.state == EVENT_STATE_EMULATION, "and not");
   said[0] = '\0';

   settings_set(&settings, "autopause", "1");
   event_handler_focus(&handler, false);
   check(handler.state == EVENT_STATE_PAUSE, "nobody looks");
   event_handler_focus(&handler, true);
   check(handler.state == EVENT_STATE_EMULATION, "somebody does");
   said[0] = '\0';

   has_dialog = true;
   press(EVENT_Rewind10Menu);
   check(last_winds == -10 && handler.state == EVENT_STATE_TIME_MACHINE, "winds");
   event_handler_change_state(&handler, EVENT_TogglePlayBackMode);
   check(handler.state == EVENT_STATE_PLAYBACK, "playback");
   press(EVENT_ExitMode);
   check(handler.state == EVENT_STATE_TIME_MACHINE, "and back");
   press(EVENT_ExitMode);
   check(handler.state == EVENT_STATE_EMULATION, "and to the game");

   /* The answer decides */
   settings_set(&settings, "confirmexit", "1");
   settings_set(&settings, "exitlauncher", "1");
   press(EVENT_ExitMode);
   check(handler.state == EVENT_STATE_MESSAGE_MENU, "asked");
   said[0] = '\0';
   press(EVENT_ExitMode);
   check(handler.state == EVENT_STATE_EMULATION && last_request != REQUEST_OPEN_LAUNCHER, "not left");
   press(EVENT_ExitMode);
   is_confirmed = true;
   said[0]      = '\0';
   press(EVENT_ExitMode);
   check(last_request == REQUEST_OPEN_LAUNCHER, "left");
   said[0] = '\0';
   event_handler_send(&handler, EVENT_ExitGame, 0, false);
   check_said("");
   event_handler_set_state(&handler, EVENT_STATE_EMULATION);
   said[0]    = '\0';
   has_dialog = false;
}

static void check_combos(void)
{
   handler.combos.events[0][0] = EVENT_LeftJoystickFire;
   handler.combos.events[0][1] = EVENT_Combo2;
   handler.combos.events[0][2] = EVENT_ConsoleSelect;
   handler.combos.events[1][0] = EVENT_RightJoystickFire;
   handler.combos.events[1][1] = EVENT_Combo1;
   event_handler_send(&handler, EVENT_Combo1, 1, false);
   check(get(EVENT_LeftJoystickFire) && get(EVENT_RightJoystickFire) && get(EVENT_ConsoleSelect),
         "one within another");
   event_handler_send(&handler, EVENT_Combo1, 0, false);
   check(!get(EVENT_LeftJoystickFire) && !get(EVENT_RightJoystickFire) &&
         !get(EVENT_ConsoleSelect), "and all released");
}

static void check_mouse(void)
{
   int i;

   event_handler_mouse_move(&handler, 10, 20, 3, 4);
   check(!get(EVENT_MouseAxisXMove), "the first motion is not taken");
   event_handler_mouse_move(&handler, 11, 21, 1, -1);
   event_handler_mouse_button(&handler, MOUSE_BUTTON_LEFT, true, 11, 21);
   check(get(EVENT_MouseAxisXValue) == 11 && get(EVENT_MouseAxisYMove) == -1 &&
         get(EVENT_MouseButtonLeftValue), "the mouse");
   event_handler_update(&handler, 0);
   check(!get(EVENT_MouseAxisYMove) && get(EVENT_MouseAxisXValue) == 11, "a step is for one frame");

   event_handler_reset(&handler, EVENT_STATE_EMULATION);
   event_handler_send(&handler, EVENT_ConsoleReset, 1, false);
   for (i = 0; i < 29; i++)
      event_handler_update(&handler, 0);
   check(get(EVENT_ConsoleReset), "still held");
   event_handler_update(&handler, 0);
   check(!get(EVENT_ConsoleReset), "it is let go after the start");
   said[0] = '\0';
}

static void check_descriptions(void)
{
   char text[100];

   event_handler_erase(&handler, EVENT_ConsoleReset, EVENT_MODE_EMULATION);
   event_handler_describe(&handler, EVENT_ConsoleReset, EVENT_MODE_EMULATION, text, sizeof(text));
   strcpy(said, text);
   check_said("None");
   event_handler_set_default(&handler, EVENT_ConsoleReset, EVENT_MODE_EMULATION);
   event_handler_describe(&handler, EVENT_ConsoleReset, EVENT_MODE_EMULATION, text, sizeof(text));
   strcpy(said, text);
   check_said("f2");
}

int main(void)
{
   cartridge_t *cart;

   settings_init(&settings);
   audio_settings_init(&audio, &settings);
   properties_init(&properties);
   state_manager_init(&states, &settings, "/tmp/", on_states, NULL);
   make_handler();

   check_actions();
   check_no_console();
   event_handler_free(&handler);
   settings_free(&settings);
   settings_init(&settings);
   make_handler();

   current = make_console(&cart);
   event_handler_reset(&handler, EVENT_STATE_EMULATION);
   event_handler_use_mouse(&handler, "always");
   check_joystick();
   check_switches();
   check_hotkeys();
   check_states();
   check_combos();
   check_mouse();
   check_descriptions();

   console_delete(current);
   cartridge_delete(cart);
   event_handler_free(&handler);
   state_manager_free(&states);
   properties_free(&properties);
   settings_free(&settings);
   printf("%d failures\n", failures);
   return failures != 0;
}
