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
  Checks what keys and joysticks do: the defaults, the settings and those of
  older versions, plugging in and out, and what is sent for them.

  Build and run, from the top of the tree:

    cc -std=c89 -D_GNU_SOURCE -DGUI_SUPPORT -DDEBUGGER_SUPPORT \
       -Isrc/emucore -Isrc/emucore/tia -Isrc/common \
       -Ilibretro-common/include test/libretro/input_test.c \
       src/common/input_map.c src/common/input_names.c \
       src/common/input_tuning.c src/common/joystick_input.c \
       src/common/combo_map.c src/common/json_text.c \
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
       libretro-common/queues/retro_spsc.c libretro-common/utils/md5.c \
       libretro-common/string/stdstring.c libretro-common/string/rstrtod.c \
       libretro-common/compat/compat_strl.c \
       libretro-common/encodings/encoding_utf.c -lm -o input_test \
       && ./input_test
*/
#include <stdio.h>

/* For its defaults */
#include "../../src/common/keyboard_input.c"

#include "combo_map.h"
#include "input_tuning.h"
#include "joystick_input.h"

static int failures;
static settings_t settings;
static events_t events;
static console_t console;
static controller_t controllers[2];
static keyboard_input_t keyboard;
static joystick_input_t joysticks;
static enum event_state state;
static char sent[400];
static int closed;

static void check(bool ok, const char *what)
{
   if (ok)
      return;
   printf("FAILED: %s (\"%s\")\n", what, sent);
   failures++;
}

static void check_sent(const char *text)
{
   check(!strcmp(sent, text), text);
   sent[0] = '\0';
}

static enum event_state on_state(void *data)     { (void)data; return state; }
static console_t *on_console(void *data)         { (void)data; return &console; }
static bool on_change(void *data, int event)     { (void)data; return event == EVENT_Quit; }
static bool on_has_dialog(void *data)            { (void)data; return true; }
static const char *on_key_name(int key)          { return key_name(key); }
static void on_close(void *handle)               { (void)handle; closed++; }

static void on_event(void *data, int event, int value, bool is_repeated)
{
   (void)data; (void)is_repeated;
   sprintf(sent + strlen(sent), "%s %d;", event_name(event), value);
}

static void on_message(void *data, const char *text)
{
   (void)data;
   strcpy(sent, text);
}

static void on_gauge(void *data, const char *what, const char *text, int value, int min, int max)
{
   (void)data;
   sprintf(sent, "%s: %s (%d of %d to %d)", what, text, value, min, max);
}

static void on_dialog_key(void *data, int key, int modifiers, bool is_pressed, bool is_repeated)
{
   (void)data; (void)modifiers; (void)is_repeated;
   sprintf(sent + strlen(sent), "key %s %d;", key_name(key), is_pressed);
}

static void on_dialog_button(void *data, int stick, int button, bool is_pressed)
{
   (void)data;
   sprintf(sent + strlen(sent), "button %d %d %d;", stick, button, is_pressed);
}

static void on_dialog_axis(void *data, int stick, int axis, int dir, int button)
{
   (void)data; (void)button;
   sprintf(sent + strlen(sent), "axis %d %d %d;", stick, axis, dir);
}

static void on_dialog_hat(void *data, int stick, int hat, int hat_dir, int button)
{
   (void)data; (void)button;
   sprintf(sent + strlen(sent), "hat %d %d %d;", stick, hat, hat_dir);
}

static const input_host_t host = {
   NULL, on_state, on_console, on_change, on_event, on_message, on_gauge, on_key_name,
   on_has_dialog, on_dialog_key, on_dialog_button, on_dialog_axis, on_dialog_hat
};

static bool plug(const char *name, int id)
{
   joystick_device_t device;

   device.id          = id;
   device.num_axes    = 6;
   device.num_buttons = 12;
   device.num_hats    = 1;
   device.handle      = NULL;
   device.close       = on_close;
   return joysticks_add(&joysticks, name, &device);
}

static void use_controllers(enum controller_type left, enum controller_type right)
{
   controllers[0].type = left;
   controllers[1].type = right;
   input_controllers_define(&keyboard.controllers, left, CONTROLLER_JACK_LEFT, CONTROLLER_JOYSTICK,
         CONTROLLER_PADDLES);
   input_controllers_define(&keyboard.controllers, right, CONTROLLER_JACK_RIGHT,
         CONTROLLER_JOYSTICK, CONTROLLER_PADDLES);
   joysticks.controllers = keyboard.controllers;
   keyboard_enable_controllers(&keyboard);
   joysticks_enable_controllers(&joysticks);
}

