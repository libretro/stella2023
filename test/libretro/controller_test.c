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
  Checks the controllers by themselves: what the console reads from them, the
  EEPROM and the serial port of an AtariVox, the tapes of a KidVid, and states,
  broken ones included.

  Build and run, from the top of the tree:

    cc -std=c89 -D_GNU_SOURCE -Isrc/emucore -Isrc/emucore/tia -Isrc/common \
       -Ilibretro-common/include test/libretro/controller_test.c \
       src/emucore/controller.c src/emucore/ctrl_driving.c \
       src/emucore/ctrl_joystick.c src/emucore/ctrl_keyboard.c \
       src/emucore/ctrl_kidvid.c src/emucore/ctrl_lightgun.c \
       src/emucore/ctrl_paddles.c src/emucore/ctrl_pointing.c \
       src/emucore/ctrl_quadtari.c src/emucore/ctrl_savekey.c \
       src/emucore/eeprom.c src/emucore/serializer.c \
       src/emucore/tia/tia_input.c \
       libretro-common/string/stdstring.c libretro-common/compat/compat_strl.c \
       libretro-common/encodings/encoding_utf.c -lm -o controller_test \
       && ./controller_test
*/
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "controller.h"
#include "ctrl_savekey.h"
#include "logger.h"
#include "rng.h"
#include "switches.h"
#include "tia.h"

#define MD5_SMURFS "a204cd4fb1944c86e800120706512a64"
#define MD5_BEARS  "ee6665683ebdb539e89ba620981cb0f6"

static int failures;
static system_t sys;
static rng_t rng;
static tia_t tia;
static frame_manager_t frames;
static events_t events;

/* What the controllers have asked the host for */
static uint8_t eeprom_file[EEPROM_SIZE];
static bool has_file;
static int files_written;
static uint8_t sent[16];
static unsigned num_sent;
static bool has_tapes = true;
static switches_t switches;
static int analog_changes;

/* What the core would write into the log */
void logger_log(const char *message, enum logger_level level) { (void)message; (void)level; }

static void check(bool ok, const char *what)
{
   if (ok)
      return;
   printf("FAILED: %s\n", what);
   failures++;
}

static bool eeprom_read(void *data, enum controller_type type, uint8_t *contents)
{
   (void)data;
   (void)type;
   if (has_file)
      memcpy(contents, eeprom_file, EEPROM_SIZE);
   return has_file;
}

static void eeprom_write(void *data, enum controller_type type, const uint8_t *contents)
{
   (void)data;
   (void)type;
   memcpy(eeprom_file, contents, EEPROM_SIZE);
   has_file = true;
   files_written++;
}

static void *serial_open(void *data, const char *name, bool *opened)
{
   (void)data;
   *opened = name[0] != '\0';
   return sent;
}

static void serial_close(void *port) { (void)port; }
static bool serial_cts(void *port)   { (void)port; return true; }

static bool serial_read(void *port, uint8_t *value)
{
   (void)port;
   (void)value;
   return false;
}

static void serial_write(void *port, uint8_t value)
{
   (void)port;
   if (num_sent < sizeof(sent))
      sent[num_sent++] = value;
}

static bool file_exists(void *data, const char *file)
{
   (void)data;
   (void)file;
   return has_tapes;
}

static void picture(void *data, int rect[4])
{
   (void)data;
   rect[0] = 10;
   rect[1] = 20;
   rect[2] = 320;
   rect[3] = 420;
}

static void analog_changed(void *data, unsigned pin)
{
   (void)data;
   (void)pin;
   analog_changes++;
}

