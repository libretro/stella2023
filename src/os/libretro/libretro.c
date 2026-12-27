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

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <libretro.h>

#include "cheats.h"
#include "console.h"
#include "core_options.h"
#include "eeprom.h"
#include "logger.h"
#include "md5_text.h"
#include "mouse_control.h"
#include "palette.h"
#include "picture.h"
#include "rom_detect.h"
#include "version.h"

#define ROM_EXTENSIONS   "a26|bin|mvc"
#define ROM_MAX_SIZE     (512 * 1024)
#define CLAMP(value, min, max) \
   ((value) < (min) ? (min) : (value) > (max) ? (max) : (value))

static retro_log_printf_t log_cb;
static retro_video_refresh_t video_cb;
static retro_input_poll_t input_poll_cb;
static retro_input_state_t input_state_cb;
static retro_environment_t environ_cb;
static retro_audio_sample_batch_t audio_batch_cb;
static bool libretro_supports_bitmasks;

/* The content. It is lent if the frontend keeps it anyway. */
static const uint8_t *rom_image;
static uint8_t *rom_copy;
static size_t rom_size;
static char rom_md5[MD5_TEXT_SIZE];
static char *rom_path;

/* The console, and what is lent to it */
static console_t *console;
static cartridge_t *cart;
static settings_t settings;
static properties_t properties;
static properties_set_t known_properties;
static events_t events;
static rng_t rng;
static mouse_control_t mouse;
static cheats_t cheats;
static bool cpu_jammed;
/* What the ROM asks for */
static char rom_sound[16];
/* The timing decides about the sample rate, and only changes with a restart */
static enum console_timing timing;

/* The picture: where it is, and the pixels from one row to the next */
static picture_t picture;
static palette_t palette;
static uint32_t *own_pixels;     /* if the frontend lends none */
static uint32_t *pixels;
static uint32_t pitch;
static uint32_t shown_width, shown_height;

/* Memory that the frontend may change between the frames. It outlives the
   console, so that the address stays the same. */
static uint8_t system_ram[128];
static cartridge_memory_t cart_memory;   /* its RAM stays there for the frontend */
/* The EEPROM of a SaveKey or AtariVox, whichever port it is plugged into */
/* That of the cartridge, then that of a SaveKey. The frontend sees what there is. */
static uint8_t save_ram[CARTRIDGE_NVRAM_SIZE + EEPROM_SIZE];
static bool nvram_lent;
static bool eeprom_lent;

/* Lent by the TIA until the next frame */
static int16_t *audio_buffer;
static uint32_t audio_frames;

/* The options, as they are if the frontend has none */
static enum display_format setting_console;
static bool setting_savekey;
static bool option_shown[9];   /* those that can be hidden */
static char setting_palette[16] = "standard";
static enum ntsc_preset setting_filter;
static int setting_ntsc_aspect, setting_pal_aspect;
static int setting_stereo, setting_phosphor;
static int setting_phosphor_blend    = 60;
static bool setting_crop_hoverscan;
static int setting_crop_voverscan;
static int paddle_joypad_sensitivity = 3;
static int paddle_analog_sensitivity = 20;
static int paddle_mouse_sensitivity  = 20;
static int paddle_analog_deadzone    = 15;
static bool paddle_analog_absolute;
static bool lightgun_crosshair;
static int crop_left, crop_top;
static bool reset_pending;

enum { BY_ROM = 0, ALWAYS_OFF, ALWAYS_ON };

static int crosshair[2];
/* Where the mouse and the sticks have turned the paddles to */
static int32_t paddle_axis[4];
static bool is_typing;     /* on a keyboard that a controller has, in this frame */

/* ---------------------------------------------------------------------- */
/* Log                                                                    */
/* ---------------------------------------------------------------------- */

static void fallback_log(enum retro_log_level level, const char *format, ...)
{
   va_list args;

   (void)level;
   va_start(args, format);
   vfprintf(stderr, format, args);
   va_end(args);
}

void logger_log(const char *message, enum logger_level level)
{
   const enum retro_log_level mode = level == LOGGER_DEBUG ? RETRO_LOG_DEBUG :
      level == LOGGER_ERROR ? RETRO_LOG_ERROR : RETRO_LOG_INFO;

   /* One call a line, without the empty ones */
   while (*message)
   {
      const int len = (int)strcspn(message, "\n");

      if (len && log_cb)
         log_cb(mode, "%.*s\n", len, message);
      message += len;
      if (*message)
         message++;
   }
}

/* ---------------------------------------------------------------------- */
/* Sound                                                                  */
/* ---------------------------------------------------------------------- */

/* DC-blocking high-pass filter state.

   The TIA audio is unipolar: the mixing table maps volume 0..max to 0..0x7fff,
   so a sample is 0 for silence and positive for any sound -- never negative.
   That leaves a large, sound-dependent DC offset (measured ~19% of full scale)
   that thumps on playback chains reproducing sub-bass. A one-pole high-pass
   with a ~20 Hz cutoff removes it while leaving game tones (>=100 Hz)
   untouched:
      y[n] = x[n] - x[n-1] + R*y[n-1],  R = 0.996 (Q16 = 65274) at 31.4 kHz.
   State is per channel, carried across frames, and reset on load. */
typedef struct dc_block
{
   int32_t x;
   int32_t y;
} dc_block_t;

static dc_block_t dc_block[2];

/* The tape of a Kid Vid, from the system directory of the frontend */
static FILE *tape;
static const char *tape_name;

#define DC_BLOCK_R 65274

/* Interleaved stereo (L,R,...); 'frames' is the number of stereo pairs. The
   recurrence is a feedback loop, so it does not vectorise along the sample
   axis, and there are only two channels. */
static void dc_block_filter(int16_t *samples, uint32_t frames)
{
   dc_block_t left  = dc_block[0];
   dc_block_t right = dc_block[1];

   for (; frames; frames--, samples += 2)
   {
      const int32_t in_left   = samples[0];
      const int32_t in_right  = samples[1];
      const int32_t out_left  = (int32_t)(in_left - left.x +
            (((int64_t)DC_BLOCK_R * left.y) >> 16));
      const int32_t out_right = (int32_t)(in_right - right.x +
            (((int64_t)DC_BLOCK_R * right.y) >> 16));

      left.x     = in_left;
      left.y     = CLAMP(out_left, -32768, 32767);
      right.x    = in_right;
      right.y    = CLAMP(out_right, -32768, 32767);
      samples[0] = (int16_t)left.y;
      samples[1] = (int16_t)right.y;
   }

   dc_block[0] = left;
   dc_block[1] = right;
}

/* In the system directory of the frontend */
static FILE *open_system_file(const char *name)
{
   FILE *file;
   char *path;
   const char *directory = NULL;

   if (!environ_cb(RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY, &directory) || !directory ||
         !(path = (char*)malloc(strlen(directory) + strlen(name) + 2)))
      return NULL;

   sprintf(path, "%s/%s", directory, name);
   file = fopen(path, "rb");
   free(path);
   return file;
}

/* The songs are found by their place in the file, so there is only one format */
static FILE *open_tape(const char *name)
{
   uint8_t header[44];
   FILE *file = open_system_file(name);

   if (!file)
      return NULL;
   if (fread(header, 1, sizeof(header), file) == sizeof(header) &&
         !memcmp(header, "RIFF", 4) && !memcmp(header + 8, "WAVEfmt ", 8) &&
         header[20] == 1 && header[22] == 1 && header[34] == 8)
      return file;

   logger_error("The sound of a Kid Vid has to be a WAV file with 8 bits and one channel");
   fclose(file);
   return NULL;
}

static void close_tape(void)
{
   if (tape)
      fclose(tape);
   tape      = NULL;
   tape_name = NULL;
}

static int16_t add_sample(int sample, int other)
{
   sample += other;
   return (int16_t)CLAMP(sample, -32768, 32767);
}

/* A sample of the tape is a scanline, which is two of ours */
static void play_tape(controller_t *controller, bool audible)
{
   uint8_t samples[256 + 1];
   uint32_t i, count;
   int16_t *out         = audio_buffer;
   kidvid_sound_t sound = kidvid_take_sound(controller, audio_frames / 2);

   if (!sound.length || !audible)
      return;
   if (tape_name != sound.file)
   {
      close_tape();
      tape      = open_tape(sound.file);
      tape_name = sound.file;
   }
   if (!tape || fseek(tape, (long)sound.position, SEEK_SET))
      return;

   for (; sound.length; sound.length -= count)
   {
      count = sound.length < 256 ? sound.length : 256;

      /* With the next one, for what is in between */
      memset(samples, 0x80, sizeof(samples));
      if (!fread(samples, 1, count + 1, tape) || fseek(tape, -1, SEEK_CUR))
         return;
      for (i = 0; i < count; i++, out += 4)
      {
         const int now  = (samples[i] - 0x80) * 128;
         const int next = (samples[i] + samples[i + 1] - 0x100) * 64;

         out[0] = add_sample(out[0], now);
         out[1] = add_sample(out[1], now);
         out[2] = add_sample(out[2], next);
         out[3] = add_sample(out[3], next);
      }
   }
}

