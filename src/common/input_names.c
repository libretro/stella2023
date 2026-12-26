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

#include "events.h"
#include "input_map.h"
#include "input_names.h"
#include "stella_keys.h"

#define ARRAY_LENGTH(a) ((int)(sizeof(a) / sizeof((a)[0])))

typedef struct named
{
   int value;
   const char *name;
} named_t;

static const char *const event_names[EVENT_LAST_TYPE] = {
#define STELLA_EVENT(name) #name,
#include "event_list.h"
#undef STELLA_EVENT
};

/* Those that got a better name since */
static const named_t old_event_names[] = {
   { EVENT_LeftJoystickUp,       "JoystickZeroUp" },
   { EVENT_LeftJoystickDown,     "JoystickZeroDown" },
   { EVENT_LeftJoystickLeft,     "JoystickZeroLeft" },
   { EVENT_LeftJoystickRight,    "JoystickZeroRight" },
   { EVENT_LeftJoystickFire,     "JoystickZeroFire" },
   { EVENT_LeftJoystickFire5,    "JoystickZeroFire5" },
   { EVENT_LeftJoystickFire9,    "JoystickZeroFire9" },
   { EVENT_RightJoystickUp,      "JoystickOneUp" },
   { EVENT_RightJoystickDown,    "JoystickOneDown" },
   { EVENT_RightJoystickLeft,    "JoystickOneLeft" },
   { EVENT_RightJoystickRight,   "JoystickOneRight" },
   { EVENT_RightJoystickFire,    "JoystickOneFire" },
   { EVENT_RightJoystickFire5,   "JoystickOneFire5" },
   { EVENT_RightJoystickFire9,   "JoystickOneFire9" },
   { EVENT_QTJoystickThreeUp,    "JoystickTwoUp" },
   { EVENT_QTJoystickThreeDown,  "JoystickTwoDown" },
   { EVENT_QTJoystickThreeLeft,  "JoystickTwoLeft" },
   { EVENT_QTJoystickThreeRight, "JoystickTwoRight" },
   { EVENT_QTJoystickThreeFire,  "JoystickTwoFire" },
   { EVENT_QTJoystickFourUp,     "JoystickThreeUp" },
   { EVENT_QTJoystickFourDown,   "JoystickThreeDown" },
   { EVENT_QTJoystickFourLeft,   "JoystickThreeLeft" },
   { EVENT_QTJoystickFourRight,  "JoystickThreeRight" },
   { EVENT_QTJoystickFourFire,   "JoystickThreeFire" },
   { EVENT_LeftPaddleADecrease,  "PaddleZeroDecrease" },
   { EVENT_LeftPaddleAIncrease,  "PaddleZeroIncrease" },
   { EVENT_LeftPaddleAAnalog,    "PaddleZeroAnalog" },
   { EVENT_LeftPaddleAFire,      "PaddleZeroFire" },
   { EVENT_LeftPaddleBDecrease,  "PaddleOneDecrease" },
   { EVENT_LeftPaddleBIncrease,  "PaddleOneIncrease" },
   { EVENT_LeftPaddleBAnalog,    "PaddleOneAnalog" },
   { EVENT_LeftPaddleBFire,      "PaddleOneFire" },
   { EVENT_RightPaddleADecrease, "PaddleTwoDecrease" },
   { EVENT_RightPaddleAIncrease, "PaddleTwoIncrease" },
   { EVENT_RightPaddleAAnalog,   "PaddleTwoAnalog" },
   { EVENT_RightPaddleAFire,     "PaddleTwoFire" },
   { EVENT_RightPaddleBDecrease, "PaddleThreeDecrease" },
   { EVENT_RightPaddleBIncrease, "PaddleThreeIncrease" },
   { EVENT_RightPaddleBAnalog,   "PaddleThreeAnalog" },
   { EVENT_RightPaddleBFire,     "PaddleThreeFire" },
   { EVENT_QTPaddle3AFire,       "PaddleFourFire" },
   { EVENT_QTPaddle3BFire,       "PaddleFiveFire" },
   { EVENT_QTPaddle4AFire,       "PaddleSixFire" },
   { EVENT_QTPaddle4BFire,       "PaddleSevenFire" },
   { EVENT_LeftKeyboard1,        "KeyboardZero1" },
   { EVENT_LeftKeyboard2,        "KeyboardZero2" },
   { EVENT_LeftKeyboard3,        "KeyboardZero3" },
   { EVENT_LeftKeyboard4,        "KeyboardZero4" },
   { EVENT_LeftKeyboard5,        "KeyboardZero5" },
   { EVENT_LeftKeyboard6,        "KeyboardZero6" },
   { EVENT_LeftKeyboard7,        "KeyboardZero7" },
   { EVENT_LeftKeyboard8,        "KeyboardZero8" },
   { EVENT_LeftKeyboard9,        "KeyboardZero9" },
   { EVENT_LeftKeyboardStar,     "KeyboardZeroStar" },
   { EVENT_LeftKeyboard0,        "KeyboardZero0" },
   { EVENT_LeftKeyboardPound,    "KeyboardZeroPound" },
   { EVENT_RightKeyboard1,       "KeyboardOne1" },
   { EVENT_RightKeyboard2,       "KeyboardOne2" },
   { EVENT_RightKeyboard3,       "KeyboardOne3" },
   { EVENT_RightKeyboard4,       "KeyboardOne4" },
   { EVENT_RightKeyboard5,       "KeyboardOne5" },
   { EVENT_RightKeyboard6,       "KeyboardOne6" },
   { EVENT_RightKeyboard7,       "KeyboardOne7" },
   { EVENT_RightKeyboard8,       "KeyboardOne8" },
   { EVENT_RightKeyboard9,       "KeyboardOne9" },
   { EVENT_RightKeyboardStar,    "KeyboardOneStar" },
   { EVENT_RightKeyboard0,       "KeyboardOne0" },
   { EVENT_RightKeyboardPound,   "KeyboardOnePound" }
};