static controller_config_t config_for(enum controller_type type, enum controller_jack jack)
{
   controller_config_t config;

   memset(&config, 0, sizeof(config));
   config.events            = &events;
   config.system            = &sys;
   config.type              = type;
   config.jack              = jack;
   config.rom_md5           = "";
   config.serial_port       = "port";
   config.host.file_exists  = file_exists;
   config.host.picture      = picture;
   config.host.serial_open  = serial_open;
   config.host.serial_close = serial_close;
   config.host.serial_cts   = serial_cts;
   config.host.serial_read  = serial_read;
   config.host.serial_write = serial_write;
   config.host.eeprom_read  = eeprom_read;
   config.host.eeprom_write = eeprom_write;
   return config;
}

static controller_t *plug(enum controller_type type, enum controller_jack jack)
{
   const controller_config_t config = config_for(type, jack);
   controller_t *controller         = controller_new(&config);

   if (!controller)
      exit(1);
   return controller;
}

static void clear_events(void)
{
   int i;

   for (i = 0; i < EVENT_LAST_TYPE; i++)
      events_set(&events, i, 0);
}

static void press(controller_t *controller, unsigned event)
{
   clear_events();
   events_set(&events, event, 1);
   controller_update(controller);
}

static void test_joystick(void)
{
   controller_t *controller = plug(CONTROLLER_JOYSTICK, CONTROLLER_JACK_LEFT);

   controller_update(controller);
   check(controller_read_port(controller) == 0xf, "nothing is pressed");
   press(controller, EVENT_LeftJoystickUp);
   check(controller_read_port(controller) == 0xe, "up");
   press(controller, EVENT_LeftJoystickRight);
   check(controller_read_port(controller) == 0x7, "right");
   check(controller_read(controller, CONTROLLER_PIN_SIX), "no fire");
   press(controller, EVENT_LeftJoystickFire);
   check(!controller_read(controller, CONTROLLER_PIN_SIX), "fire");
   press(controller, EVENT_RightJoystickUp);
   check(controller_read_port(controller) == 0xf, "that of the other port");
   controller_delete(controller);
}

static void test_driving(void)
{
   static const uint8_t codes[4] = { 3, 1, 0, 2 };
   int i, steps = 0;
   uint8_t last;
   bool in_order            = true;
   controller_t *controller = plug(CONTROLLER_DRIVING, CONTROLLER_JACK_RIGHT);

   driving_set_sensitivity(10);
   controller_update(controller);
   last = controller_read_port(controller) & 3;
   check(last == codes[0], "the first gray code");
   for (i = 0; i < 40; i++)
   {
      uint8_t now;

      press(controller, EVENT_RightDrivingCW);
      now = controller_read_port(controller) & 3;
      if (now != last)
         in_order = in_order && now == codes[++steps & 3];
      last = now;
   }
   check(in_order && steps >= 9, "turning goes through the gray codes in order");
   controller_delete(controller);
}

static void test_keyboard(void)
{
   controller_t *controller = plug(CONTROLLER_KEYBOARD, CONTROLLER_JACK_LEFT);

   controller->analog_changed = analog_changed;
   analog_changes             = 0;
   clear_events();
   events_set(&events, EVENT_LeftKeyboard1 + 5, 1);   /* 6: row 1, column 2 */

   controller_write_port(controller, 0xe);
   check(controller_read(controller, CONTROLLER_PIN_SIX), "a key of another row");
   controller_write_port(controller, 0xd);
   check(!controller_read(controller, CONTROLLER_PIN_SIX), "a key of this row");
   check(analog_changes == 16, "the TIA is told about the other columns");

   events_set(&events, EVENT_LeftKeyboard1 + 3, 1);   /* 4: row 1, column 0 */
   controller_write_port(controller, 0xd);
   check(controller->analog[CONTROLLER_PIN_NINE] == analog_connect_to_ground(0),
         "the first column is pulled low");
   controller_write_port(controller, 0xf);
   check(controller->analog[CONTROLLER_PIN_NINE] == analog_connect_to_vcc(0),
         "and high without a row");
   controller_delete(controller);
}