static void take_audio(void)
{
   audio_buffer = tia_take_audio_frame(&console->machine->tia, &audio_frames);
}

static float get_audio_rate(void)
{
   return timing == CONSOLE_NTSC ? (262 * 76 * 60) / 38.0f : (312 * 76 * 50) / 38.0f;
}

/* ---------------------------------------------------------------------- */
/* Picture                                                                */
/* ---------------------------------------------------------------------- */

#define is_60hz()           (!console || console_refresh_rate(console) == 60)
#define get_video_zoom()    (picture.filtered ? 2 : 1)
#define get_video_width()   picture_width(&picture, 160u)
#define get_video_height()  tia_height(&console->machine->tia)
#define get_render_width()  (picture.filtered ? PICTURE_MAX_WIDTH : 160u * 2)
#define get_render_height() (get_video_height() * get_video_zoom())

static float get_pixel_aspect(void)
{
   const int percent = is_60hz() ? setting_ntsc_aspect : setting_pal_aspect;

   if (percent)
      return (float)(percent / 100.0);
   return is_60hz() ? (float)((6.1363635f / 3.579545454f) / 2.0)
                    : (7.3750000f / (4.43361875f * 4.0f / 5.0f)) / 2.0f;
}

static void load_user_palette(void)
{
   uint8_t data[PALETTE_FILE_SIZE + 1];
   FILE *file = open_system_file("stella.pal");

   if (!file)
      logger_info("There is no stella.pal in the system directory");
   else
   {
      if (!palette_load_user(&palette, data, fread(data, 1, sizeof(data), file)))
         logger_error("stella.pal has to be 792 bytes long");
      fclose(file);
   }
}

static void apply_palette(void)
{
   uint32_t colors[256];

   if (!strcmp(setting_palette, "user") && !palette.has_user)
      load_user_palette();
   palette_get(&palette, palette_type_from_name(&palette, setting_palette),
         console->machine->system.timing, colors);
   picture_set_palette(&picture, colors, NULL);
}

static void apply_filter(void)
{
   if (setting_filter != NTSC_PRESET_OFF)
      ntsc_filter_set_preset(&picture.ntsc, setting_filter);
   picture_enable_filter(&picture, setting_filter != NTSC_PRESET_OFF);
}

static void apply_phosphor(void)
{
   /* "autoon" stays on once the picture has flickered */
   static const char *const modes[5] = { "byrom", "never", "always", "auto", "autoon" };

   settings_set(&settings, "tv.phosphor", modes[setting_phosphor]);
   settings_set_int(&settings, "tv.phosblend", setting_phosphor_blend);
   console_set_phosphor(console);
}

static void apply_stereo(void)
{
   settings_set(&settings, "audio.stereo", setting_stereo == ALWAYS_ON ? "1" : "0");
   properties_set(&properties, PROP_CART_SOUND,
         setting_stereo == ALWAYS_OFF ? "MONO" : rom_sound);
}

static void apply_paddles(void)
{
   paddles_set_digital_sensitivity(paddle_joypad_sensitivity);
   paddles_set_sensitivity(paddle_analog_sensitivity);
}

static void draw_crosshair(int x, int y)
{
   int i;
   const int size     = 3;
   const int width    = (int)get_video_width();
   const int height   = (int)get_video_height();
   const int zoom     = get_video_zoom();
   const int x_start  = CLAMP(x - size * zoom, 0, width);
   const int x_end    = CLAMP(x + size * zoom + (zoom > 1), 0, width - 1);
   const int y_start  = CLAMP(y - size, 0, height);
   const int y_end    = CLAMP(y + size, 0, height - 1);
   uint32_t *row      = pixels + (size_t)y * pitch;

   if (x <= 0 || y <= 0 || x >= width || y >= height)
      return;

   for (i = x_start; i <= x_end; i++)
      row[i] = ((i - x) & zoom) ? 0x0000ff : 0xffffff;
   for (i = y_start; i <= y_end; i++)
   {
      row    = pixels + (size_t)i * pitch;
      row[x] = ((i - y) & 1) ? 0x0000ff : 0xffffff;
      if (zoom > 1 && x + 1 < width)
         row[x + 1] = row[x];
   }
}

static void render_video(void)
{
   struct retro_framebuffer fb;
   const tia_t *tia      = &console->machine->tia;
   const uint32_t width  = get_video_width();
   const uint32_t height = get_video_height();

   /* Draw right into the memory of the frontend, if it has some. It takes the
      memory back as a whole, so this can't be done for a part of the picture. */
   pixels = NULL;
   if (!crop_left && !crop_top)
   {
      memset(&fb, 0, sizeof(fb));
      fb.width        = width;
      fb.height       = height;
      fb.access_flags = RETRO_MEMORY_ACCESS_WRITE;

      if (environ_cb(RETRO_ENVIRONMENT_GET_CURRENT_SOFTWARE_FRAMEBUFFER, &fb) &&
            fb.format == RETRO_PIXEL_FORMAT_XRGB8888 && !(fb.pitch & 3) &&
            fb.pitch >= (size_t)width * 4)
      {
         pixels = (uint32_t*)fb.data;
         pitch  = (uint32_t)(fb.pitch / 4);
      }
   }
   if (!pixels)
   {
      if (!own_pixels && !(own_pixels = (uint32_t*)malloc((size_t)PICTURE_MAX_WIDTH *
                  PICTURE_MAX_HEIGHT * sizeof(*own_pixels))))
         return;
      pixels = own_pixels;
      pitch  = PICTURE_MAX_WIDTH;
   }

   picture_render(&picture, tia_frame_buffer(tia), 160, height, pixels, pitch);

   if (lightgun_crosshair && crosshair[0] && crosshair[1])
      draw_crosshair(crosshair[0], crosshair[1]);

   video_cb(pixels + crop_left + (size_t)crop_top * pitch, width - crop_left,
         height - crop_top * 2, (size_t)pitch * 4);
}

/* ---------------------------------------------------------------------- */
/* Console                                                                */
/* ---------------------------------------------------------------------- */

static void on_message(void *data, const char *text) { }
static void on_map_controller(void *data, enum controller_type type, enum controller_jack jack,
                              enum controller_type first, enum controller_type second) { }

static void on_set_phosphor(void *data, bool enable, int blend)
{
   picture_enable_phosphor(&picture, enable, blend);
}

static void on_phosphor_detected(void *data, bool enable)
{
   picture_enable_phosphor(&picture, enable, -1);
}

/* The frontend loads and saves this memory, so no file is involved */
static uint8_t *on_lend_eeprom(void *data)
{
   eeprom_lent = true;
   return save_ram + CARTRIDGE_NVRAM_SIZE;
}

/* Without the sound of the Kid Vid, its games go on after a short while */
static bool on_ask_file(void *data, const char *name)
{
   FILE *file = open_tape(name);

   if (!file)
      return false;
   fclose(file);
   return true;
}

/* Where the light gun points to, the picture is this big */
#define GUN_WIDTH  640
#define GUN_HEIGHT 480

static void on_ask_picture(void *data, int rect[4])
{
   rect[0] = 0;
   rect[1] = 0;
   rect[2] = GUN_WIDTH;
   rect[3] = GUN_HEIGHT;
}

static void destroy_console(void)
{
   audio_buffer = NULL;
   audio_frames = 0;
   close_tape();
   if (!cart)
      return;

   cheats_set_console(&cheats, NULL);
   console_delete(console);
   cartridge_delete(cart);
   console = NULL;
   cart    = NULL;
   properties_free(&properties);
   properties_set_free(&known_properties);
   settings_free(&settings);
   picture_free(&picture);
}

/* What the name of the ROM is, and its length */
static const char *get_rom_name(int *length)
{
   const char *c;
   const char *name = rom_path;
   const char *end  = NULL;

   for (c = rom_path; *c; c++)
      if (*c == '/' || *c == '\\')
      {
         name = c + 1;
         end  = NULL;
      }
      else if (*c == '.')
         end = c;
   *length = (int)((end ? end : c) - name);
   return name;
}