static const named_t key_names[] = {
   { KBDK_UNKNOWN,            "unknown" },
   { KBDK_A,                  "a" },
   { KBDK_B,                  "b" },
   { KBDK_C,                  "c" },
   { KBDK_D,                  "d" },
   { KBDK_E,                  "e" },
   { KBDK_F,                  "f" },
   { KBDK_G,                  "g" },
   { KBDK_H,                  "h" },
   { KBDK_I,                  "i" },
   { KBDK_J,                  "j" },
   { KBDK_K,                  "k" },
   { KBDK_L,                  "l" },
   { KBDK_M,                  "m" },
   { KBDK_N,                  "n" },
   { KBDK_O,                  "o" },
   { KBDK_P,                  "p" },
   { KBDK_Q,                  "q" },
   { KBDK_R,                  "r" },
   { KBDK_S,                  "s" },
   { KBDK_T,                  "t" },
   { KBDK_U,                  "u" },
   { KBDK_V,                  "v" },
   { KBDK_W,                  "w" },
   { KBDK_X,                  "x" },
   { KBDK_Y,                  "y" },
   { KBDK_Z,                  "z" },
   { KBDK_1,                  "1" },
   { KBDK_2,                  "2" },
   { KBDK_3,                  "3" },
   { KBDK_4,                  "4" },
   { KBDK_5,                  "5" },
   { KBDK_6,                  "6" },
   { KBDK_7,                  "7" },
   { KBDK_8,                  "8" },
   { KBDK_9,                  "9" },
   { KBDK_0,                  "0" },
   { KBDK_RETURN,             "return" },
   { KBDK_ESCAPE,             "escape" },
   { KBDK_BACKSPACE,          "backspace" },
   { KBDK_TAB,                "tab" },
   { KBDK_SPACE,              "space" },
   { KBDK_MINUS,              "minus" },
   { KBDK_EQUALS,             "equals" },
   { KBDK_LEFTBRACKET,        "leftbracket" },
   { KBDK_RIGHTBRACKET,       "rightbracket" },
   { KBDK_BACKSLASH,          "backslash" },
   { KBDK_NONUSHASH,          "nonushash" },
   { KBDK_SEMICOLON,          "semicolon" },
   { KBDK_APOSTROPHE,         "apostrophe" },
   { KBDK_GRAVE,              "grave" },
   { KBDK_COMMA,              "comma" },
   { KBDK_PERIOD,             "period" },
   { KBDK_SLASH,              "slash" },
   { KBDK_CAPSLOCK,           "capslock" },
   { KBDK_F1,                 "f1" },
   { KBDK_F2,                 "f2" },
   { KBDK_F3,                 "f3" },
   { KBDK_F4,                 "f4" },
   { KBDK_F5,                 "f5" },
   { KBDK_F6,                 "f6" },
   { KBDK_F7,                 "f7" },
   { KBDK_F8,                 "f8" },
   { KBDK_F9,                 "f9" },
   { KBDK_F10,                "f10" },
   { KBDK_F11,                "f11" },
   { KBDK_F12,                "f12" },
   { KBDK_PRINTSCREEN,        "printscreen" },
   { KBDK_SCROLLLOCK,         "scrolllock" },
   { KBDK_PAUSE,              "pause" },
   { KBDK_INSERT,             "insert" },
   { KBDK_HOME,               "home" },
   { KBDK_PAGEUP,             "pageup" },
   { KBDK_DELETE,             "delete" },
   { KBDK_END,                "end" },
   { KBDK_PAGEDOWN,           "pagedown" },
   { KBDK_RIGHT,              "right" },
   { KBDK_LEFT,               "left" },
   { KBDK_DOWN,               "down" },
   { KBDK_UP,                 "up" },
   { KBDK_NUMLOCKCLEAR,       "numlockclear" },
   { KBDK_KP_DIVIDE,          "kp_divide" },
   { KBDK_KP_MULTIPLY,        "kp_multiply" },
   { KBDK_KP_MINUS,           "kp_minus" },
   { KBDK_KP_PLUS,            "kp_plus" },
   { KBDK_KP_ENTER,           "kp_enter" },
   { KBDK_KP_1,               "kp_1" },
   { KBDK_KP_2,               "kp_2" },
   { KBDK_KP_3,               "kp_3" },
   { KBDK_KP_4,               "kp_4" },
   { KBDK_KP_5,               "kp_5" },
   { KBDK_KP_6,               "kp_6" },
   { KBDK_KP_7,               "kp_7" },
   { KBDK_KP_8,               "kp_8" },
   { KBDK_KP_9,               "kp_9" },
   { KBDK_KP_0,               "kp_0" },
   { KBDK_KP_PERIOD,          "kp_period" },
   { KBDK_NONUSBACKSLASH,     "nonusbackslash" },
   { KBDK_APPLICATION,        "application" },
   { KBDK_POWER,              "power" },
   { KBDK_KP_EQUALS,          "kp_equals" },
   { KBDK_F13,                "f13" },
   { KBDK_F14,                "f14" },
   { KBDK_F15,                "f15" },
   { KBDK_F16,                "f16" },
   { KBDK_F17,                "f17" },
   { KBDK_F18,                "f18" },
   { KBDK_F19,                "f19" },
   { KBDK_F20,                "f20" },
   { KBDK_F21,                "f21" },
   { KBDK_F22,                "f22" },
   { KBDK_F23,                "f23" },
   { KBDK_F24,                "f24" },
   { KBDK_EXECUTE,            "execute" },
   { KBDK_HELP,               "help" },
   { KBDK_MENU,               "menu" },
   { KBDK_SELECT,             "select" },
   { KBDK_STOP,               "stop" },
   { KBDK_AGAIN,              "again" },
   { KBDK_UNDO,               "undo" },
   { KBDK_CUT,                "cut" },
   { KBDK_COPY,               "copy" },
   { KBDK_PASTE,              "paste" },
   { KBDK_FIND,               "find" },
   { KBDK_MUTE,               "mute" },
   { KBDK_VOLUMEUP,           "volumeup" },
   { KBDK_VOLUMEDOWN,         "volumedown" },
   { KBDK_KP_COMMA,           "kp_comma" },
   { KBDK_KP_EQUALSAS400,     "kp_equalsas400" },
   { KBDK_INTERNATIONAL1,     "international1" },
   { KBDK_INTERNATIONAL2,     "international2" },
   { KBDK_INTERNATIONAL3,     "international3" },
   { KBDK_INTERNATIONAL4,     "international4" },
   { KBDK_INTERNATIONAL5,     "international5" },
   { KBDK_INTERNATIONAL6,     "international6" },
   { KBDK_INTERNATIONAL7,     "international7" },
   { KBDK_INTERNATIONAL8,     "international8" },
   { KBDK_INTERNATIONAL9,     "international9" },
   { KBDK_LANG1,              "lang1" },
   { KBDK_LANG2,              "lang2" },
   { KBDK_LANG3,              "lang3" },
   { KBDK_LANG4,              "lang4" },
   { KBDK_LANG5,              "lang5" },
   { KBDK_LANG6,              "lang6" },
   { KBDK_LANG7,              "lang7" },
   { KBDK_LANG8,              "lang8" },
   { KBDK_LANG9,              "lang9" },
   { KBDK_ALTERASE,           "alterase" },
   { KBDK_SYSREQ,             "sysreq" },
   { KBDK_CANCEL,             "cancel" },
   { KBDK_CLEAR,              "clear" },
   { KBDK_PRIOR,              "prior" },
   { KBDK_RETURN2,            "return2" },
   { KBDK_SEPARATOR,          "separator" },
   { KBDK_OUT,                "out" },
   { KBDK_OPER,               "oper" },
   { KBDK_CLEARAGAIN,         "clearagain" },
   { KBDK_CRSEL,              "crsel" },
   { KBDK_EXSEL,              "exsel" },
   { KBDK_KP_00,              "kp_00" },
   { KBDK_KP_000,             "kp_000" },
   { KBDK_THOUSANDSSEPARATOR, "thousandsseparator" },
   { KBDK_DECIMALSEPARATOR,   "decimalseparator" },
   { KBDK_CURRENCYUNIT,       "currencyunit" },
   { KBDK_CURRENCYSUBUNIT,    "currencysubunit" },
   { KBDK_KP_LEFTPAREN,       "kp_leftparen" },
   { KBDK_KP_RIGHTPAREN,      "kp_rightparen" },
   { KBDK_KP_LEFTBRACE,       "kp_leftbrace" },
   { KBDK_KP_RIGHTBRACE,      "kp_rightbrace" },
   { KBDK_KP_TAB,             "kp_tab" },
   { KBDK_KP_BACKSPACE,       "kp_backspace" },
   { KBDK_KP_A,               "kp_a" },
   { KBDK_KP_B,               "kp_b" },
   { KBDK_KP_C,               "kp_c" },
   { KBDK_KP_D,               "kp_d" },
   { KBDK_KP_E,               "kp_e" },
   { KBDK_KP_F,               "kp_f" },
   { KBDK_KP_XOR,             "kp_xor" },
   { KBDK_KP_POWER,           "kp_power" },
   { KBDK_KP_PERCENT,         "kp_percent" },
   { KBDK_KP_LESS,            "kp_less" },
   { KBDK_KP_GREATER,         "kp_greater" },
   { KBDK_KP_AMPERSAND,       "kp_ampersand" },
   { KBDK_KP_DBLAMPERSAND,    "kp_dblampersand" },
   { KBDK_KP_VERTICALBAR,     "kp_verticalbar" },
   { KBDK_KP_DBLVERTICALBAR,  "kp_dblverticalbar" },
   { KBDK_KP_COLON,           "kp_colon" },
   { KBDK_KP_HASH,            "kp_hash" },
   { KBDK_KP_SPACE,           "kp_space" },
   { KBDK_KP_AT,              "kp_at" },
   { KBDK_KP_EXCLAM,          "kp_exclam" },
   { KBDK_KP_MEMSTORE,        "kp_memstore" },
   { KBDK_KP_MEMRECALL,       "kp_memrecall" },
   { KBDK_KP_MEMCLEAR,        "kp_memclear" },
   { KBDK_KP_MEMADD,          "kp_memadd" },
   { KBDK_KP_MEMSUBTRACT,     "kp_memsubtract" },
   { KBDK_KP_MEMMULTIPLY,     "kp_memmultiply" },
   { KBDK_KP_MEMDIVIDE,       "kp_memdivide" },
   { KBDK_KP_PLUSMINUS,       "kp_plusminus" },
   { KBDK_KP_CLEAR,           "kp_clear" },
   { KBDK_KP_CLEARENTRY,      "kp_clearentry" },
   { KBDK_KP_BINARY,          "kp_binary" },
   { KBDK_KP_OCTAL,           "kp_octal" },
   { KBDK_KP_DECIMAL,         "kp_decimal" },
   { KBDK_KP_HEXADECIMAL,     "kp_hexadecimal" },
   { KBDK_LCTRL,              "lctrl" },
   { KBDK_LSHIFT,             "lshift" },
   { KBDK_LALT,               "lalt" },
   { KBDK_LGUI,               "lgui" },
   { KBDK_RCTRL,              "rctrl" },
   { KBDK_RSHIFT,             "rshift" },
   { KBDK_RALT,               "ralt" },
   { KBDK_RGUI,               "rgui" },
   { KBDK_MODE,               "mode" },
   { KBDK_AUDIONEXT,          "audionext" },
   { KBDK_AUDIOPREV,          "audioprev" },
   { KBDK_AUDIOSTOP,          "audiostop" },
   { KBDK_AUDIOPLAY,          "audioplay" },
   { KBDK_AUDIOMUTE,          "audiomute" },
   { KBDK_MEDIASELECT,        "mediaselect" },
   { KBDK_WWW,                "www" },
   { KBDK_MAIL,               "mail" },
   { KBDK_CALCULATOR,         "calculator" },
   { KBDK_COMPUTER,           "computer" },
   { KBDK_AC_SEARCH,          "ac_search" },
   { KBDK_AC_HOME,            "ac_home" },
   { KBDK_AC_BACK,            "ac_back" },
   { KBDK_AC_FORWARD,         "ac_forward" },
   { KBDK_AC_STOP,            "ac_stop" },
   { KBDK_AC_REFRESH,         "ac_refresh" },
   { KBDK_AC_BOOKMARKS,       "ac_bookmarks" },
   { KBDK_BRIGHTNESSDOWN,     "brightnessdown" },
   { KBDK_BRIGHTNESSUP,       "brightnessup" },
   { KBDK_DISPLAYSWITCH,      "displayswitch" },
   { KBDK_KBDILLUMTOGGLE,     "kbdillumtoggle" },
   { KBDK_KBDILLUMDOWN,       "kbdillumdown" },
   { KBDK_KBDILLUMUP,         "kbdillumup" },
   { KBDK_EJECT,              "eject" },
   { KBDK_SLEEP,              "sleep" },
   { KBDK_APP1,               "app1" },
   { KBDK_APP2,               "app2" },
   { KBDK_LAST,               "last" }
};