static void check_described(const char *text, int event, bool of_joystick)
{
   char is[200];

   if (of_joystick)
      joysticks_describe(&joysticks, event, EVENT_MODE_EMULATION, is, sizeof(is));
   else
      keyboard_describe(&keyboard, event, EVENT_MODE_EMULATION, is, sizeof(is));
   strcpy(sent, is);
   check_sent(text);
}

static void check_defaults(void)
{
   int i, j, k;

   for (i = 0; i < ARRAY_LENGTH(defaults); i++)
      for (j = 0; j < defaults[i].count; j++)
         for (k = 0; k < j; k++)
         {
            const key_default_t *a = defaults[i].list + j;
            const key_default_t *b = defaults[i].list + k;

            strcpy(sent, key_name(a->key));
            check(a->key != b->key || a->modifiers != b->modifiers, "a key is used once only");
         }
   sent[0] = '\0';
}

static void check_keyboard(void)
{
   state = EVENT_STATE_EMULATION;
   use_controllers(CONTROLLER_JOYSTICK, CONTROLLER_JOYSTICK);
   keyboard_event(&keyboard, KBDK_UP, 0, true, false);
   check_sent("LeftJoystickUp 1;");
   keyboard_event(&keyboard, KBDK_UP, KBDM_NUM | KBDM_LCTRL, true, false);
   check_sent("LeftJoystickUp 1;");
   keyboard_event(&keyboard, KBDK_R, KBDM_RCTRL, true, false);
   check_sent("ReloadConsole 1;");
   keyboard_toggle_modifiers(&keyboard, true);
   check_sent("Modifier key combos disabled");
   keyboard_event(&keyboard, KBDK_R, KBDM_RCTRL, true, false);
   check_sent("NoType 1;");
   keyboard_toggle_modifiers(&keyboard, true);
   check_sent("Modifier key combos enabled");

   use_controllers(CONTROLLER_PADDLES, CONTROLLER_KEYBOARD);
   keyboard_event(&keyboard, KBDK_UP, 0, false, false);
   check_sent("LeftPaddleBIncrease 0;");
   use_controllers(CONTROLLER_QUAD_TARI, CONTROLLER_JOYSTICK);
   keyboard_event(&keyboard, KBDK_SPACE, KBDM_LSHIFT, true, false);
   check_sent("QTPaddle3AFire 1;");
   use_controllers(CONTROLLER_COMPUMATE, CONTROLLER_COMPUMATE);
   keyboard_event(&keyboard, KBDK_Q, 0, true, false);
   check_sent("CompuMateQ 1;");

   state = EVENT_STATE_OPTIONS_MENU;
   keyboard_event(&keyboard, KBDK_UP, 0, true, false);
   check_sent("key up 1;UIUp 1;");
   state = EVENT_STATE_EMULATION;

   /* A key on one side only */
   use_controllers(CONTROLLER_JOYSTICK, CONTROLLER_JOYSTICK);
   check_described("space, kp_5, lctrl", EVENT_LeftJoystickFire, false);
   check(!keyboard_map(&keyboard, EVENT_LeftPaddleAAnalog, EVENT_MODE_EMULATION, KBDK_A, 0),
         "not on a key");
   check(keyboard_map(&keyboard, EVENT_Fry, EVENT_MODE_EMULATION, KBDK_KP_0,
            KBDM_LCTRL | KBDM_SHIFT), "map");
   check_described("Shift+backspace, Left Ctrl-Shift+kp_0", EVENT_Fry, false);
   check(keyboard_is_mapped(&keyboard, EVENT_MODE_COMMON, KBDK_KP_0, KBDM_LCTRL | KBDM_RSHIFT) &&
         !keyboard_is_mapped(&keyboard, EVENT_MODE_COMMON, KBDK_KP_0, KBDM_RCTRL | KBDM_RSHIFT),
         "the left one only");
   keyboard_save(&keyboard);
   keyboard_free(&keyboard);
   keyboard_init(&keyboard, &host, &settings, false);
   check_described("Shift+backspace, Left Ctrl-Shift+kp_0", EVENT_Fry, false);
   keyboard_erase(&keyboard, EVENT_Fry, EVENT_MODE_EMULATION);
   check_described("", EVENT_Fry, false);
   keyboard_set_default(&keyboard, EVENT_Fry, EVENT_MODE_EMULATION);
   check_described("Shift+backspace", EVENT_Fry, false);
}