static void test_compumate(void)
{
   uint8_t column      = 3;
   controller_t *left  = plug(CONTROLLER_COMPUMATE, CONTROLLER_JACK_LEFT);
   controller_t *right = plug(CONTROLLER_COMPUMATE, CONTROLLER_JACK_RIGHT);

   controller_port_written(left);   /* not linked yet */
   controller_link_compumate(left, right, &column);
   clear_events();
   events_set(&events, EVENT_CompuMateMinus, 1);
   controller_port_written(left);
   check(!left->digital[CONTROLLER_PIN_SIX]
         && right->analog[CONTROLLER_PIN_FIVE] == analog_connect_to_vcc(0),
         "minus is shift and 2");
   column = 10;
   controller_port_written(left);
   check(left->digital[CONTROLLER_PIN_SIX], "no key in a column that isn't there");
   controller_delete(left);
   controller_delete(right);
}

/* The two pins of the EEPROM, at the same time */
static void i2c(controller_t *controller, int data, int clock)
{
   controller_write_port(controller, (data ? 0x4 : 0) | (clock ? 0x8 : 0) | 0x3);
   sys.cycles += 10;
}

static void i2c_start(controller_t *controller)
{
   i2c(controller, 1, 0);
   i2c(controller, 1, 1);
   i2c(controller, 0, 1);
   i2c(controller, 0, 0);
}

static void i2c_stop(controller_t *controller)
{
   i2c(controller, 0, 0);
   i2c(controller, 0, 1);
   i2c(controller, 1, 1);
}

static bool i2c_send(controller_t *controller, uint8_t value)
{
   int i;
   bool acknowledged;

   for (i = 7; i >= 0; i--)
   {
      i2c(controller, (value >> i) & 1, 0);
      i2c(controller, (value >> i) & 1, 1);
      i2c(controller, (value >> i) & 1, 0);
   }
   i2c(controller, 1, 0);
   i2c(controller, 1, 1);
   acknowledged = !controller_read(controller, CONTROLLER_PIN_THREE);
   i2c(controller, 1, 0);
   return acknowledged;
}

static uint8_t i2c_receive(controller_t *controller, bool last)
{
   int i;
   uint8_t value = 0;

   for (i = 0; i < 8; i++)
   {
      i2c(controller, 1, 0);
      i2c(controller, 1, 1);
      value = (uint8_t)((value << 1) | (controller_read(controller, CONTROLLER_PIN_THREE) ? 1 : 0));
      i2c(controller, 1, 0);
   }
   i2c(controller, last, 0);
   i2c(controller, last, 1);
   i2c(controller, last, 0);
   return value;
}

static void eeprom_put(controller_t *controller, unsigned address, const uint8_t *data, int size)
{
   int i;

   i2c_start(controller);
   check(i2c_send(controller, 0xa0), "the EEPROM answers");
   i2c_send(controller, (uint8_t)(address >> 8));
   i2c_send(controller, (uint8_t)address);
   for (i = 0; i < size; i++)
      i2c_send(controller, data[i]);
   i2c_stop(controller);
}

static uint8_t eeprom_get(controller_t *controller, unsigned address)
{
   uint8_t value;

   i2c_start(controller);
   i2c_send(controller, 0xa0);
   i2c_send(controller, (uint8_t)(address >> 8));
   i2c_send(controller, (uint8_t)address);
   i2c_start(controller);
   i2c_send(controller, 0xa1);
   value = i2c_receive(controller, true);
   i2c_stop(controller);
   return value;
}