/* Both sides together come first. */
static const named_t modifier_names[] = {
   { KBDM_CTRL,     "ctrl" },
   { KBDM_SHIFT,    "shift" },
   { KBDM_ALT,      "alt" },
   { KBDM_GUI,      "gui" },
   { KBDM_LSHIFT,   "lshift" },
   { KBDM_RSHIFT,   "rshift" },
   { KBDM_LCTRL,    "lctrl" },
   { KBDM_RCTRL,    "rctrl" },
   { KBDM_LALT,     "lalt" },
   { KBDM_RALT,     "ralt" },
   { KBDM_LGUI,     "lgui" },
   { KBDM_RGUI,     "rgui" },
   { KBDM_NUM,      "num" },
   { KBDM_CAPS,     "caps" },
   { KBDM_MODE,     "mode" },
   { KBDM_RESERVED, "reserved" }
};

/* In the order of the values */
static const char *const mode_names[EVENT_MODE_COUNT] = {
   "kEmulationMode", "kMenuMode", "kJoystickMode", "kPaddlesMode", "kKeyboardMode",
   "kDrivingMode", "kCompuMateMode", "kCommonMode", "kEditMode", "kPromptMode"
};

static const named_t dir_names[] = {
   { JOY_DIR_NEG,    "negative" },
   { JOY_DIR_POS,    "positive" },
   { JOY_DIR_ANALOG, "analog" },
   { JOY_DIR_POS,    "position" }   /* an older one */
};