static void tell_about_controller(int which)
{
   char text[200];
   const controller_t *controller = console->controllers[which];
   const bool swapped = !strcmp(properties_get(&properties, PROP_CONSOLE_SWAP_PORTS), "YES");

   sprintf(text, "  Controller %d:    %.60s in %s port%.80s", which, controller->name,
         (controller->jack == CONTROLLER_JACK_LEFT) != swapped ? "left" : "right",
         controller->about ? controller->about : "");
   logger_info(text);
}

static void tell_about_console(void)
{
   char text[300];

   logger_info("Game console created:");
   sprintf(text, "  Cart Name:       %.250s", properties_get(&properties, PROP_CART_NAME));
   logger_info(text);
   sprintf(text, "  Cart MD5:        %.32s", properties_get(&properties, PROP_CART_MD5));
   logger_info(text);
   tell_about_controller(0);
   tell_about_controller(1);
   sprintf(text, "  Display Format:  %s", console_format_text(console));
   logger_info(text);
   sprintf(text, "  Bankswitch Type: %s", cart->about);
   logger_info(text);
}

static void update_mouse(void)
{
   mouse_control_init(&mouse, console->controllers[0], console->controllers[1],
         &properties, settings_get(&settings, "usemouse"));
}

static bool open_cart(void)
{
   cart_source_t source;
   char name[256];
   int length;
   const char *start = get_rom_name(&length);

   sprintf(name, "%.*s", CLAMP(length, 0, 240), start);
   memset(&source, 0, sizeof(source));
   source.image    = rom_image;
   source.size     = rom_size;
   source.path     = rom_path;
   source.settings = &settings;
   source.memory   = &cart_memory;
   source.message  = on_message;
   strcpy(source.md5, rom_md5);

   settings_set_int(&settings, "romloadcount", -1);   /* the first one of several games */
   if (!(cart = console_open_cart(&source, name, &known_properties, &properties)))
      logger_error(source.error);
   return cart != NULL;
}

static bool open_console(void)
{
   console_config_t config;

   memset(&config, 0, sizeof(config));
   config.host.set_phosphor            = on_set_phosphor;
   config.host.phosphor_detected       = on_phosphor_detected;
   config.host.map_controller          = on_map_controller;
   config.host.controllers.picture     = on_ask_picture;
   config.host.controllers.file_exists = on_ask_file;
   config.host.controllers.eeprom_lend = on_lend_eeprom;

   config.settings       = &settings;
   config.properties     = &properties;
   config.cart           = cart;
   config.events         = &events;
   config.rng            = &rng;
   /* The same content and input always have to play out the same way */
   config.seed           = 0x2600;
   config.rom_name       = rom_path;
   if (!(console = console_new(&config)))
   {
      logger_error("Out of memory");
      return false;
   }

   if (cart->ops->lend_nvram)
      nvram_lent = cart->ops->lend_nvram(cart, save_ram);
   return true;
}

static bool create_console(void)
{
   if (!settings_init(&settings))
      return false;
   memset(&events, 0, sizeof(events));
   rng_seed(&rng, 0);
   picture_init(&picture);
   palette_init(&palette, &settings);
   console_load_controller_settings(&settings);

   settings_set(&settings, "format", display_format_name(setting_console));
   if (setting_savekey)
      settings_set(&settings, "rc", "SAVEKEY");

   properties_init(&properties);
   properties_set_init(&known_properties);
   if (!open_cart())
   {
      properties_free(&properties);
      properties_set_free(&known_properties);
      settings_free(&settings);
      return false;
   }
   sprintf(rom_sound, "%.15s", properties_get(&properties, PROP_CART_SOUND));
   apply_stereo();
   if (!open_console())
      return false;

   timing = console->machine->system.timing;
   update_mouse();
   apply_palette();
   apply_filter();
   apply_paddles();
   apply_phosphor();
   console_set_sound(console);
   tell_about_console();

   /* Detecting the format has made some sound already */
   take_audio();
   audio_frames = 0;
   cpu_jammed   = false;

   /* The first frame writes this back, it must not carry over from other
      content */
   memset(system_ram, 0, sizeof(system_ram));
   cheats_set_console(&cheats, console);
   return true;
}

static void run_frame(void)
{
   machine_t *machine = console->machine;
   tia_t *tia         = &machine->tia;
   /* Run until the TV has a complete frame. Its first line may start within the
      same instruction, so the current line doesn't tell. No program may take
      longer than that, whatever it does. */
   const uint64_t end = machine->system.cycles + 76 * 1000;

   /* What the frontend has changed */
   m6532_update_emulation(&machine->riot);
   memcpy(machine->riot.ram, system_ram, sizeof(system_ram));
   cheats_update(&cheats);

   controller_update(console->controllers[0]);
   controller_update(console->controllers[1]);
   switches_update(&machine->switches);

   tia_clear_pending_frame(tia);
   while (!tia_new_frame_pending(tia) && machine->system.cycles < end)
   {
      if (!cpu_jammed)
         cpu_jammed = !m6502_execute_lines(&machine->cpu, end - machine->system.cycles);
      else
      {
         /* An invalid instruction stops the CPU for good, but nothing else */
         machine->system.cycles++;
         tia_update_emulation(tia);
         m6532_update_emulation(&machine->riot);
      }
   }

   /* Part of the state, so it must not depend on whether the frame is shown */
   tia_render_to_frame_buffer(tia);

   take_audio();
   memcpy(system_ram, machine->riot.ram, sizeof(system_ram));
}

/* ---------------------------------------------------------------------- */
/* Input                                                                  */
/* ---------------------------------------------------------------------- */