static void test_savekey(void)
{
   static const uint8_t score[4] = { 1, 2, 3, 4 };
   static uint8_t state[256];
   serializer_t stream;
   controller_t *controller;

   has_file      = false;
   files_written = 0;
   controller    = plug(CONTROLLER_SAVE_KEY, CONTROLLER_JACK_RIGHT);

   /* The last two don't fit into the page */
   eeprom_put(controller, 0x113e, score, 4);
   i2c_start(controller);
   check(!i2c_send(controller, 0xa0), "it is busy after a write");
   i2c_stop(controller);
   sys.cycles += 10000;
   check(eeprom_get(controller, 0x113e) == 1 && eeprom_get(controller, 0x113f) == 2,
         "what was written can be read");
   check(eeprom_get(controller, 0x1140) == 0xff, "a write ends with the page");

   /* In the middle of a transfer */
   i2c_start(controller);
   i2c_send(controller, 0xa0);
   i2c_send(controller, 0x11);
   serializer_init_write(&stream, state, sizeof(state));
   check(controller_save(controller, &stream), "a state is saved");
   i2c_stop(controller);
   serializer_init_read(&stream, state, serializer_position(&stream));
   check(controller_load(controller, &stream), "and loaded");
   i2c_send(controller, 0x3e);
   i2c_start(controller);
   i2c_send(controller, 0xa1);
   check(i2c_receive(controller, false) == 1 && i2c_receive(controller, true) == 2,
         "the transfer goes on");
   i2c_stop(controller);

   savekey_close(controller);
   check(files_written == 1 && eeprom_file[0x113f] == 2, "the file is written");
   controller_delete(controller);
   check(files_written == 1, "but only once");

   controller = plug(CONTROLLER_SAVE_KEY, CONTROLLER_JACK_LEFT);
   check(eeprom_get(controller, 0x113f) == 2, "the file is read");
   controller_delete(controller);
   check(files_written == 1, "and not written without a change");
}

static void test_atarivox(void)
{
   int bit;
   const uint8_t value      = 0xb2;
   controller_t *controller = plug(CONTROLLER_ATARIVOX, CONTROLLER_JACK_LEFT);

   check(!strcmp(controller->about, " (serial port 'port')"), "it knows its port");
   num_sent = 0;
   for (bit = 0; bit < 10; bit++)
   {
      controller->ops->write(controller, CONTROLLER_PIN_ONE,
            bit == 0 ? false : bit == 9 ? true : ((value >> (bit - 1)) & 1) != 0);
      sys.cycles += 62;
   }
   check(num_sent == 1 && sent[0] == value, "a byte is sent");
   check(controller_read(controller, CONTROLLER_PIN_TWO), "it is ready");
   controller_delete(controller);
}

/* The whole tape, and how many songs were on it */
static controller_t *start_tape(const char *md5, unsigned key)
{
   controller_config_t config = config_for(CONTROLLER_KID_VID, CONTROLLER_JACK_RIGHT);
   controller_t *controller;

   config.rom_md5 = md5;
   controller     = controller_new(&config);
   switches.value = 0xff;

   press(controller, key);
   clear_events();
   controller_write_port(controller, 0xf);
   return controller;
}

/* How many songs there are */
static unsigned play_tape(const char *md5, unsigned key)
{
   long i;
   unsigned songs           = 0;
   uint32_t end             = 0;
   const char *file         = NULL;
   controller_t *controller = start_tape(md5, key);

   for (i = 0; i < 40000; i++)
   {
      const kidvid_sound_t sound = kidvid_take_sound(controller, 100000);

      if (sound.length)
      {
         songs += sound.position != end || sound.file != file;
         end    = sound.position + sound.length;
         file   = sound.file;
      }
      controller_update(controller);
   }
   controller_delete(controller);
   return songs;
}