static void check_joysticks(void)
{
   use_controllers(CONTROLLER_JOYSTICK, CONTROLLER_JOYSTICK);
   check(!plug("Bad", -1) && closed == 1, "it can't be used");
   /* The ids get higher and higher */
   check(plug("Pad", 100), "plug in");
   joysticks_button_event(&joysticks, 100, 0, true);
   check_sent("LeftJoystickFire 1;");
   joysticks_axis_event(&joysticks, 100, 0, 32767);
   check_sent("LeftJoystickRight 1;");
   joysticks_axis_event(&joysticks, 100, 0, 10);
   check_sent("LeftJoystickLeft 0;LeftJoystickRight 0;");
   joysticks_axis_event(&joysticks, 100, 77, 32767);
   joysticks_button_event(&joysticks, 3, 0, true);
   check_sent("");
   joysticks_hat_event(&joysticks, 100, 0, 1 << JOY_HAT_UP | 1 << JOY_HAT_LEFT);
   check_sent("LeftJoystickUp 1;LeftJoystickRight 0;LeftJoystickDown 0;LeftJoystickLeft 4;");

   state = EVENT_STATE_LAUNCHER;
   joysticks_axis_event(&joysticks, 100, 1, -32000);
   joysticks_button_event(&joysticks, 100, 5, true);
   joysticks_hat_event(&joysticks, 100, 0, 1 << JOY_HAT_CENTER);
   check_sent("axis 100 1 -1;button 100 5 1;hat 100 0 4;");
   state = EVENT_STATE_EMULATION;

   /* A menu event is none for the game */
   check(joysticks_map(&joysticks, EVENT_UIHelp, EVENT_MODE_MENU, 100, 0, JOY_NONE, JOY_DIR_NONE,
            JOY_NONE, JOY_HAT_CENTER), "map");
   joysticks_button_event(&joysticks, 100, 0, true);
   check_sent("LeftJoystickFire 1;");

   /* The sixth axis, in the settings as well */
   check(joysticks_map(&joysticks, EVENT_Fry, EVENT_MODE_EMULATION, 100, JOY_NONE, 5, JOY_DIR_POS,
            JOY_NONE, JOY_HAT_CENTER), "map");
   check(!joysticks_map(&joysticks, EVENT_Fry, EVENT_MODE_EMULATION, 100, JOY_NONE, 6, JOY_DIR_POS,
            JOY_NONE, JOY_HAT_CENTER), "there is no such axis");
   check_described("C100/A5+", EVENT_Fry, true);
   joysticks_set_port(&joysticks, "Pad", JOYSTICK_PORT_RIGHT);
   joysticks_save(&joysticks);
   joysticks_free(&joysticks);
   check(closed == 2, "closed");
   joysticks_init(&joysticks, &host, &settings, &events);
   check(joysticks.count == 1 && joysticks.list[0]->port == JOYSTICK_PORT_RIGHT, "still known");
   joysticks_forget(&joysticks, "Nothing");
   check(plug("Pad", 7) && plug("Pad", 9) && plug("pad", 11), "three of them");
   use_controllers(CONTROLLER_JOYSTICK, CONTROLLER_JOYSTICK);
   check_described("C7/A5+", EVENT_Fry, true);
   check(joysticks.count == 3 && !strcmp(joysticks.list[1]->name, "Pad #2"), "their names");
   joysticks_forget(&joysticks, "Pad");
   check(joysticks.count == 3, "it is still there");
   joysticks_remove(&joysticks, 7);
   check_described("", EVENT_Fry, true);
   check(joysticks.count == 3 && plug("Pad", 12), "it is back");
   check_described("C12/A5+", EVENT_Fry, true);
   joysticks_remove(&joysticks, 12);
   joysticks_forget(&joysticks, "Pad");
   check(joysticks.count == 2, "forgotten");
}