#define JOYPAD(id)                (1 << RETRO_DEVICE_ID_JOYPAD_##id)
#define set_event(event, value)   events_set(&events, event, value)
#define set_button(event, id)     events_set(&events, event, (buttons & JOYPAD(id)) != 0)
#define get_mouse(pad, id) \
   input_state_cb(pad, RETRO_DEVICE_MOUSE, 0, RETRO_DEVICE_ID_MOUSE_##id)
#define get_stick(pad, id) \
   input_state_cb(pad, RETRO_DEVICE_ANALOG, RETRO_DEVICE_INDEX_ANALOG_LEFT, \
         RETRO_DEVICE_ID_ANALOG_##id)
#define get_lightgun(pad, id) \
   input_state_cb(pad, RETRO_DEVICE_LIGHTGUN, 0, RETRO_DEVICE_ID_LIGHTGUN_##id)

static int get_buttons(unsigned pad)
{
   int i;
   int buttons = 0;

   if (libretro_supports_bitmasks)
      return input_state_cb(pad, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_MASK);

   for (i = 0; i <= RETRO_DEVICE_ID_JOYPAD_R3; i++)
      if (input_state_cb(pad, RETRO_DEVICE_JOYPAD, 0, i))
         buttons |= 1 << i;
   return buttons;
}

static int32_t get_mouse_speed(unsigned pad)
{
   const int32_t x = get_mouse(pad, X);

   return get_mouse(pad, RIGHT) ? x * 3 : x;
}

static int32_t outside_deadzone(int32_t axis)
{
   return paddle_analog_deadzone && abs(axis) < paddle_analog_deadzone * 0x7fff / 100 ? 0 : axis;
}

#define get_stick_x(pad) outside_deadzone(get_stick(pad, X))
#define get_stick_y(pad) outside_deadzone(get_stick(pad, Y))

/* The events of the controllers on one side, by the number of the joystick or
   paddle; those of a paddle are for A, and B is behind it */
typedef struct side_events
{
   enum event_type up, fire, fire5, fire9;
   enum event_type wheel, wheel_ccw, wheel_cw, wheel_fire;
   enum event_type paddle_axis[2], paddle_increase[2], paddle_decrease[2], paddle_fire[2];
} side_events_t;

static const side_events_t sides[2] = {
   { EVENT_LeftJoystickUp, EVENT_LeftJoystickFire,
     EVENT_LeftJoystickFire5, EVENT_LeftJoystickFire9,
     EVENT_LeftDrivingAnalog, EVENT_LeftDrivingCCW, EVENT_LeftDrivingCW, EVENT_LeftDrivingFire,
     { EVENT_LeftPaddleAAnalog, EVENT_LeftPaddleBAnalog },
     { EVENT_LeftPaddleAIncrease, EVENT_LeftPaddleBIncrease },
     { EVENT_LeftPaddleADecrease, EVENT_LeftPaddleBDecrease },
     { EVENT_LeftPaddleAFire, EVENT_LeftPaddleBFire } },
   { EVENT_RightJoystickUp, EVENT_RightJoystickFire,
     EVENT_RightJoystickFire5, EVENT_RightJoystickFire9,
     EVENT_RightDrivingAnalog, EVENT_RightDrivingCCW, EVENT_RightDrivingCW, EVENT_RightDrivingFire,
     { EVENT_RightPaddleAAnalog, EVENT_RightPaddleBAnalog },
     { EVENT_RightPaddleAIncrease, EVENT_RightPaddleBIncrease },
     { EVENT_RightPaddleADecrease, EVENT_RightPaddleBDecrease },
     { EVENT_RightPaddleAFire, EVENT_RightPaddleBFire } }
};

/* 'up' is followed by the events of down, left and right */
static void update_directions(enum event_type up, int buttons)
{
   /* No joystick can be moved in opposite directions */
   const bool down  = (buttons & JOYPAD(DOWN)) != 0;
   const bool right = (buttons & JOYPAD(RIGHT)) != 0;

   set_event(up, !down && (buttons & JOYPAD(UP)));
   set_event((enum event_type)(up + 1), down);
   set_event((enum event_type)(up + 2), !right && (buttons & JOYPAD(LEFT)));
   set_event((enum event_type)(up + 3), right);
}

static void update_wheel(const side_events_t *side, unsigned pad, int buttons)
{
   const int32_t mouse_x = get_mouse_speed(pad);
   const int32_t axis    = mouse_x ? mouse_x * paddle_mouse_sensitivity * 50 : get_stick_x(pad);

   if (get_mouse(pad, LEFT))
      buttons |= JOYPAD(B);
   set_event(side->wheel, CLAMP(axis, -0x7fff, 0x7fff));
   set_button(side->wheel_ccw, LEFT);
   set_button(side->wheel_cw, RIGHT);
   set_button(side->wheel_fire, B);
}

/* 'up' is 1 or -1 if up is the same as right or left, or 0 if it is nothing */
static void update_paddle(const side_events_t *side, int which, unsigned pad, int buttons,
      int up, int32_t *axis)
{
   int32_t mouse = get_mouse_speed(pad);
   int32_t stick = get_stick_x(pad);

   if (up)
   {
      const int32_t mouse_y = get_mouse(pad, Y);

      mouse -= up * (get_mouse(pad, RIGHT) ? mouse_y * 3 : mouse_y);
      stick -= up * get_stick_y(pad);
      if (buttons & JOYPAD(UP))
         buttons |= up > 0 ? JOYPAD(RIGHT) : JOYPAD(LEFT);
      if (buttons & JOYPAD(DOWN))
         buttons |= up > 0 ? JOYPAD(LEFT) : JOYPAD(RIGHT);
   }

   mouse = mouse ? *axis + mouse * paddle_mouse_sensitivity :
      paddle_analog_absolute ? stick : *axis + stick / 50;
   *axis = CLAMP(mouse, -0x7fff, 0x7fff);
   if (get_mouse(pad, LEFT))
      buttons |= JOYPAD(B);
   set_event(side->paddle_axis[which], *axis);
   set_button(side->paddle_increase[which], LEFT);
   set_button(side->paddle_decrease[which], RIGHT);
   set_button(side->paddle_fire[which], B);
}

static void update_lightgun(unsigned pad)
{
   /* Scale from -0x8000..0x7fff to the picture */
   const int32_t x     = (get_lightgun(pad, SCREEN_X) + 0x7fff) * GUN_WIDTH / 0xffff;
   const int32_t y     = (get_lightgun(pad, SCREEN_Y) + 0x7fff) * GUN_HEIGHT / 0xffff;
   const bool trigger  = get_lightgun(pad, TRIGGER) != 0;

   crosshair[0] = x > 0 ? x * (int)get_video_width() / GUN_WIDTH : 0;
   crosshair[1] = y > 0 ? y * (int)get_video_height() / GUN_HEIGHT : 0;

   set_event(EVENT_MouseAxisXValue, x);
   set_event(EVENT_MouseAxisYValue, y);
   set_event(EVENT_MouseButtonLeftValue, trigger);
   set_event(EVENT_MouseButtonRightValue, trigger);
}

static void update_mouse_or_ball(unsigned pad, int buttons)
{
   int32_t x        = get_mouse(pad, X);
   int32_t y        = get_mouse(pad, Y);
   int32_t stick_x  = get_stick(pad, X);
   int32_t stick_y  = get_stick(pad, Y);
   const float tilt = (float)sqrt((float)stick_x * stick_x + (float)stick_y * stick_y);

   if (paddle_analog_deadzone && tilt <= paddle_analog_deadzone * 0x7fff / 100)
      stick_x = stick_y = 0;

   x += stick_x * paddle_analog_sensitivity / 80000;
   y += stick_y * paddle_analog_sensitivity / 80000;

   if (buttons & JOYPAD(LEFT))
      x -= paddle_joypad_sensitivity;
   else if (buttons & JOYPAD(RIGHT))
      x += paddle_joypad_sensitivity;
   if (buttons & JOYPAD(UP))
      y -= paddle_joypad_sensitivity;
   else if (buttons & JOYPAD(DOWN))
      y += paddle_joypad_sensitivity;

   set_event(EVENT_MouseAxisXMove, x);
   set_event(EVENT_MouseAxisYMove, y);
   set_event(EVENT_MouseButtonLeftValue, get_mouse(pad, LEFT) || (buttons & JOYPAD(B)));
   set_event(EVENT_MouseButtonRightValue, get_mouse(pad, RIGHT) || (buttons & JOYPAD(A)));
}

static bool is_key(unsigned key)
{
   return input_state_cb(0, RETRO_DEVICE_KEYBOARD, 0, key) != 0;
}

/* The keys 1 to 9, *, 0 and # of a keyboard controller, or of the tapes of a Kid Vid. The
   pad has them as well, unless somebody types: a frontend may have some keys on it. */
static void update_keypad(int which, int buttons)
{
   static const uint16_t keys[2][12] = {
      { RETROK_1, RETROK_2, RETROK_3, RETROK_q, RETROK_w, RETROK_e,
        RETROK_a, RETROK_s, RETROK_d, RETROK_z, RETROK_x, RETROK_c },
      { RETROK_8, RETROK_9, RETROK_0, RETROK_i, RETROK_o, RETROK_p,
        RETROK_k, RETROK_l, RETROK_SEMICOLON, RETROK_COMMA, RETROK_PERIOD, RETROK_SLASH }
   };
   int i;
   int pressed     = 0;
   const int first = which ? EVENT_RightKeyboard1 : EVENT_LeftKeyboard1;

   for (i = 0; i < 12; i++)
      if (is_key(keys[which][i]))
         pressed |= 1 << i;

   if (pressed)
      is_typing = true;
   else
   {
      /* The directions are the keys around the 5 */
      const int x = (buttons & JOYPAD(LEFT)) ? 0 : (buttons & JOYPAD(RIGHT)) ? 2 : 1;
      const int y = (buttons & JOYPAD(UP)) ? 0 : (buttons & JOYPAD(DOWN)) ? 2 : 1;

      if (x != 1 || y != 1)
         pressed |= 1 << (y * 3 + x);
      if (buttons & JOYPAD(B))
         pressed |= 1 << 4;
      if (buttons & JOYPAD(Y))
         pressed |= 1 << 9;
      if (buttons & JOYPAD(A))
         pressed |= 1 << 10;
      if (buttons & JOYPAD(X))
         pressed |= 1 << 11;
   }

   for (i = 0; i < 12; i++)
      set_event((enum event_type)(first + i), (pressed >> i) & 1);
}

/* The keyboard of the CompuMate, on both sides. It has other places for some characters,
   which are where they are on a PC. */
static void update_compumate(void)
{
   static const struct
   {
      uint16_t key, event, shifted;
   } keys[] = {
      { RETROK_LCTRL,        EVENT_CompuMateFunc,         EVENT_CompuMateFunc },
      { RETROK_RCTRL,        EVENT_CompuMateFunc,         EVENT_CompuMateFunc },
      { RETROK_LSHIFT,       EVENT_CompuMateShift,        EVENT_CompuMateShift },
      { RETROK_RSHIFT,       EVENT_CompuMateShift,        EVENT_CompuMateShift },
      { RETROK_COMMA,        EVENT_CompuMateComma,        EVENT_CompuMateComma },
      { RETROK_PERIOD,       EVENT_CompuMatePeriod,       EVENT_CompuMatePeriod },
      { RETROK_RETURN,       EVENT_CompuMateEnter,        EVENT_CompuMateEnter },
      { RETROK_KP_ENTER,     EVENT_CompuMateEnter,        EVENT_CompuMateEnter },
      { RETROK_SPACE,        EVENT_CompuMateSpace,        EVENT_CompuMateSpace },
      { RETROK_LEFTBRACKET,  EVENT_CompuMateLeftBracket,  EVENT_CompuMateLeftBracket },
      { RETROK_RIGHTBRACKET, EVENT_CompuMateRightBracket, EVENT_CompuMateRightBracket },
      { RETROK_MINUS,        EVENT_CompuMateMinus,        EVENT_CompuMateMinus },
      { RETROK_QUOTE,        EVENT_CompuMateQuote,        EVENT_CompuMateQuote },
      { RETROK_BACKSPACE,    EVENT_CompuMateBackspace,    EVENT_CompuMateBackspace },
      { RETROK_EQUALS,       EVENT_CompuMateEquals,       EVENT_CompuMatePlus },
      { RETROK_SLASH,        EVENT_CompuMateSlash,        EVENT_CompuMateQuestion }
   };
   unsigned i;
   const bool shift = is_key(RETROK_LSHIFT) || is_key(RETROK_RSHIFT);

   for (i = EVENT_CompuMateFunc; i <= EVENT_CompuMateSlash; i++)
      set_event((enum event_type)i, 0);

   for (i = 0; i < 10 + 26 + sizeof(keys) / sizeof(keys[0]); i++)
   {
      const unsigned key = i < 10 ? RETROK_0 + i : i < 36 ? RETROK_a + i - 10 : keys[i - 36].key;

      if (is_key(key))
      {
         set_event((enum event_type)(i < 10 ? EVENT_CompuMate0 + i :
                  i < 36 ? EVENT_CompuMateA + i - 10 :
                  shift ? keys[i - 36].shifted : keys[i - 36].event), 1);
         is_typing = true;
      }
   }
}

/* The second controller of a QuadTari, which has the events of a joystick */
static void update_second(int which, unsigned *pad)
{
   int buttons;
   controller_t *second = controller_attached(console->controllers[which], 1);

   if (!second || second->type == CONTROLLER_SAVE_KEY || second->type == CONTROLLER_ATARIVOX)
      return;

   buttons = get_buttons((*pad)++);
   if (second->type == CONTROLLER_PADDLES)
   {
      /* Only their buttons can be read */
      set_button(which ? EVENT_QTPaddle4AFire : EVENT_QTPaddle3AFire, B);
      buttons = get_buttons((*pad)++);
      set_button(which ? EVENT_QTPaddle4BFire : EVENT_QTPaddle3BFire, B);
      return;
   }
   update_directions(which ? EVENT_QTJoystickFourUp : EVENT_QTJoystickThreeUp, buttons);
   set_button(which ? EVENT_QTJoystickFourFire : EVENT_QTJoystickThreeFire, B);
}

static bool has_mouse(enum controller_type type)
{
   return type == CONTROLLER_AMIGA_MOUSE || type == CONTROLLER_ATARI_MOUSE
       || type == CONTROLLER_TRAK_BALL   || type == CONTROLLER_MINDLINK;
}

/* Returns the buttons of the first pad */
static int update_side(int which, unsigned *pad)
{
   const side_events_t *side = &sides[which];
   const int first           = get_buttons(*pad);
   const int buttons         = first;
   controller_t *controller  = controller_attached(console->controllers[which], 0);

   if (!controller)
      controller = console->controllers[which];

   switch (controller->type)
   {
      case CONTROLLER_JOY_2B_PLUS:
      case CONTROLLER_BOOSTER_GRIP:
         set_button(side->fire9, Y);
         /* fall through */
      case CONTROLLER_GENESIS:
         set_button(side->fire5, A);
         /* fall through */
      case CONTROLLER_JOYSTICK:
         update_directions(side->up, buttons);
         set_button(side->fire, B);
         break;

      case CONTROLLER_DRIVING:
         update_wheel(side, *pad, buttons);
         break;

      case CONTROLLER_PADDLES:
         update_paddle(side, 0, *pad, buttons, paddles_up(controller), &paddle_axis[which * 2]);
         (*pad)++;
         update_paddle(side, 1, *pad, get_buttons(*pad), paddles_up(controller),
               &paddle_axis[which * 2 + 1]);
         break;

      case CONTROLLER_LIGHTGUN:
         if (which == 0 || console->controllers[0]->type != CONTROLLER_LIGHTGUN)
            update_lightgun(*pad);
         break;

      case CONTROLLER_AMIGA_MOUSE:
      case CONTROLLER_ATARI_MOUSE:
      case CONTROLLER_TRAK_BALL:
      case CONTROLLER_MINDLINK:
         /* There is one mouse, for the first of them */
         if (which == 0 || !has_mouse(console->controllers[0]->type))
            update_mouse_or_ball(*pad, buttons);
         break;

      case CONTROLLER_KEYBOARD:
      case CONTROLLER_KID_VID:
         update_keypad(which, buttons);
         break;

      case CONTROLLER_COMPUMATE:
         if (which == 0)
            update_compumate();
         break;

      case CONTROLLER_SAVE_KEY:
      case CONTROLLER_ATARIVOX:
         /* Nobody holds these */
         return first;

      default:
         break;
   }
   (*pad)++;
   return first;
}

/* A switch with a button for each side. It stays where it is without them, which is a
   part of the state. */
static void update_switch(int buttons, int first, enum event_type first_event,
      int second, enum event_type second_event)
{
   set_event(first_event, (buttons & first) && !(buttons & second));
   set_event(second_event, (buttons & second) != 0);
}

static void update_input(void)
{
   int buttons;
   unsigned pad = 0;

   if (!input_poll_cb)
      return;
   input_poll_cb();

   crosshair[0] = crosshair[1] = 0;
   is_typing = false;
   buttons   = update_side(0, &pad);
   update_side(1, &pad);
   update_second(0, &pad);
   update_second(1, &pad);

   /* Those that a frontend has on the same keys aren't meant then */
   if (is_typing)
      buttons = 0;

   update_switch(buttons, JOYPAD(L), EVENT_ConsoleLeftDiffA, JOYPAD(L2), EVENT_ConsoleLeftDiffB);
   update_switch(buttons, JOYPAD(R), EVENT_ConsoleRightDiffA, JOYPAD(R2), EVENT_ConsoleRightDiffB);
   update_switch(buttons, JOYPAD(L3), EVENT_ConsoleColor, JOYPAD(R3), EVENT_ConsoleBlackWhite);
   set_button(EVENT_ConsoleSelect, SELECT);
   set_button(EVENT_ConsoleReset, START);
}

/* ---------------------------------------------------------------------- */
/* Options                                                                */
/* ---------------------------------------------------------------------- */

static const char *get_option(const char *key)
{
   struct retro_variable var;

   var.key   = key;
   var.value = NULL;
   return environ_cb(RETRO_ENVIRONMENT_GET_VARIABLE, &var) ? var.value : NULL;
}

/* Which of the texts it is, the first one if it is none of them */
static int find_text(const char *text, const char *const *texts, int count)
{
   int i;

   for (i = 0; i < count; i++)
      if (!strcmp(text, texts[i]))
         return i;
   return 0;
}

/* All of these return whether it has changed, and leave it alone if the
   frontend doesn't know the option */
static bool update_choice(const char *key, int *setting, const char *const *texts, int count)
{
   const char *text = get_option(key);
   const int value  = text ? find_text(text, texts, count) : *setting;
   const bool same  = value == *setting;

   *setting = value;
   return !same;
}

static bool update_number(const char *key, int *setting)
{
   const char *text = get_option(key);
   const int value  = text ? atoi(text) : *setting;   /* "par" is 0 */
   const bool same  = value == *setting;

   *setting = value;
   return !same;
}

static void update_switch_option(const char *key, bool *setting)
{
   const char *text = get_option(key);

   if (text)
      *setting = !strcmp(text, "enabled");
}

static void update_geometry(void)
{
   struct retro_system_av_info av_info;

   retro_get_system_av_info(&av_info);
   environ_cb(RETRO_ENVIRONMENT_SET_GEOMETRY, &av_info);
}

/* Without a console, they are only read. */
enum
{
   USES_PADDLES  = 1,
   USES_WHEEL    = 2,
   USES_MOUSE    = 4,      /* or a trackball */
   USES_LIGHTGUN = 8
};

static int get_used_devices(void)
{
   int i;
   int devices = 0;

   for (i = 0; i < 2; i++)
   {
      const controller_t *controller = controller_attached(console->controllers[i], 0);
      const enum controller_type type =
         controller ? controller->type : console->controllers[i]->type;

      if (type == CONTROLLER_PADDLES)
         devices |= USES_PADDLES;
      else if (type == CONTROLLER_DRIVING)
         devices |= USES_WHEEL;
      else if (type == CONTROLLER_LIGHTGUN)
         devices |= USES_LIGHTGUN;
      else if (has_mouse(type))
         devices |= USES_MOUSE;
   }
   return devices;
}

static bool uses_phosphor_blend(void)
{
   const char *mode = get_option("stella_phosphor");

   if (mode && strcmp(mode, "auto") != 0)
      return strcmp(mode, "off") != 0;
   return !strcmp(properties_get(&properties, PROP_DISPLAY_PHOSPHOR), "YES")
       && atoi(properties_get(&properties, PROP_DISPLAY_PP_BLEND)) < 0;
}

static bool show_option(const char *key, bool visible, bool *was_visible)
{
   struct retro_core_option_display display;
   const bool changed = visible != *was_visible;

   display.key     = key;
   display.visible = visible;
   *was_visible    = visible;
   environ_cb(RETRO_ENVIRONMENT_SET_CORE_OPTIONS_DISPLAY, &display);
   return changed;
}

/* Hides the options that do nothing for what is running. The frontend calls this as
   well, when an option has another value. Returns whether anything has changed. */
static bool RETRO_CALLCONV show_options(void)
{
   static const struct
   {
      const char *key;
      int devices;
   } options[] = {
      { "stella_paddle_joypad_sensitivity", USES_PADDLES | USES_MOUSE },
      { "stella_paddle_analog_sensitivity", USES_PADDLES | USES_MOUSE },
      { "stella_paddle_analog_deadzone",    USES_PADDLES | USES_MOUSE | USES_WHEEL },
      { "stella_paddle_analog_absolute",    USES_PADDLES },
      { "stella_paddle_mouse_sensitivity",  USES_PADDLES | USES_WHEEL },
      { "stella_lightgun_crosshair",        USES_LIGHTGUN }
   };
   size_t i;
   bool changed      = false;
   const int devices = console ? get_used_devices() : ~0;

   for (i = 0; i < sizeof(options) / sizeof(options[0]); i++)
      changed |= show_option(options[i].key, (options[i].devices & devices) != 0,
            &option_shown[i]);

   changed |= show_option("stella_phosphor_blend", !console || uses_phosphor_blend(),
         &option_shown[i++]);
   changed |= show_option("stella_ntsc_aspect", !console || is_60hz(), &option_shown[i++]);
   changed |= show_option("stella_pal_aspect", !console || !is_60hz(), &option_shown[i]);
   return changed;
}

static void update_options(void)
{
   static const char *const formats[] = {
      "auto", "ntsc", "pal", "secam", "ntsc50", "pal60", "secam60"
   };
   static const char *const filters[] = {
      "disabled", "rgb", "s-video", "composite", "badly adjusted"
   };
   static const char *const modes[]   = {
      "auto", "off", "on", "while flickering", "after flickering"
   };
   const char *text;
   int format        = setting_console;
   int filter        = setting_filter;
   const int old_top = setting_crop_voverscan;
   const bool crop   = setting_crop_hoverscan;
   bool geometry     = false;
   bool changed;

   if (update_choice("stella_console", &format, formats, 7))
   {
      setting_console = (enum display_format)format;
      reset_pending   = true;
   }

   if (update_choice("stella_filter", &filter, filters, 5))
   {
      setting_filter = (enum ntsc_preset)filter;
      geometry       = true;
      if (console)
         apply_filter();
   }

   update_switch_option("stella_crop_hoverscan", &setting_crop_hoverscan);
   update_number("stella_crop_voverscan", &setting_crop_voverscan);
   if (crop != setting_crop_hoverscan || old_top != setting_crop_voverscan)
      geometry = true;
   if (update_number("stella_ntsc_aspect", &setting_ntsc_aspect))
      geometry = true;
   if (update_number("stella_pal_aspect", &setting_pal_aspect))
      geometry = true;

   if ((text = get_option("stella_palette")) && strcmp(text, setting_palette) != 0)
   {
      sprintf(setting_palette, "%.15s", text);
      if (console)
         apply_palette();
   }

   if (update_choice("stella_stereo", &setting_stereo, modes, 3) && console)
   {
      apply_stereo();
      console_set_sound(console);
   }

   changed = update_choice("stella_phosphor", &setting_phosphor, modes, 5);
   if ((update_number("stella_phosphor_blend", &setting_phosphor_blend) || changed) && console)
      apply_phosphor();

   changed = update_number("stella_paddle_joypad_sensitivity", &paddle_joypad_sensitivity);
   if ((update_number("stella_paddle_analog_sensitivity", &paddle_analog_sensitivity) ||
            changed) && console)
      apply_paddles();
   update_number("stella_paddle_mouse_sensitivity", &paddle_mouse_sensitivity);
   update_number("stella_paddle_analog_deadzone", &paddle_analog_deadzone);
   update_switch_option("stella_paddle_analog_absolute", &paddle_analog_absolute);
   update_switch_option("stella_lightgun_crosshair", &lightgun_crosshair);

   if (console && !reset_pending)
   {
      crop_left = setting_crop_hoverscan ? (picture.filtered ? 32 : 8) : 0;
      crop_top  = setting_crop_voverscan;
      if (geometry)
         update_geometry();
      show_options();
   }
}

/* The names of the buttons that do something, for the frontend */

#define MAX_BUTTONS  64

static struct retro_input_descriptor buttons_told[MAX_BUTTONS + 1];
static unsigned num_buttons;

static void name_input(unsigned pad, unsigned device, unsigned id, const char *name)
{
   struct retro_input_descriptor *button = &buttons_told[num_buttons];

   if (num_buttons == MAX_BUTTONS)
      return;
   button->port        = pad;
   button->device      = device;
   button->index       = 0;
   button->id          = id;
   button->description = name;
   num_buttons++;
}

#define name_button(pad, button, name) \
   name_input(pad, RETRO_DEVICE_JOYPAD, RETRO_DEVICE_ID_JOYPAD_##button, name)
#define name_stick(pad, axis, name) \
   name_input(pad, RETRO_DEVICE_ANALOG, RETRO_DEVICE_ID_ANALOG_##axis, name)

static void name_directions(unsigned pad)
{
   name_button(pad, UP,    "Up");
   name_button(pad, DOWN,  "Down");
   name_button(pad, LEFT,  "Left");
   name_button(pad, RIGHT, "Right");
}

/* Goes through the pads like 'update_side' */
static void name_side(int which, unsigned *pad)
{
   int i;
   controller_t *controller = controller_attached(console->controllers[which], 0);

   if (!controller)
      controller = console->controllers[which];

   switch (controller->type)
   {
      case CONTROLLER_BOOSTER_GRIP:
         name_directions(*pad);
         name_button(*pad, B, "Fire");
         name_button(*pad, A, "Booster");
         name_button(*pad, Y, "Trigger");
         break;

      case CONTROLLER_JOY_2B_PLUS:
         name_button(*pad, Y, "Button 3");
         /* fall through */
      case CONTROLLER_GENESIS:
         name_directions(*pad);
         name_button(*pad, B, "Button B");
         name_button(*pad, A, "Button C");
         break;

      case CONTROLLER_JOYSTICK:
         name_directions(*pad);
         name_button(*pad, B, "Fire");
         break;

      case CONTROLLER_DRIVING:
         name_button(*pad, LEFT,  "Turn Left");
         name_button(*pad, RIGHT, "Turn Right");
         name_button(*pad, B,     "Fire");
         name_stick(*pad, X,      "Wheel");
         break;

      case CONTROLLER_PADDLES:
         for (i = 0; i < 2; i++)
         {
            if (paddles_up(controller))
            {
               name_directions(*pad + i);
               name_stick(*pad + i, Y, "Paddle");
            }
            else
            {
               name_button(*pad + i, LEFT,  "Turn Left");
               name_button(*pad + i, RIGHT, "Turn Right");
            }
            name_button(*pad + i, B, "Fire");
            name_stick(*pad + i, X,  "Paddle");
         }
         (*pad)++;
         break;

      case CONTROLLER_AMIGA_MOUSE:
      case CONTROLLER_ATARI_MOUSE:
      case CONTROLLER_TRAK_BALL:
      case CONTROLLER_MINDLINK:
         if (which == 0 || !has_mouse(console->controllers[0]->type))
         {
            name_directions(*pad);
            name_button(*pad, B, "Fire");
            name_stick(*pad, X,  "Left / Right");
            name_stick(*pad, Y,  "Up / Down");
         }
         break;

      case CONTROLLER_KEYBOARD:
         name_button(*pad, UP,    "Key 2");
         name_button(*pad, DOWN,  "Key 8");
         name_button(*pad, LEFT,  "Key 4");
         name_button(*pad, RIGHT, "Key 6");
         name_button(*pad, B,     "Key 5");
         name_button(*pad, Y,     "Key *");
         name_button(*pad, A,     "Key 0");
         name_button(*pad, X,     "Key #");
         break;

      case CONTROLLER_KID_VID:
         name_button(*pad, UP,    "Choose Tape (with Left / Right)");
         name_button(*pad, RIGHT, "Skip Song");
         break;

      case CONTROLLER_SAVE_KEY:
      case CONTROLLER_ATARIVOX:
         return;

      default:
         break;
   }
   (*pad)++;
}

/* And this like 'update_second' */
static void name_second(int which, unsigned *pad)
{
   controller_t *second = controller_attached(console->controllers[which], 1);

   if (!second || second->type == CONTROLLER_SAVE_KEY || second->type == CONTROLLER_ATARIVOX)
      return;

   if (second->type == CONTROLLER_PADDLES)
   {
      name_button(*pad, B, "Fire");
      (*pad)++;
      name_button(*pad, B, "Fire");
   }
   else if (second->type == CONTROLLER_DRIVING)
   {
      name_button(*pad, LEFT,  "Turn Left");
      name_button(*pad, RIGHT, "Turn Right");
      name_button(*pad, B,     "Fire");
   }
   else if (second->type == CONTROLLER_JOYSTICK)
   {
      name_directions(*pad);
      name_button(*pad, B, "Fire");
   }
   (*pad)++;
}

static void tell_about_buttons(void)
{
   unsigned pad = 0;

   num_buttons = 0;
   name_button(0, SELECT, "Select");
   name_button(0, START,  "Reset");
   name_button(0, L,      "Left Difficulty A");
   name_button(0, L2,     "Left Difficulty B");
   name_button(0, R,      "Right Difficulty A");
   name_button(0, R2,     "Right Difficulty B");
   name_button(0, L3,     "Color");
   name_button(0, R3,     "Black/White");
   name_side(0, &pad);
   name_side(1, &pad);
   name_second(0, &pad);
   name_second(1, &pad);

   buttons_told[num_buttons].description = NULL;
   environ_cb(RETRO_ENVIRONMENT_SET_INPUT_DESCRIPTORS, buttons_told);
}

/* A clean restart, with what has to be known before it */
static bool reset_system(void)
{
   destroy_console();
   update_options();
   if (!create_console())
   {
      destroy_console();
      return false;
   }
   reset_pending = false;
   tell_about_buttons();

   /* Cold-start audio output has to be reproducible */
   memset(dc_block, 0, sizeof(dc_block));
   memset(paddle_axis, 0, sizeof(paddle_axis));

   /* And the rest */
   update_options();
   return true;
}

/* ---------------------------------------------------------------------- */
/* States                                                                 */
/* ---------------------------------------------------------------------- */

/* Follows the state of the machine, with all that carries over from one frame
   to the next on this side. States without it are older, and still load. */
#define CARRIED_STATE 0x4C525331  /* "LRS1" */

static bool save_state(serializer_t *out)
{
   static const uint8_t blank[64] = { 0 };
   size_t room;
   int i;
   tia_t *tia = &console->machine->tia;

   if (!machine_save_state(console->machine, out))
      return false;

   serializer_put_int(out, CARRIED_STATE);
   for (i = 0; i < 2; i++)
   {
      serializer_put_int(out, dc_block[i].x);
      serializer_put_int(out, dc_block[i].y);
   }
   for (i = 0; i < 4; i++)
      serializer_put_int(out, paddle_axis[i]);

   /* Whether the CPU has jammed, the last VSYNC, some details of the cartridge,
      where the controllers have been moved to, when the paddle ports were
      switched, and what the cartridge keeps without power */
   serializer_put_bool(out, cpu_jammed);
   tia_save_vsync(tia, out);
   if (cart->ops->save_carried)
      cart->ops->save_carried(cart, out);
   controller_save_motion(console->controllers[0], out);
   controller_save_motion(console->controllers[1], out);
   tia_save_ports(tia, out);
   serializer_put_bool(out, nvram_lent);
   if (nvram_lent)
      serializer_put_byte_array(out, save_ram, CARTRIDGE_NVRAM_SIZE);

   /* The frontend asks for the size only once in a while, it must not vary */
   for (room = tia_save_room(tia); room > sizeof(blank); room -= sizeof(blank))
      serializer_put_byte_array(out, blank, sizeof(blank));
   serializer_put_byte_array(out, blank, room);

   return serializer_ok(out);
}

static bool load_state(serializer_t *in)
{
   int i;

   if (!machine_load_state(console->machine, in))
      return false;

   cpu_jammed = false;
   memcpy(system_ram, console->machine->riot.ram, sizeof(system_ram));

   /* Reading past the end of an older state answers zero */
   if (serializer_get_int(in) != CARRIED_STATE)
      return true;

   for (i = 0; i < 2; i++)
   {
      dc_block[i].x = (int16_t)serializer_get_int(in);
      dc_block[i].y = (int16_t)serializer_get_int(in);
   }
   for (i = 0; i < 4; i++)
      paddle_axis[i] = (int16_t)serializer_get_int(in);

   /* This grows, and what an older state lacks stays as it is */
   cpu_jammed = serializer_get_bool(in);
   tia_load_vsync(&console->machine->tia, in);
   if (cart->ops->load_carried)
      cart->ops->load_carried(cart, in);
   controller_load_motion(console->controllers[0], in);
   controller_load_motion(console->controllers[1], in);
   tia_load_ports(&console->machine->tia, in);
   if (serializer_get_bool(in) && nvram_lent)
      serializer_get_byte_array(in, save_ram, CARTRIDGE_NVRAM_SIZE);
   return true;
}

size_t retro_serialize_size(void)
{
   serializer_t state;

   if (!console)
      return 0;
   serializer_init_write(&state, NULL, 0);  /* only counts */
   return save_state(&state) ? serializer_position(&state) : 0;
}

bool retro_serialize(void *data, size_t size)
{
   serializer_t state;

   if (!data || !console)
      return false;
   serializer_init_write(&state, (uint8_t*)data, size);  /* fails when it doesn't fit */
   return save_state(&state);
}

bool retro_unserialize(const void *data, size_t size)
{
   serializer_t state;

   if (!data || !console)
      return false;
   serializer_init_read(&state, (const uint8_t*)data, size);
   return load_state(&state);
}

void *retro_get_memory_data(unsigned id)
{
   if (id == RETRO_MEMORY_SYSTEM_RAM)
      return system_ram;
   if (id != RETRO_MEMORY_SAVE_RAM || (!nvram_lent && !eeprom_lent))
      return NULL;
   return nvram_lent ? save_ram : save_ram + CARTRIDGE_NVRAM_SIZE;
}

size_t retro_get_memory_size(unsigned id)
{
   if (id == RETRO_MEMORY_SYSTEM_RAM)
      return sizeof(system_ram);
   if (id != RETRO_MEMORY_SAVE_RAM)
      return 0;
   return (nvram_lent ? CARTRIDGE_NVRAM_SIZE : 0) + (eeprom_lent ? EEPROM_SIZE : 0);
}

/* ---------------------------------------------------------------------- */
/* Frontend                                                               */
/* ---------------------------------------------------------------------- */

unsigned retro_api_version(void)
{
   return RETRO_API_VERSION;
}

unsigned retro_get_region(void)
{
   return is_60hz() ? RETRO_REGION_NTSC : RETRO_REGION_PAL;
}

void retro_set_video_refresh(retro_video_refresh_t cb)           { video_cb = cb; }
void retro_set_audio_sample(retro_audio_sample_t cb)             { }
void retro_set_audio_sample_batch(retro_audio_sample_batch_t cb) { audio_batch_cb = cb; }
void retro_set_input_poll(retro_input_poll_t cb)                 { input_poll_cb = cb; }
void retro_set_input_state(retro_input_state_t cb)               { input_state_cb = cb; }

void retro_get_system_info(struct retro_system_info *info)
{
#ifndef GIT_VERSION
#define GIT_VERSION ""
#endif
   memset(info, 0, sizeof(*info));
   info->library_name     = "Stella 2023";
   info->library_version  = STELLA_VERSION GIT_VERSION;
   info->valid_extensions = ROM_EXTENSIONS;
}

void retro_get_system_av_info(struct retro_system_av_info *info)
{
   memset(info, 0, sizeof(*info));
   info->timing.fps            = is_60hz() ? 60.0 : 50.0;
   info->timing.sample_rate    = get_audio_rate();
   info->geometry.max_width    = PICTURE_MAX_WIDTH;
   info->geometry.max_height   = 312 * 2;   /* with the filter, see get_render_height() */
   if (!console)
      return;

   info->geometry.base_width   = get_render_width();
   info->geometry.base_height  = get_render_height();
   info->geometry.aspect_ratio = get_pixel_aspect() * (float)(160 - (crop_left ? 8 : 0)) * 2 /
      (float)((int)get_video_height() - crop_top * 2);
}

void retro_set_controller_port_device(unsigned port, unsigned device) { }

void retro_set_environment(retro_environment_t cb)
{
   static struct retro_core_options_update_display_callback display_callback = { show_options };
   /* The content is needed again after each restart */
   static const struct retro_system_content_info_override overrides[] = {
      { ROM_EXTENSIONS, false, true },
      { NULL, false, false }
   };

   environ_cb = cb;
   core_options_set(cb);
   memset(option_shown, 1, sizeof(option_shown));
   environ_cb(RETRO_ENVIRONMENT_SET_CORE_OPTIONS_UPDATE_DISPLAY_CALLBACK, &display_callback);
   environ_cb(RETRO_ENVIRONMENT_SET_CONTENT_INFO_OVERRIDE, (void*)overrides);
}

void retro_init(void)
{
   struct retro_log_callback log;
   unsigned level = 4;

   log_cb = environ_cb(RETRO_ENVIRONMENT_GET_LOG_INTERFACE, &log) ? log.log : fallback_log;
   environ_cb(RETRO_ENVIRONMENT_SET_PERFORMANCE_LEVEL, &level);
   libretro_supports_bitmasks = environ_cb(RETRO_ENVIRONMENT_GET_INPUT_BITMASKS, NULL);
}

static void free_rom(void)
{
   cartridge_memory_free(&cart_memory);
   free(rom_copy);
   free(rom_path);
   rom_copy  = NULL;
   rom_path  = NULL;
   rom_image = NULL;
   rom_size  = 0;
}

static bool set_rom(const struct retro_game_info *info)
{
   const struct retro_game_info_ext *ext = NULL;
   const char *path = info->path ? info->path : "";

   destroy_console();
   free_rom();
   if (!(rom_path = (char*)malloc(strlen(path) + 1)))
      return false;
   strcpy(rom_path, path);

   rom_size = info->size;
   if (environ_cb(RETRO_ENVIRONMENT_GET_GAME_INFO_EXT, &ext) && ext &&
         ext->persistent_data && ext->data && ext->size == info->size)
      rom_image = (const uint8_t*)ext->data;
   else
   {
      if (!(rom_copy = (uint8_t*)malloc(rom_size)))
         return false;
      memcpy(rom_copy, info->data, rom_size);
      rom_image = rom_copy;
   }
   /* The start is enough to tell films apart, which can be very long */
   md5_text(rom_image, rom_size < ROM_MAX_SIZE ? rom_size : ROM_MAX_SIZE, rom_md5);
   return true;
}

static void clear_save_ram(void)
{
   memset(save_ram, 0, CARTRIDGE_NVRAM_SIZE);
   memset(save_ram + CARTRIDGE_NVRAM_SIZE, EEPROM_INITIAL_VALUE, EEPROM_SIZE);
}

/* The RAM of the console is where it is, and that of the cartridge behind everything
   that there is, because only a bank of it may have an address */
static void tell_about_memory(void)
{
   enum { CART_RAM_START = 0x100000 };

   size_t size  = 0;
   uint8_t *ram = cart->ops->ram ? cart->ops->ram(cart, &size) : NULL;
   struct retro_memory_descriptor regions[2];
   struct retro_memory_map map;

   memset(regions, 0, sizeof(regions));
   regions[0].flags    = RETRO_MEMDESC_SYSTEM_RAM;
   regions[0].ptr      = system_ram;
   regions[0].start    = 0x80;
   regions[0].select   = ~(size_t)0x7f;
   regions[0].len      = sizeof(system_ram);
   regions[1].flags    = RETRO_MEMDESC_SYSTEM_RAM;
   regions[1].ptr      = ram;
   regions[1].start    = CART_RAM_START;
   regions[1].select   = ~(size_t)(CART_RAM_START - 1);
   regions[1].len      = size;
   map.descriptors     = regions;
   map.num_descriptors = ram && size ? 2 : 1;
   environ_cb(RETRO_ENVIRONMENT_SET_MEMORY_MAPS, &map);
}

bool retro_load_game(const struct retro_game_info *info)
{
   enum retro_pixel_format format = RETRO_PIXEL_FORMAT_XRGB8888;
   const char *right;
   static const struct retro_controller_description controllers[] = {
      { "Automatic", RETRO_DEVICE_JOYPAD },
      { "None", RETRO_DEVICE_NONE },
      { NULL, 0 }
   };
   static const struct retro_controller_info controller_info[] = {
      { controllers, 2 },
      { controllers, 2 },
      { controllers, 2 },
      { controllers, 2 },
      { NULL, 0 }
   };

   if (!info || !info->data || !info->size)
      return false;
   if (info->size > ROM_MAX_SIZE && !rom_is_film((const uint8_t*)info->data, info->size))
      return false;

   environ_cb(RETRO_ENVIRONMENT_SET_CONTROLLER_INFO, (void*)controller_info);

   if (!environ_cb(RETRO_ENVIRONMENT_SET_PIXEL_FORMAT, &format))
   {
      logger_error("XRGB8888 is not supported.");
      return false;
   }

   /* Only read here: the save RAM must not come or go while content is running */
   right           = get_option("stella_right_controller");
   setting_savekey = right && !strcmp(right, "savekey");
   nvram_lent      = false;
   eeprom_lent     = false;
   clear_save_ram();

   if (!set_rom(info) || !reset_system())
   {
      free_rom();
      return false;
   }

   /* Detecting the format has already run the program for a while */
   clear_save_ram();
   tell_about_memory();
   return true;
}

bool retro_load_game_special(unsigned type, const struct retro_game_info *info, size_t count)
{
   return false;
}

void retro_reset(void)
{
   if (!console)
      return;
   cpu_jammed = false;
   system_reset(&console->machine->system, false);

   /* The next frame writes this back, it must not undo the reset */
   memcpy(system_ram, console->machine->riot.ram, sizeof(system_ram));
}

void retro_run(void)
{
   bool updated = false;
   int enabled  = 0;

   if (environ_cb(RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE, &updated) && updated)
      update_options();

   if (reset_pending)
   {
      struct retro_system_av_info av_info;

      if (!reset_system())
      {
         /* The console is gone, there is nothing left to run */
         environ_cb(RETRO_ENVIRONMENT_SHUTDOWN, NULL);
         return;
      }
      retro_get_system_av_info(&av_info);
      environ_cb(RETRO_ENVIRONMENT_SET_SYSTEM_AV_INFO, &av_info);
   }
   if (!console)
      return;

   /* What the frontend wants to see of this frame; it hides those it is going
      to undo */
   if (!environ_cb(RETRO_ENVIRONMENT_GET_AUDIO_VIDEO_ENABLE, &enabled))
      enabled = 1 | 2;

   update_input();
   tia_watch_flicker(&console->machine->tia, (enabled & 1) != 0);
   run_frame();

   if (shown_width != get_render_width() || shown_height != get_render_height())
   {
      shown_width  = get_render_width();
      shown_height = get_render_height();
      update_geometry();
   }

   if (enabled & 1)
      render_video();

   if (audio_frames)
   {
      dc_block_filter(audio_buffer, audio_frames);
      play_tape(console->controllers[1], (enabled & 2) != 0);
      if (enabled & 2)
         audio_batch_cb(audio_buffer, audio_frames);
   }
}

void retro_unload_game(void)
{
   destroy_console();
   cheats_free(&cheats);
   free_rom();
   free(own_pixels);
   own_pixels = NULL;
}

void retro_deinit(void)
{
   retro_unload_game();
}

void retro_cheat_reset(void)
{
   cheats_clear(&cheats);
}

void retro_cheat_set(unsigned index, bool enabled, const char *code)
{
   cheats_set(&cheats, index, enabled ? code : NULL);
}