static void test_kidvid(void)
{
   static uint8_t state[256];
   serializer_t stream;
   kidvid_sound_t first, second;
   int i;
   controller_t *joystick   = plug(CONTROLLER_JOYSTICK, CONTROLLER_JACK_RIGHT);
   controller_t *controller = start_tape(MD5_SMURFS, EVENT_RightKeyboard1);

   check(play_tape("", EVENT_RightKeyboard1) == 0, "other games have no tapes");
   check(play_tape(MD5_SMURFS, EVENT_RightKeyboard1) > 20, "a Smurfs tape");
   /* The last one of the table of songs */
   check(play_tape(MD5_BEARS, EVENT_RightKeyboard3) > 20, "a Berenstain Bears tape");
   check(!kidvid_take_sound(joystick, 262).length, "a joystick has no tape");

   for (i = 0; i < 1000 && !kidvid_take_sound(controller, 262).length; i++)
      controller_update(controller);
   check(i < 1000, "a song starts");
   first  = kidvid_take_sound(controller, 262);
   serializer_init_write(&stream, state, sizeof(state));
   check(controller_save(controller, &stream), "a state in a song");
   second = kidvid_take_sound(controller, 262);
   check(second.position == first.position + 262 && second.length == 262, "it goes on");
   kidvid_take_sound(controller, 5000);
   serializer_init_read(&stream, state, serializer_position(&stream));
   check(controller_load(controller, &stream), "back to the state");
   first  = kidvid_take_sound(controller, 262);
   check(first.position == second.position && first.file == second.file, "is back in the song");

   press(controller, EVENT_ConsoleReset);
   check(!kidvid_take_sound(controller, 262).length, "a rewind ends it");
   clear_events();
   controller_delete(controller);
   controller_delete(joystick);

   has_tapes = false;
   check(play_tape(MD5_SMURFS, EVENT_RightKeyboard1) == 0, "nothing plays without the files");
   has_tapes = true;
}

/* A button moves its own paddle, whatever the axis or direction of a game is */
static void test_paddles(void)
{
   static const struct
   {
      enum controller_type type;
      int up;
   } kinds[3] = {
      { CONTROLLER_PADDLES, 0 }, { CONTROLLER_PADDLES_IAXIS, -1 }, { CONTROLLER_PADDLES_IAXDR, 1 }
   };
   int i, k;

   paddles_set_range(100);
   paddles_set_digital_sensitivity(10);
   for (k = 0; k < 3; k++)
   {
      analog_connection_t a, b;
      controller_t *controller = plug(kinds[k].type, CONTROLLER_JACK_LEFT);

      check(paddles_up(controller) == kinds[k].up, "the way up");
      controller_update(controller);
      a = controller->analog[CONTROLLER_PIN_NINE];
      b = controller->analog[CONTROLLER_PIN_FIVE];
      for (i = 0; i < 10; i++)
         press(controller, EVENT_LeftPaddleADecrease);
      check(controller->analog[CONTROLLER_PIN_NINE] < a, "the first paddle");
      check(controller->analog[CONTROLLER_PIN_FIVE] == b, "and not the other");
      a = controller->analog[CONTROLLER_PIN_NINE];
      for (i = 0; i < 10; i++)
         press(controller, EVENT_LeftPaddleBIncrease);
      check(controller->analog[CONTROLLER_PIN_FIVE] > b, "the second paddle");
      check(controller->analog[CONTROLLER_PIN_NINE] == a, "and not the first");
      clear_events();
      controller_delete(controller);
   }
}

static void test_quadtari(void)
{
   controller_config_t config = config_for(CONTROLLER_QUAD_TARI, CONTROLLER_JACK_LEFT);
   controller_t *controller;

   config.attached[0] = CONTROLLER_JOYSTICK;
   config.attached[1] = CONTROLLER_LIGHTGUN;   /* that doesn't work with it */
   controller         = controller_new(&config);
   check(!strcmp(controller->name, "QT(Joystick/Joystick)"), "the name has both");

   sys.cycles                  += 1000;
   tia.dump_ports_cycles        = 0;
   tia.shadow_registers[VBLANK] = 0;
   press(controller, EVENT_QTJoystickThreeUp);
   check(controller_read_port(controller) == 0xf, "the first joystick");
   tia.shadow_registers[VBLANK] = 0x80;
   check(controller_read_port(controller) == 0xe, "the second joystick");
   check(controller_attached(controller, 1)->type == CONTROLLER_JOYSTICK, "is there");
   controller_delete(controller);
}