static const char *const hat_dir_names[] = { "up", "down", "left", "right", "center" };

static int find(const named_t *list, int count, const rjson_span_t *text, int otherwise)
{
   int i;

   for (i = 0; i < count; i++)
      if (json_equal(text, list[i].name))
         return list[i].value;
   return otherwise;
}

const char *event_name(int event)
{
   return event >= 0 && event < EVENT_LAST_TYPE ? event_names[event] : event_names[0];
}

int event_from_name(const rjson_span_t *text)
{
   int i;

   for (i = 0; i < EVENT_LAST_TYPE; i++)
      if (json_equal(text, event_names[i]))
         return i;
   return find(old_event_names, ARRAY_LENGTH(old_event_names), text, EVENT_NoType);
}

static const named_t *get_key(int key)
{
   int i;

   for (i = 0; i < ARRAY_LENGTH(key_names); i++)
      if (key_names[i].value == key)
         return key_names + i;
   return NULL;
}

bool key_has_name(int key)
{
   return get_key(key) != NULL;
}

const char *key_name(int key)
{
   const named_t *found = get_key(key);

   return found ? found->name : key_names[0].name;
}

int key_from_name(const rjson_span_t *text)
{
   return find(key_names, ARRAY_LENGTH(key_names), text, KBDK_UNKNOWN);
}