static void check_adaptors(void)
{
   check(plug("My Stelladaptor", 21) && plug("My Stelladaptor", 20) && plug("2600-daptor", 22),
         "adaptors");
   check(joysticks_count_adaptors(&joysticks) == 2, "one for each port");
   check(joysticks_find_event(&joysticks, EVENT_MODE_JOYSTICK, 20, 0, JOY_NONE, JOY_DIR_NONE,
            JOY_NONE, JOY_HAT_CENTER) == EVENT_LeftJoystickFire &&
         joysticks_find_event(&joysticks, EVENT_MODE_JOYSTICK, 21, 0, JOY_NONE, JOY_DIR_NONE,
            JOY_NONE, JOY_HAT_CENTER) == EVENT_RightJoystickFire, "in the order of their ids");

   use_controllers(CONTROLLER_DRIVING, CONTROLLER_DRIVING);
   joysticks_axis_event(&joysticks, 20, 1, -500);
   joysticks_axis_event(&joysticks, 21, 0, 700);
   joysticks_axis_event(&joysticks, 21, 5, 700);
   check(events_get(&events, EVENT_SALeftAxis1Value) == -500 &&
         events_get(&events, EVENT_SARightAxis0Value) == 700, "as they are");
   check_sent("");

   joysticks_order_adaptors(&joysticks, "rl");
   joysticks_order_adaptors(&joysticks, "rl");
   check(joysticks_count_adaptors(&joysticks) == 2 && joysticks_find_event(&joysticks,
            EVENT_MODE_JOYSTICK, 20, 0, JOY_NONE, JOY_DIR_NONE, JOY_NONE, JOY_HAT_CENTER) ==
         EVENT_RightJoystickFire, "the other way round");
   closed = 0;
   joysticks_remove(&joysticks, 20);
   joysticks_remove(&joysticks, 21);
   check(closed == 2 && joysticks_count_adaptors(&joysticks) == 0, "both are gone");
}

/* As versions before 7 wrote them */
static void check_old_settings(void)
{
   combo_map_t combos;
   char text[100];

   settings_set(&settings, "keymap_joy", "13:26,0|14:22,64|15:5");
   settings_set(&settings, "joymap", "300^Old Pad>2|13:-1,1,-1,-1,4|17:0,-1,0,-1,4>1|250:3^");
   sprintf(text, "16:%d,0,%d,-5,9999", EVENT_Fry, EVENT_Quit);
   settings_set(&settings, "combomap", text);

   keyboard_free(&keyboard);
   joysticks_free(&joysticks);
   keyboard_init(&keyboard, &host, &settings, false);
   joysticks_init(&joysticks, &host, &settings, &events);
   check(keyboard_find_event(&keyboard, EVENT_MODE_JOYSTICK, KBDK_W, 0) == EVENT_LeftJoystickUp &&
         keyboard_find_event(&keyboard, EVENT_MODE_JOYSTICK, KBDK_S, KBDM_CTRL) ==
         EVENT_LeftJoystickDown, "old keys");
   check(plug("Old Pad", 0) && joysticks_find_event(&joysticks, EVENT_MODE_JOYSTICK, 0, JOY_NONE,
            1, JOY_DIR_NEG, JOY_NONE, JOY_HAT_CENTER) == EVENT_LeftJoystickUp, "an old joystick");

   combo_map_load(&combos, &settings);
   check(combos.events[0][0] == EVENT_Fry && combos.events[0][1] == EVENT_Quit &&
         combos.events[0][2] == EVENT_NoType, "old combos");
   combos.events[15][7] = EVENT_UIHelp;
   combo_map_save(&combos, &settings);
   combo_map_load(&combos, &settings);
   check(combos.events[0][1] == EVENT_Quit && combos.events[15][0] == EVENT_UIHelp, "and new ones");
   settings_set(&settings, "combomap", "[{\"combo\": 3, \"events\": [1]}]");
   combo_map_load(&combos, &settings);
   check(!strcmp(settings_get(&settings, "combomap"), "[]"), "a bad one");

   /* The numbers mean something else */
   settings_set_int(&settings, "event_ver", EVENT_LIST_VERSION - 1);
   settings_set(&settings, "keymap_joy", "13:26,0");
   keyboard_free(&keyboard);
   joysticks_free(&joysticks);
   keyboard_init(&keyboard, &host, &settings, false);
   joysticks_init(&joysticks, &host, &settings, &events);
   check(keyboard_find_event(&keyboard, EVENT_MODE_JOYSTICK, KBDK_W, 0) == EVENT_NoType &&
         !joysticks.count, "those of another version");
}

int main(void)
{
   settings_init(&settings);
   controllers[0].type    = controllers[1].type = CONTROLLER_JOYSTICK;
   console.controllers[0] = controllers;
   console.controllers[1] = controllers + 1;
   keyboard_init(&keyboard, &host, &settings, false);
   settings_set_int(&settings, "event_ver", EVENT_LIST_VERSION);
   joysticks_init(&joysticks, &host, &settings, &events);

   check_defaults();
   check_keyboard();
   check_joysticks();
   check_adaptors();
   check_old_settings();

   settings_set(&settings, "plinear", "98");
   input_tune(&host, &settings, INPUT_PADDLE_LINEARITY, 1);
   check_sent("Analog paddle linearity: 100% (100 of 25 to 100)");

   keyboard_free(&keyboard);
   joysticks_free(&joysticks);
   settings_free(&settings);
   printf("%d failures\n", failures);
   return failures != 0;
}