static void test_pointing(void)
{
   int line, changes = 0;
   uint8_t last;
   controller_t *controller = plug(CONTROLLER_TRAK_BALL, CONTROLLER_JACK_LEFT);

   pointing_set_sensitivity(10);
   controller->ops->set_mouse(controller, CONTROLLER_TRAK_BALL, 0, CONTROLLER_TRAK_BALL, 0);
   clear_events();
   events_set(&events, EVENT_MouseAxisXMove, 25);
   frames.current_frame_total_lines = 0;
   frames.current_frame_final_lines = 262;
   controller_update(controller);
   last = controller_read_port(controller);
   for (line = 0; line < 262; line++)
   {
      uint8_t now;

      frames.current_frame_total_lines = line;
      now = controller_read_port(controller);
      if ((now ^ last) & 0x2)
         changes++;
      last = now;
   }
   check(changes == 11, "25 pixels are 10 steps of a Trak-Ball in 262 lines");
   controller_delete(controller);
}

/* A state has to come back as it was, and one that is broken must not do
   anything worse than to fail */
static void test_states(void)
{
   static uint8_t state[2][512];
   int type, round;
   size_t size, i;

   for (type = CONTROLLER_UNKNOWN + 1; type < CONTROLLER_LAST; type++)
      for (round = 0; round < 200; round++)
      {
         serializer_t stream;
         controller_t *controller;
         controller_config_t config = config_for((enum controller_type)type,
                                                 CONTROLLER_JACK_RIGHT);

         config.rom_md5     = round & 1 ? MD5_SMURFS : MD5_BEARS;
         config.attached[0] = CONTROLLER_PADDLES;
         config.attached[1] = CONTROLLER_ATARIVOX;
         controller         = controller_new(&config);
         if (controller->ops->set_mouse)
            controller->ops->set_mouse(controller, (enum controller_type)type, 1,
                  (enum controller_type)type, 1);

         clear_events();
         events_set(&events, 1 + rand() % (EVENT_LAST_TYPE - 1), 1);
         controller_update(controller);
         controller_write_port(controller, rand() & 0xf);

         serializer_init_write(&stream, state[0], sizeof(state[0]));
         check(controller_save(controller, &stream), "any controller has a state");
         controller_save_motion(controller, &stream);
         size = serializer_position(&stream);

         serializer_init_read(&stream, state[0], size);
         check(controller_load(controller, &stream), "that can be loaded");
         controller_load_motion(controller, &stream);
         serializer_init_write(&stream, state[1], sizeof(state[1]));
         controller_save(controller, &stream);
         controller_save_motion(controller, &stream);
         check(serializer_position(&stream) == size && !memcmp(state[0], state[1], size),
               "and is the same then");

         for (i = 0; i < size; i++)
            if (rand() % 4 == 0)
               state[0][i] = (uint8_t)rand();
         serializer_init_read(&stream, state[0], round & 2 ? size / 2 : size);
         controller_load(controller, &stream);
         controller_load_motion(controller, &stream);
         for (i = 0; i < 100; i++)
         {
            sys.cycles += 40;
            events_set(&events, 1 + rand() % (EVENT_LAST_TYPE - 1), rand() & 1);
            controller_update(controller);
            controller_write_port(controller, rand() & 0xf);
            controller_port_written(controller);
            controller_read_port(controller);
            controller_read(controller, CONTROLLER_PIN_SIX);
         }
         controller_delete(controller);
      }
}

int main(void)
{

   sys.rng                          = &rng;
   sys.tia                          = &tia;
   sys.switches                     = &switches;
   tia.system                       = &sys;
   tia.frame_manager                = &frames;
   frames.height                    = 210;
   frames.current_frame_final_lines = 262;

   test_joystick();
   test_driving();
   test_keyboard();
   test_compumate();
   test_savekey();
   test_atarivox();
   test_kidvid();
   test_paddles();
   test_quadtari();
   test_pointing();
   test_states();

   if (!failures)
      printf("all passed\n");
   return failures != 0;
}