void modifiers_write(struct json_writer *out, int modifiers)
{
   const char *names[ARRAY_LENGTH(modifier_names)];
   int count = 0;
   int i;

   for (i = 0; i < ARRAY_LENGTH(modifier_names); i++)
      if ((modifiers & modifier_names[i].value) == modifier_names[i].value)
      {
         names[count++] = modifier_names[i].name;
         modifiers     &= ~modifier_names[i].value;
      }

   if (count != 1)
      json_write_open(out, '[');
   for (i = 0; i < count; i++)
      json_write_string(out, names[i], strlen(names[i]));
   if (count != 1)
      json_write_close(out, ']');
}

static int read_modifier(const rjson_span_t *text)
{
   return find(modifier_names, ARRAY_LENGTH(modifier_names), text, KBDM_NONE);
}

int modifiers_read(const rjson_span_t *text)
{
   struct json_walk list;
   rjson_span_t value;
   int modifiers = 0;

   if (text->type != RJSON_ARRAY)
      return read_modifier(text);

   json_walk_start(&list, text);
   while (json_walk_next(&list, NULL, &value))
      modifiers |= read_modifier(&value);
   return modifiers;
}

const char *event_mode_name(int mode)
{
   return mode_names[mode];
}

int event_mode_from_name(const rjson_span_t *text)
{
   int i;

   for (i = 0; i < EVENT_MODE_COUNT; i++)
      if (json_equal(text, mode_names[i]))
         return i;
   return json_equal(text, "kKeypadMode") ? EVENT_MODE_KEYBOARD : -1;
}

/* The first three axes are letters, and the others numbers: a3, a4... */
void joy_axis_write(struct json_writer *out, int axis)
{
   char text[16];

   if (axis < 0)
      json_write_null(out);
   else
   {
      if (axis < 3)
         sprintf(text, "%c", "xyz"[axis]);
      else
         sprintf(text, "a%d", axis);
      json_write_string(out, text, strlen(text));
   }
}

int joy_axis_read(const rjson_span_t *text)
{
   char name[16];
   size_t length;

   if (text->length > sizeof(name) || !json_get_string(text, name, &length))
      return JOY_NONE;
   if (length == 1 && name[0] >= 'x' && name[0] <= 'z')
      return name[0] - 'x';
   if (name[0] == 'a' && name[1] >= '0' && name[1] <= '9' && atoi(name + 1) <= JOY_MAX_AXIS)
      return atoi(name + 1);
   return JOY_NONE;
}

void joy_dir_write(struct json_writer *out, int dir)
{
   int i;

   for (i = 0; i < ARRAY_LENGTH(dir_names); i++)
      if (dir_names[i].value == dir)
      {
         json_write_string(out, dir_names[i].name, strlen(dir_names[i].name));
         return;
      }
   json_write_null(out);
}

int joy_dir_read(const rjson_span_t *text)
{
   return find(dir_names, ARRAY_LENGTH(dir_names), text, JOY_DIR_NONE);
}

const char *joy_hat_dir_name(int dir)
{
   return hat_dir_names[dir >= 0 && dir < JOY_HAT_CENTER ? dir : JOY_HAT_CENTER];
}

int joy_hat_dir_read(const rjson_span_t *text)
{
   int i;

   for (i = 0; i < JOY_HAT_CENTER; i++)
      if (json_equal(text, hat_dir_names[i]))
         return i;
   return JOY_HAT_CENTER;
}
