/* Regression test for the libretro core.
 *
 * Builds a small 6502 image that latches the power-on timer value, reads one
 * EEPROM byte over I2C into zero page RAM, writes another one back and then
 * runs a plain display loop with a tone, and drives the core through the
 * libretro API with it. Covers save RAM, savestates, audio delivery and
 * repeatability.
 *
 *   Linux:   cc -std=c89 -o core_test core_test.c -ldl
 *            ./core_test ../../src/os/libretro/stella2023_libretro.so
 *   Windows: gcc -std=c89 -o core_test.exe core_test.c
 *            ./core_test.exe ../../src/os/libretro/stella2023_libretro.dll
 */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <dlfcn.h>
#endif
#ifdef __linux__
#include <dirent.h>
#endif

#include "../../libretro-common/include/libretro.h"

#define ROM_SIZE   4096
#define SAVE_SIZE  32768
#define STALE_FILE "savekey_eeprom.dat"
#define SWCHA      0x0280
#define SWACNT     0x0281

typedef struct
{
   void (*set_environment)(retro_environment_t);
   void (*set_video_refresh)(retro_video_refresh_t);
   void (*set_audio_sample)(retro_audio_sample_t);
   void (*set_audio_sample_batch)(retro_audio_sample_batch_t);
   void (*set_input_poll)(retro_input_poll_t);
   void (*set_input_state)(retro_input_state_t);
   void (*init)(void);
   void (*deinit)(void);
   bool (*load_game)(const struct retro_game_info*);
   void (*unload_game)(void);
   void (*run)(void);
   void (*reset)(void);
   void *(*get_memory_data)(unsigned);
   size_t (*get_memory_size)(unsigned);
   size_t (*serialize_size)(void);
   bool (*serialize)(void*, size_t);
   bool (*unserialize)(const void*, size_t);
   void (*get_system_av_info)(struct retro_system_av_info*);
   void (*cheat_reset)(void);
   void (*cheat_set)(unsigned, bool, const char*);
} core_t;

static core_t core;
static unsigned char rom[8 * ROM_SIZE];
static unsigned rom_size = ROM_SIZE;
static unsigned rom_pc;
static const char *rom_name    = "core_test.a26";
static const char *opt_right   = "auto";
static const char *opt_console = "auto";
static bool opt_updated;
static int transfer_frames; /* shown in the middle of each EEPROM transfer */
static unsigned video_frames;
static unsigned long video_sum;
static unsigned long audio_sum;
static unsigned long audio_frames;
static unsigned video_calls;
static int failures;
static const unsigned char *input_signature; /* 9 bytes to plug a controller in */
static int input_frame;                      /* what is pressed depends on it */
static int option_analog;
static int input_override;                   /* left is held, whatever the frame */
static int ahead_override;                   /* ... in the frames that are undone */
static unsigned pressed;                     /* a bit for each button of the first pad */
static unsigned pressed_on[4];                /* the same for each pad */
static unsigned key_down[2];                 /* on the keyboard */
static unsigned trigger_on;                  /* the port of a light gun and 1 */
static unsigned options_version;             /* that the frontend knows */
static char options_text[8192];              /* "key; default|value\n" and so on */
static char hidden[1024];                    /* " key" and so on */
static retro_core_options_update_display_callback_t show_options;
static char buttons[4][512];                 /* "id name," of each pad, an axis is 100 more */
static struct retro_memory_descriptor regions[2];
static unsigned num_regions;
static const char *opt_phosphor;
static const char *opt_filter;
static const char *opt_stereo;
static const char *opt_palette;
static const char *system_directory;
static const struct retro_game_info_ext *lent_content;   /* it stays in memory */
static unsigned long audio_differ;                       /* left from right */
static unsigned video_colors;                            /* all of them together */
static int av_enable = -1;                   /* -1: the frontend doesn't tell */
static unsigned *lent_pixels;                /* memory the core may draw into */
static size_t lent_pitch;
static int lent_used;

static void check(int ok, const char *what)
{
   printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
   if (!ok)
      failures++;
}

/* Frontend side */

static void add_text(const char *text)
{
   if (strlen(options_text) + strlen(text) < sizeof(options_text))
      strcat(options_text, text);
}

static void take_variables(const struct retro_variable *variable)
{
   for (; variable->key; variable++)
   {
      add_text(variable->key);
      add_text(strchr(variable->value, ';'));
      add_text("\n");
   }
}

static void take_buttons(const struct retro_input_descriptor *button)
{
   memset(buttons, 0, sizeof(buttons));
   for (; button->description; button++)
      if (button->port < 4 && strlen(buttons[button->port]) < 400)
         sprintf(buttons[button->port] + strlen(buttons[button->port]), "%u %s,",
               button->id + (button->device == RETRO_DEVICE_ANALOG ? 100 : 0), button->description);
}

static void take_options(const struct retro_core_options_v2 *options)
{
   const struct retro_core_option_v2_definition *option;

   for (option = options->definitions; option->key; option++)
   {
      const struct retro_core_option_value *value;
      const struct retro_core_option_v2_category *category = options->categories;
      int defaults = 0;

      while (category->key && strcmp(category->key, option->category_key))
         category++;
      add_text(option->key);
      add_text("; ");
      add_text(option->default_value);
      for (value = option->values; value->value; value++)
         if (!strcmp(value->value, option->default_value))
            defaults++;
         else
         {
            add_text("|");
            add_text(value->value);
         }
      add_text("\n");
      check(category->key && option->desc && option->info && defaults == 1, option->key);
   }
}

static void RETRO_CALLCONV core_log(enum retro_log_level level,
      const char *fmt, ...)
{
   (void)level;
   (void)fmt;
}

static bool RETRO_CALLCONV environment(unsigned cmd, void *data)
{
   switch (cmd)
   {
      case RETRO_ENVIRONMENT_GET_LOG_INTERFACE:
         ((struct retro_log_callback*)data)->log = core_log;
         return true;
      case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT:
         return true;
      case RETRO_ENVIRONMENT_GET_CORE_OPTIONS_VERSION:
         *(unsigned*)data = options_version;
         return options_version != 0;
      case RETRO_ENVIRONMENT_SET_VARIABLES:
         take_variables((const struct retro_variable*)data);
         return true;
      case RETRO_ENVIRONMENT_SET_CORE_OPTIONS_UPDATE_DISPLAY_CALLBACK:
         show_options = ((const struct retro_core_options_update_display_callback*)data)->callback;
         return true;
      case RETRO_ENVIRONMENT_SET_CORE_OPTIONS_DISPLAY:
         {
            const struct retro_core_option_display *display =
               (const struct retro_core_option_display*)data;

            if (!display->visible && strlen(hidden) + strlen(display->key) + 2 < sizeof(hidden))
               strcat(strcat(hidden, " "), display->key + strlen("stella_"));
            return true;
         }
      case RETRO_ENVIRONMENT_SET_MEMORY_MAPS:
         {
            const struct retro_memory_map *map = (const struct retro_memory_map*)data;

            num_regions = map->num_descriptors;
            memcpy(regions, map->descriptors, num_regions * sizeof(regions[0]));
            return true;
         }
      case RETRO_ENVIRONMENT_SET_INPUT_DESCRIPTORS:
         take_buttons((const struct retro_input_descriptor*)data);
         return true;
      case RETRO_ENVIRONMENT_SET_CORE_OPTIONS_V2:
         take_options((const struct retro_core_options_v2*)data);
         return true;
      case RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE:
         *(bool*)data = opt_updated;
         opt_updated  = false;
         return true;
      case RETRO_ENVIRONMENT_GET_VARIABLE:
         {
            struct retro_variable *var = (struct retro_variable*)data;
            var->value = NULL;
            if (!strcmp(var->key, "stella_right_controller"))
               var->value = opt_right;
            else if (!strcmp(var->key, "stella_console"))
               var->value = opt_console;
            else if (!strcmp(var->key, "stella_phosphor"))
               var->value = opt_phosphor;
            else if (!strcmp(var->key, "stella_filter"))
               var->value = opt_filter;
            else if (!strcmp(var->key, "stella_stereo"))
               var->value = opt_stereo;
            else if (!strcmp(var->key, "stella_palette"))
               var->value = opt_palette;
            return var->value != NULL;
         }
      case RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY:
         *(const char**)data = system_directory;
         return system_directory != NULL;
      case RETRO_ENVIRONMENT_GET_GAME_INFO_EXT:
         *(const struct retro_game_info_ext**)data = lent_content;
         return lent_content != NULL;
      case RETRO_ENVIRONMENT_GET_AUDIO_VIDEO_ENABLE:
         if (av_enable < 0)
            return false;
         *(int*)data = av_enable;
         return true;
      case RETRO_ENVIRONMENT_GET_CURRENT_SOFTWARE_FRAMEBUFFER:
         {
            struct retro_framebuffer *fb = (struct retro_framebuffer*)data;
            if (!lent_pixels || fb->width * 4 > lent_pitch || fb->height > 320)
               return false;
            fb->data         = lent_pixels;
            fb->pitch        = lent_pitch;
            fb->format       = RETRO_PIXEL_FORMAT_XRGB8888;
            fb->memory_flags = 0;
            return true;
         }
      default:
         break;
   }
   return false;
}

static void RETRO_CALLCONV video(const void *data, unsigned width,
      unsigned height, size_t pitch)
{
   /* Touch the whole frame, so that a sanitizer build sees a stale one */
   const unsigned char *row = (const unsigned char*)data;
   unsigned x;

   video_calls++;
   if (!row)
      return;
   if (lent_pixels && data == lent_pixels && pitch == lent_pitch)
      lent_used++;
   while (height--)
   {
      for (x = 0; x < width; x++)
         video_colors |= ((const unsigned*)(const void*)row)[x];
      for (x = 0; x < width * 4; x++)
         video_sum = (video_sum * 31 + row[x]) & 0xffffffffUL;
      row += pitch;
   }
   video_frames++;
}

static void RETRO_CALLCONV audio(int16_t left, int16_t right)
{
   (void)left;
   (void)right;
}

static size_t RETRO_CALLCONV audio_batch(const int16_t *data, size_t frames)
{
   size_t i;
   for (i = 0; i < frames * 2; i++)
      audio_sum = (audio_sum * 31 + (unsigned short)data[i]) & 0xffffffffUL;
   for (i = 0; i < frames; i++)
      audio_differ += data[i * 2] != data[i * 2 + 1];
   audio_frames += (unsigned long)frames;
   return frames;
}

static void RETRO_CALLCONV input_poll(void) { }

/* Left for a while, then right; a mouse and a stick that do the same */
static int16_t RETRO_CALLCONV input_state(unsigned port, unsigned device,
      unsigned index, unsigned id)
{
   int left = (input_frame / 8) & 1;

   (void)index;
   if (device == RETRO_DEVICE_KEYBOARD)
      return id && (id == key_down[0] || id == key_down[1]);
   if (device == RETRO_DEVICE_LIGHTGUN)
      return id == RETRO_DEVICE_ID_LIGHTGUN_TRIGGER && port + 1 == trigger_on;
   if (port < 4 && pressed_on[port] && device == RETRO_DEVICE_JOYPAD && id < 16)
      return (pressed_on[port] >> id) & 1;
   if (pressed && !port && device == RETRO_DEVICE_JOYPAD && id < 16)
      return (pressed >> id) & 1;
   if (!input_signature || port)
      return 0;
   if (input_override)
      return device == RETRO_DEVICE_JOYPAD && id == RETRO_DEVICE_ID_JOYPAD_LEFT;
   if (device == RETRO_DEVICE_JOYPAD && !option_analog)
      return (id == RETRO_DEVICE_ID_JOYPAD_LEFT && left)
         ||  (id == RETRO_DEVICE_ID_JOYPAD_RIGHT && !left && (input_frame & 32));
   if (device == RETRO_DEVICE_MOUSE && id <= RETRO_DEVICE_ID_MOUSE_Y && !option_analog)
      return left ? -3 : 5;
   if (device == RETRO_DEVICE_ANALOG && id == RETRO_DEVICE_ID_ANALOG_X && option_analog)
      return left ? -0x5000 : 0x7000;
   return 0;
}

/* 6502 image */

static void op1(unsigned op)
{
   rom[rom_pc++] = (unsigned char)op;
}

static void op2(unsigned op, unsigned arg)
{
   op1(op);
   op1(arg);
}

static void op3(unsigned op, unsigned addr)
{
   op1(op);
   op1(addr & 0xff);
   op1(addr >> 8);
}

/* Opcode with a backward branch target */
static void branch(unsigned op, unsigned target)
{
   op1(op);
   op1((target - (rom_pc + 1)) & 0xff);
}

static void i2c_pins(unsigned value)
{
   op2(0xa9, value);                       /* lda #value */
   op3(0x8d, SWCHA);                       /* sta SWCHA  */
}

static void i2c_send(unsigned send, unsigned value)
{
   op2(0xa9, value);
   op3(0x20, 0xf000 + send);
}

/* Show frames while the EEPROM waits; A and X are lost */
static void transfer_wait(void)
{
   unsigned loop;

   if (!transfer_frames)
      return;
   op2(0xa0, transfer_frames);             /* ldy #count */
   loop = rom_pc;
   op2(0xa9, 0x02);
   op2(0x85, 0x00);                        /* VSYNC on   */
   op2(0x85, 0x02);
   op2(0x85, 0x02);
   op2(0x85, 0x02);
   op2(0xa9, 0x00);
   op2(0x85, 0x00);                        /* VSYNC off  */
   op2(0xa2, 0x00);
   op2(0x85, 0x02);                        /* 256 lines  */
   op1(0xca);
   branch(0xd0, rom_pc - 3);
   op2(0x85, 0x02);
   op2(0x85, 0x02);
   op2(0x85, 0x02);
   op1(0x88);                              /* dey        */
   branch(0xd0, loop);
}

static void build_rom(unsigned addr, unsigned value, int with_signature,
      int extra_lines)
{
   /* i2c.inc start condition that the controller autodetection looks for */
   static const unsigned char signature[9] = {
      0xa9, 0x08, 0x8d, 0x80, 0x02, 0xa9, 0x0c, 0x8d, 0x81
   };
   unsigned bit, send, start, stop, loop, entry;

   memset(rom, 0xea, sizeof(rom));
   rom_pc = 0;

   /* Clock out the carry flag */
   bit = rom_pc;
   op2(0xa9, 0x00);                        /* lda #0     */
   op2(0x90, 0x02);                        /* bcc +2     */
   op2(0xa9, 0x04);                        /* lda #SDA   */
   op3(0x8d, SWCHA);
   op2(0x09, 0x08);                        /* ora #SCL   */
   op3(0x8d, SWCHA);
   op2(0x29, 0x04);                        /* and #SDA   */
   op3(0x8d, SWCHA);
   op1(0x60);                              /* rts        */

   /* Send A and clock the acknowledge */
   send = rom_pc;
   op2(0x85, 0x82);                        /* sta $82    */
   op2(0xa2, 0x08);                        /* ldx #8     */
   loop = rom_pc;
   op2(0x06, 0x82);                        /* asl $82    */
   op3(0x20, 0xf000 + bit);
   op1(0xca);                              /* dex        */
   branch(0xd0, loop);                     /* bne        */
   op1(0x38);                              /* sec        */
   op3(0x20, 0xf000 + bit);
   op1(0x60);

   start = rom_pc;
   i2c_pins(0x04);
   i2c_pins(0x0c);
   i2c_pins(0x08);
   i2c_pins(0x00);
   op1(0x60);

   stop = rom_pc;
   i2c_pins(0x00);
   i2c_pins(0x08);
   i2c_pins(0x0c);
   op1(0x60);

   entry = rom_pc;
   op1(0x78);                              /* sei        */
   op1(0xd8);                              /* cld        */
   op2(0xa2, 0xff);
   op1(0x9a);                              /* txs        */
   op3(0xad, 0x0284);                      /* lda INTIM  */
   op2(0x85, 0x85);
   op2(0xa9, 0x0c);
   op3(0x8d, SWACNT);

   /* Random read of the byte at addr into $80 */
   op3(0x20, 0xf000 + start);
   i2c_send(send, 0xa0);
   i2c_send(send, addr >> 8);
   i2c_send(send, addr & 0xff);
   op3(0x20, 0xf000 + start);
   i2c_send(send, 0xa1);
   transfer_wait();
   op2(0xa2, 0x08);
   loop = rom_pc;
   i2c_pins(0x04);
   i2c_pins(0x0c);
   op3(0xad, SWCHA);                       /* lda SWCHA  */
   op1(0x4a);
   op1(0x4a);
   op1(0x4a);                              /* SDA to C   */
   op2(0x26, 0x80);                        /* rol $80    */
   i2c_pins(0x04);
   op1(0xca);
   branch(0xd0, loop);
   op1(0x38);
   op3(0x20, 0xf000 + bit);                /* no ack     */
   op3(0x20, 0xf000 + stop);

   /* Write value to addr */
   op3(0x20, 0xf000 + start);
   i2c_send(send, 0xa0);
   i2c_send(send, addr >> 8);
   i2c_send(send, addr & 0xff);
   transfer_wait();
   i2c_send(send, value);
   op3(0x20, 0xf000 + stop);

   op2(0xa9, 0x08);
   op2(0x85, 0x19);                        /* AUDV0      */
   op2(0xa9, 0x04);
   op2(0x85, 0x15);                        /* AUDC0      */

   if (input_signature)
   {
      /* Count the lines until INPT0 is charged in $81, add up SWCHA in $83 */
      loop = rom_pc;
      op2(0xa9, 0x82);
      op2(0x85, 0x01);                     /* VBLANK, dump paddles */
      op2(0x85, 0x00);                     /* VSYNC on   */
      op2(0x85, 0x02);
      op2(0x85, 0x02);
      op2(0x85, 0x02);
      op2(0xa9, 0x00);
      op2(0x85, 0x00);                     /* VSYNC off  */
      op2(0x85, 0x81);
      op2(0x85, 0x01);
      op2(0xa2, 0x00);
      bit = rom_pc;
      op2(0x85, 0x02);
      op2(0xa5, 0x08);                     /* lda INPT0  */
      op2(0x30, 0x02);                     /* bmi +2     */
      op2(0xe6, 0x81);                     /* inc $81    */
      op3(0xad, SWCHA);
      op1(0x18);
      op2(0x65, 0x83);
      op2(0x85, 0x83);
      op2(0x85, 0x15);                     /* AUDC0      */
      op1(0xca);
      branch(0xd0, bit);
      op2(0x85, 0x02);
      op2(0x85, 0x02);
      op2(0x85, 0x02);
      op2(0xa5, 0x81);
      op2(0x85, 0x09);                     /* COLUBK     */
      op3(0x4c, 0xf000 + loop);
      memcpy(rom + 0x900, input_signature, 9);
   }

   /* Frames of 262 lines and extra_lines more */
   loop = rom_pc;
   op2(0xa9, 0x02);
   op2(0x85, 0x00);                        /* VSYNC on   */
   op2(0x85, 0x02);
   op2(0x85, 0x02);
   op2(0x85, 0x02);                        /* 3x WSYNC   */
   op2(0xa9, 0x00);
   op2(0x85, 0x00);                        /* VSYNC off  */
   op2(0x85, 0x01);
   op2(0xa2, 0x00);                        /* 256 lines  */
   op2(0x85, 0x02);
   op1(0xca);
   branch(0xd0, rom_pc - 3);
   op2(0x85, 0x02);
   op2(0x85, 0x02);
   op2(0x85, 0x02);
   while (extra_lines--)
      op2(0x85, 0x02);
   op2(0xa5, 0x85);
   op2(0x85, 0x09);                        /* COLUBK     */
   op3(0x4c, 0xf000 + loop);

   if (with_signature)
      memcpy(rom + 0x800, signature, sizeof(signature));

   rom[0xffc] = (unsigned char)(entry & 0xff);
   rom[0xffd] = (unsigned char)(0xf0 | (entry >> 8));
}

static unsigned char *load(void)
{
   struct retro_game_info info;

   memset(&info, 0, sizeof(info));
   info.path = rom_name;
   info.data = rom;
   info.size = rom_size;
   if (!core.load_game(&info))
   {
      check(0, "content loads");
      return NULL;
   }
   return (unsigned char*)core.get_memory_data(RETRO_MEMORY_SAVE_RAM);
}

static void run_frames(int count)
{
   while (count--)
      core.run();
}

static unsigned ram0(void)
{
   return *(unsigned char*)core.get_memory_data(RETRO_MEMORY_SYSTEM_RAM);
}

static int is_blank(const unsigned char *save)
{
   int i;
   for (i = 0; i < SAVE_SIZE; i++)
      if (save[i] != 0xff)
         return 0;
   return 1;
}

static int write_stale_file(void)
{
   int i;
   FILE *file = fopen(STALE_FILE, "wb");
   if (!file)
      return 0;
   for (i = 0; i < SAVE_SIZE; i++)
      fputc(0x77, file);
   fclose(file);
   return 1;
}

/* Counts the threads of this process, 1 where that is unknown */
static int thread_count(void)
{
   int count = 1;
#ifdef __linux__
   DIR *dir = opendir("/proc/self/task");
   if (dir)
   {
      struct dirent *entry;
      count = 0;
      while ((entry = readdir(dir)))
         if (entry->d_name[0] != '.')
            count++;
      closedir(dir);
   }
#endif
   return count;
}

static void run_playback_tests(void)
{
   unsigned long frames, video, sound;
   int threads = thread_count();
   int uneven  = 0;
   int i;

   opt_right = "auto";
   build_rom(0x0123, 0x5a, 0, 0);
   load();
   check(thread_count() == threads, "content runs on the calling thread");
   audio_frames = video_sum = audio_sum = 0;
   run_frames(300);
   frames = audio_frames;
   video  = video_sum;
   sound  = audio_sum;
   core.unload_game();

   load();
   audio_frames = video_sum = audio_sum = 0;
   run_frames(300);
   check(video == video_sum && sound == audio_sum && frames == audio_frames,
         "the same content plays out the same way again");
   core.unload_game();

   /* Two samples a line, and none are left for the next frame */
   build_rom(0x0123, 0x5a, 0, 6);
   load();
   run_frames(10);
   for (i = 0; i < 300; i++)
   {
      audio_frames = 0;
      core.run();
      uneven += audio_frames != 268 * 2;
   }
   check(!uneven, "longer frames come with all of their audio");
   core.unload_game();
}

static void run_tests(void)
{
   FILE *file;
   unsigned char *save;

   build_rom(0x0123, 0x5a, 0, 0);
   save = load();
   check(!save && !core.get_memory_size(RETRO_MEMORY_SAVE_RAM),
         "no save RAM without a SaveKey");
   opt_right   = "savekey";
   opt_console = "pal";
   opt_updated = true;
   run_frames(5);
   check(!core.get_memory_size(RETRO_MEMORY_SAVE_RAM),
         "save RAM does not appear while content is running");
   core.unload_game();

   opt_console = "auto";
   save = load();
   if (!save)
   {
      check(0, "option plugs in a SaveKey");
      return;
   }
   check(core.get_memory_size(RETRO_MEMORY_SAVE_RAM) == SAVE_SIZE,
         "option plugs in a SaveKey");
   check(is_blank(save), "EEPROM starts blank");
   save[0x0123] = 0x3c;
   run_frames(5);
   check(ram0() == 0x3c, "program reads the restored save RAM");
   check(save[0x0123] == 0x5a, "program writes reach the save RAM");
   check(video_frames > 0, "frames are presented");

   opt_console = "pal";
   opt_updated = true;
   run_frames(5);
   check(core.get_memory_data(RETRO_MEMORY_SAVE_RAM) == save,
         "save RAM address survives a console rebuild");
   check(ram0() == 0x5a, "EEPROM contents survive a console rebuild");
   opt_console = "auto";
   core.unload_game();

   file = fopen(STALE_FILE, "rb");
   check(!file, "no EEPROM file in the working directory");
   if (file)
      fclose(file);

   if (write_stale_file())
   {
      save = load();
      check(save && is_blank(save), "EEPROM file on disk is not picked up");
      core.unload_game();
      remove(STALE_FILE);
   }

   opt_right = "auto";
   build_rom(0x0123, 0x5a, 1, 0);
   save = load();
   check(save && is_blank(save), "autodetected SaveKey has save RAM");
   core.unload_game();

   /* Address bit 15 is a don't care on the 24LC256 */
   opt_right = "savekey";
   build_rom(0xffc0, 0xa5, 0, 0);
   save = load();
   if (save)
   {
      save[0x7fc0] = 0x42;
      run_frames(5);
      check(ram0() == 0x42 && save[0x7fc0] == 0xa5,
            "addresses past 32 KB wrap");
   }
   core.unload_game();
}

#define STATES 12

static void run_state_tests(void)
{
   unsigned char *states[STATES];
   unsigned char *save;
   size_t size, i;
   int ok = 1, k;

   opt_right       = "savekey";
   transfer_frames = 4;
   build_rom(0x0123, 0x5a, 0, 0);
   save = load();
   if (!save)
   {
      check(0, "SaveKey for the savestate tests");
      return;
   }
   save[0x0123] = 0x3c;
   size = core.serialize_size();
   for (k = 0; k < STATES; k++)
   {
      states[k] = (unsigned char*)malloc(size);
      ok = ok && core.serialize_size() == size && core.serialize(states[k], size);
      core.run();
   }
   check(ok, "states of one size are saved");
   run_frames(20);
   check(ram0() == 0x3c && save[0x0123] == 0x5a, "transfers spread over frames");

   for (k = 0; k < STATES; k++)
   {
      save[0x0123] = 0x77;
      ok = ok && core.unserialize(states[k], size);
      run_frames(20);
      ok = ok && ram0() == 0x3c && save[0x0123] == 0x5a;
   }
   check(ok, "transfers go on from any state");

   check(!core.serialize(states[0], size - 1), "too little room is refused");
   ok = 1;
   for (i = 0; i < size; i += i < 2048 ? 1 : 997)
   {
      unsigned char *part = (unsigned char*)malloc(i ? i : 1);
      memcpy(part, states[1], i);
      if (core.unserialize(part, i))
         ok = 0;
      free(part);
   }
   check(ok, "incomplete states are refused");
   check(core.unserialize(states[1], size), "and a complete one still loads");

   for (k = 0; k < STATES; k++)
      free(states[k]);
   core.unload_game();
   transfer_frames = 0;
}

/* What a frame shows, plays and leaves in RAM */
struct output
{
   unsigned long video, sound, frames, ram;
};

static struct output run_output(void)
{
   struct output o;
   const unsigned char *ram;
   int i;

   video_frames = 0;
   audio_frames = video_sum = audio_sum = 0;
   core.run();
   input_frame++;
   ram      = (const unsigned char*)core.get_memory_data(RETRO_MEMORY_SYSTEM_RAM);
   o.video  = video_sum;
   o.sound  = audio_sum;
   o.frames = audio_frames;
   for (o.ram = 0, i = 0; i < 128; i++)
      o.ram = o.ram * 31 + ram[i];
   return o;
}

/* Run-ahead: each frame is followed by one that is undone */
static void run_ahead_test(const unsigned char *signature, int analog,
      int extra_lines, int hidden, const char *what)
{
   enum { COUNT = 200 };
   static struct output plain[COUNT];
   unsigned char *state;
   char msg[96];
   size_t size;
   int bad_picture = 0, bad_sound = 0, bad_ram = 0, moved = 0, uneven = 0;
   int shown = 0;
   int i;

   input_signature = signature;
   option_analog   = analog;
   opt_right       = "auto";
   opt_phosphor    = hidden ? "on" : "off";
   build_rom(0x0123, 0x5a, 0, extra_lines);

   load();
   input_frame = 0;
   for (i = 0; i < COUNT; i++)
   {
      plain[i] = run_output();
      if (i > 10 && plain[i].ram != plain[i - 1].ram)
         moved++;
      if (i > 10 && plain[i].frames != (unsigned long)(262 + extra_lines) * 2)
         uneven++;
   }
   core.unload_game();

   load();
   input_frame = 0;
   size  = core.serialize_size();
   state = (unsigned char*)malloc(size);
   for (i = 0; i < COUNT; i++)
   {
      struct output o = run_output();
      bad_picture += o.video != plain[i].video;
      bad_sound   += o.sound != plain[i].sound || o.frames != plain[i].frames;
      bad_ram     += o.ram   != plain[i].ram;
      core.serialize(state, size);
      video_calls = 0;
      av_enable      = hidden ? 0 : -1;
      input_override = ahead_override;
      core.run();
      input_override = 0;
      av_enable      = -1;
      shown      += video_calls;
      core.unserialize(state, size);
   }
   core.unload_game();
   free(state);
   input_signature = NULL;
   opt_phosphor    = "off";

   if (hidden)
      check(!shown, "frames the frontend hides are not drawn");
   sprintf(msg, "%s: inputs reach the program", what);
   check(moved > 20, msg);
   sprintf(msg, "%s: each frame has its own sound (%d off)", what, uneven);
   check(!uneven, msg);
   sprintf(msg, "%s: undone frames leave no trace (picture %d, sound %d, RAM %d)",
         what, bad_picture, bad_sound, bad_ram);
   check(!bad_picture && !bad_sound && !bad_ram, msg);
}

/* A program that clears $80 and goes on with the loop at $f000, in each bank */
static void finish_program(void)
{
   unsigned bank;
   for (bank = 0; bank < rom_size; bank += ROM_SIZE)
   {
      rom_pc = bank + 0xf00;
      op2(0xa9, 0x00);
      op2(0x85, 0x80);
      op3(0x4c, 0xf000);
      rom[bank + 0xffc] = 0x00;
      rom[bank + 0xffd] = 0xff;
   }
}

/* One frame that shows $80 as its color, then falls through */
static void op_frame(void)
{
   unsigned loop;

   op2(0xa9, 0x02);
   op2(0x85, 0x00);                        /* VSYNC on   */
   op2(0x85, 0x02);
   op2(0x85, 0x02);
   op2(0x85, 0x02);
   op2(0xa9, 0x00);
   op2(0x85, 0x00);                        /* VSYNC off  */
   op2(0x85, 0x01);
   op2(0xa2, 0x00);
   loop = rom_pc;
   op2(0x85, 0x02);
   op1(0xca);
   branch(0xd0, loop);
   op2(0x85, 0x02);
   op2(0x85, 0x02);
   op2(0x85, 0x02);
}

static void run_program_state_tests(void)
{
   static struct output o[60];
   static unsigned char state[65536];
   unsigned char ram[128];
   size_t size;
   unsigned skip;
   int i, k, bad;

   /* HMOVE takes a while to have an effect, so writes to it are pending most
    * of the time; without a VSYNC frames end anywhere */
   memset(rom, 0xea, sizeof(rom));
   rom_pc = 0;
   for (i = 0; i < 20; i++)
      op2(0x85, 0x2a);
   op2(0xe6, 0x80);
   op3(0x4c, 0xf000);
   finish_program();
   load();
   size = core.serialize_size();
   for (i = 0, bad = 0; i < 100; i++)
   {
      core.run();
      bad += core.serialize_size() != size || !core.serialize(state, size)
         || !core.unserialize(state, size);
   }
   sprintf((char*)state, "states have one size while writes are pending (%d of 100 differ)", bad);
   check(!bad, (char*)state);
   core.unload_game();

   /* Shows some frames, then selects the second bank, which locks the banks */
   rom_size = 4 * ROM_SIZE;
   memset(rom, 0xea, sizeof(rom));
   for (k = 0; k < 4; k++)
   {
      rom_pc = k * ROM_SIZE;
      op2(0xa9, k ? 0x46 : 0x9a);
      op2(0x85, 0x09);                     /* COLUBK     */
      op_frame();
      op2(0xe6, 0x80);
      op2(0xa5, 0x80);
      op2(0xc9, 0x1e);
      skip = rom_pc;
      op2(0x90, 0x00);                     /* bcc loop   */
      op3(0xad, 0x0881);
      rom[skip + 1] = (unsigned char)(rom_pc - (skip + 2));
      op3(0x4c, 0xf000);
      memcpy(rom + k * ROM_SIZE + 0x800, "MDMC", 4);
   }
   finish_program();
   load();
   size = core.serialize_size();
   for (i = 0; i < 60; i++)
   {
      if (i == 20)
         core.serialize(state, size);
      o[i] = run_output();
   }
   check(o[59].video != o[20].video, "the program changes banks");
   core.unserialize(state, size);
   for (i = 20, bad = 0; i < 60; i++)
      bad += run_output().video != o[i].video;
   check(!bad, "a state brings back the bank it was saved with");
   memcpy(ram, core.get_memory_data(RETRO_MEMORY_SYSTEM_RAM), sizeof(ram));
   core.reset();
   check(memcmp(ram, core.get_memory_data(RETRO_MEMORY_SYSTEM_RAM), sizeof(ram)) != 0,
         "a reset is not undone by the RAM of before");
   run_frames(5);
   check(run_output().video == o[20].video, "a reset goes back to the first bank");
   core.unload_game();
   rom_size = ROM_SIZE;

   /* Ends VSYNC with the stack, and the line within the same instruction */
   for (k = 28, bad = 0; k < 38; k++)
   {
      unsigned loop;

      memset(rom, 0xea, sizeof(rom));
      rom_pc = 0;
      op2(0xa9, 0x02);
      op2(0x85, 0x00);                     /* VSYNC on   */
      op2(0x85, 0x02);
      op2(0x85, 0x02);
      op3(0x4c, 0xf07e - k - 5);
      rom_pc = 0x7e - k - 5;
      op2(0x85, 0x02);
      op2(0xa2, 0x01);
      op1(0x9a);                           /* txs        */
      rom_pc = 0x7e;                       /* k nops     */
      op3(0x20, 0xf081);                   /* jsr, writes $80 to VSYNC */
      op2(0xa9, 0x00);
      op2(0x85, 0x00);
      op2(0x85, 0x01);
      op2(0xa2, 0x00);
      loop = rom_pc;
      op2(0x85, 0x02);
      op1(0xca);
      branch(0xd0, loop);
      op3(0x4c, 0xf000);
      finish_program();
      load();
      run_frames(10);
      for (i = 0; i < 10; i++)
         bad += run_output().frames > 700;
      core.unload_game();
   }
   check(!bad, "one frame is run at a time, however it ends");

   /* Shows some frames, then runs into an instruction that stops the CPU */
   memset(rom, 0xea, sizeof(rom));
   rom_pc = 0;
   op2(0xa9, 0x9a);
   op2(0x85, 0x09);
   op_frame();
   op2(0xe6, 0x80);
   op2(0xa5, 0x80);
   op2(0xc9, 0x14);
   op2(0x90, 0x02);
   op1(0x02);
   op1(0x02);
   op3(0x4c, 0xf000);
   finish_program();
   load();
   size = core.serialize_size();
   run_frames(40);
   video_calls = 0;
   for (i = 0, bad = 0; i < 40; i++)
   {
      if (i == 20)
         core.serialize(state, size);
      o[i] = run_output();
      bad += o[i].frames < 500;
   }
   check(video_calls == 40 && !bad, "frames and sound go on when the CPU stops");
   core.unserialize(state, size);
   for (i = 20, bad = 0; i < 40; i++)
      bad += run_output().video != o[i].video;
   check(!bad && ram0() == 0x14, "a stopped CPU stays that way with states");
   core.unload_game();
}

static void run_ahead_tests(void)
{
   static const unsigned char paddles[9]  = { 0xa5, 0x08, 0x10 };
   static const unsigned char trakball[9] = {
      0x24, 0x0c, 0x10, 0x00, 0x07, 0x87, 0x07, 0x88, 0x01
   };

   run_ahead_test(paddles,  0, 0, 0, "paddle buttons");
   run_ahead_test(paddles,  1, 0, 0, "paddle stick");
   run_ahead_test(trakball, 0, 0, 0, "trakball");
   run_ahead_test(paddles,  1, 0, 1, "phosphor");

   /* The frontend runs ahead with the input of the moment, which may be gone
    * when the frame is run for real */
   ahead_override = 1;
   run_ahead_test(paddles,  0, 0, 0, "paddle moved in undone frames only");
   ahead_override = 0;
}

static void run_video_tests(void)
{
   static const char *const filters[2] = { "disabled", "composite" };
   static unsigned pixels[600 * 320];
   static struct output plain[40];
   static const unsigned char paddles[9] = { 0xa5, 0x08, 0x10 };
   int i, k, differ;

   option_analog = 1;
   for (k = 0; k < 4; k++)
   {
      char msg[96];

      input_signature = paddles;
      opt_filter      = filters[k & 1];
      opt_phosphor    = (k & 2) ? "on" : "off";
      build_rom(0x0123, 0x5a, 0, 0);
      load();
      input_frame = 0;
      for (i = 0; i < 40; i++)
         plain[i] = run_output();
      core.unload_game();

      lent_pixels = pixels;
      lent_pitch  = 600 * sizeof(pixels[0]);
      lent_used   = 0;
      differ      = 0;
      load();
      input_frame = 0;
      for (i = 0; i < 40; i++)
      {
         /* Other memory each time, with nothing useful in it */
         memset(pixels, 0xa5 + i, sizeof(pixels));
         differ += run_output().video != plain[i].video;
      }
      core.unload_game();
      lent_pixels = NULL;
      sprintf(msg, "%s, phosphor %s: drawn into memory of the frontend (%d of 40, %d differ)",
            opt_filter, opt_phosphor, lent_used, differ);
      check(lent_used == 40 && !differ, msg);
   }
   opt_filter      = NULL;
   opt_phosphor    = NULL;
   input_signature = NULL;

   load();
   video_calls = 0;
   for (i = 0; i < 30; i++)
   {
      if (i == 10 || i == 20)
      {
         opt_console = i == 10 ? "pal" : "auto";
         opt_updated = true;
      }
      core.run();
   }
   sprintf((char*)pixels, "a frame is shown each time, also when the console changes (%u of 30)",
         video_calls);
   check(video_calls == 30, (char*)pixels);
   opt_console = "auto";
   core.unload_game();
}

static void run_option_tests(void)
{
   static unsigned char content[ROM_SIZE];
   static struct retro_game_info_ext ext;
   struct retro_game_info info;
   FILE *file;
   unsigned loop;
   int i;

   /* A voice of its own on one side, and all colors */
   rom_size = ROM_SIZE;
   rom_pc   = 0;
   op2(0xa9, 0x04);
   op2(0x85, 0x15);                        /* AUDC0 */
   op2(0x85, 0x17);                        /* AUDF0 */
   op2(0xa9, 0x0f);
   op2(0x85, 0x19);                        /* AUDV0 */
   loop = rom_pc;
   op_frame();
   op2(0xe6, 0x80);
   op2(0xa5, 0x80);
   op2(0x85, 0x09);                        /* COLUBK */
   op3(0x4c, 0xf000 + loop);
   rom[0xffc] = 0x00;
   rom[0xffd] = 0xf0;

   for (i = 0; i < 3; i++)
   {
      static const char *const modes[3] = { "auto", "off", "on" };

      opt_stereo = modes[i];
      load();
      audio_differ = 0;
      run_frames(20);
      check((audio_differ != 0) == (i == 2), i == 2 ? "stereo" : "mono");
      core.unload_game();
   }
   opt_stereo = NULL;

   /* The colors of a file */
   system_directory = ".";
   opt_palette      = "user";
   if ((file = fopen("stella.pal", "wb")))
   {
      for (i = 0; i < 792; i++)
         fputc(i % 3 == 1 ? 0xf0 : 0, file);
      fclose(file);
   }
   load();
   video_colors = 0;
   run_frames(20);
   check(video_colors && !(video_colors & 0xff00ff), "a palette of the user");
   core.unload_game();
   remove("stella.pal");
   load();
   video_colors = 0;
   run_frames(200);
   check((video_colors & 0xff00ff) != 0, "the standard palette without it");
   core.unload_game();
   opt_palette      = NULL;
   system_directory = NULL;

   /* Without a name, and lent by the frontend; a restart needs it again */
   memcpy(content, rom, ROM_SIZE);
   memset(&info, 0, sizeof(info));
   info.data = content;
   info.size = ROM_SIZE;
   check(core.load_game(&info), "content without a name");
   run_frames(5);
   core.unload_game();

   ext.data            = rom;
   ext.size            = ROM_SIZE;
   ext.persistent_data = true;
   lent_content        = &ext;
   check(core.load_game(&info), "lent content");
   memset(content, 0, ROM_SIZE);
   opt_console = "pal";
   opt_updated = true;
   run_frames(5);
   video_calls = 0;
   run_frames(5);
   check(video_calls == 5, "which is there after a restart");
   core.unload_game();
   lent_content = NULL;
   opt_console  = "auto";

   check(!core.serialize_size(), "no state without content");
   core.reset();
}

/* The way the frontend does it: all are reset, and those that are on are set */
static void run_cheat_tests(void)
{
   const unsigned char *ram;
   unsigned char *state;
   size_t size;
   unsigned long plain;
   char code[16];

   opt_right    = "auto";
   opt_phosphor = "off";   /* a picture that is undone would glow after */
   build_rom(0x0123, 0x5a, 0, 0);
   load();
   ram = (const unsigned char*)core.get_memory_data(RETRO_MEMORY_SYSTEM_RAM);
   run_frames(20);
   core.cheat_set(0, true, "f0a5+f1:5A");
   core.run();
   check(ram[0x70] == 0xa5 && ram[0x71] == 0x5a, "cheats change the RAM");
   size  = core.serialize_size();
   state = (unsigned char*)malloc(size);
   core.serialize(state, size);
   core.cheat_reset();
   core.cheat_set(0, true, "f177");
   core.run();
   check(ram[0x70] == 0xa5 && ram[0x71] == 0x77, "and are replaced");
   core.unserialize(state, size);
   core.run();
   check(ram[0x71] == 0x77, "a state doesn't take them back");
   core.cheat_set(0, false, "f177");
   core.unserialize(state, size);
   core.run();
   check(ram[0x71] == 0x5a, "but they can be turned off");
   core.cheat_set(1, true, "nonsense");
   core.cheat_set(2, true, NULL);
   core.run();

   /* The background is $85 instead of what is there */
   sprintf(code, "%03xa90", (rom_pc - 7) & 0xfff);
   core.cheat_reset();
   core.serialize(state, size);
   video_sum = 0;
   run_frames(10);
   plain = video_sum;
   core.cheat_set(0, true, code);
   core.unserialize(state, size);
   video_sum = 0;
   run_frames(10);
   check(video_sum != plain, "cheats change the ROM");
   core.cheat_reset();
   core.unserialize(state, size);
   video_sum = 0;
   run_frames(10);
   check(video_sum == plain, "and it is as before without them");
   free(state);
   core.unload_game();
   core.cheat_set(0, true, "f0a5");
   core.cheat_reset();
}

static void *symbol(void *lib, const char *name)
{
   void *sym;
#ifdef _WIN32
   FARPROC proc = GetProcAddress((HMODULE)lib, name);
   memcpy(&sym, &proc, sizeof(sym));
#else
   sym = dlsym(lib, name);
#endif
   if (!sym)
   {
      fprintf(stderr, "missing symbol %s\n", name);
      exit(2);
   }
   return sym;
}

#define LOAD(field) \
   do { \
      void *sym = symbol(lib, "retro_" #field); \
      memcpy(&core.field, &sym, sizeof(sym)); \
   } while (0)

/* What the program sees of the switches after 'buttons' are pressed for a while */
static unsigned switches(unsigned buttons)
{
   pressed = buttons;
   run_frames(3);
   pressed = 0;
   run_frames(3);
   return ram0();
}

/* The switches of the console stay where they are, and go back with a state */
static void run_switch_tests(void)
{
   static const struct
   {
      unsigned on, off, bit;
   } sides[3] = {
      { RETRO_DEVICE_ID_JOYPAD_L,  RETRO_DEVICE_ID_JOYPAD_L2, 0x40 },
      { RETRO_DEVICE_ID_JOYPAD_R,  RETRO_DEVICE_ID_JOYPAD_R2, 0x80 },
      { RETRO_DEVICE_ID_JOYPAD_L3, RETRO_DEVICE_ID_JOYPAD_R3, 0x08 }
   };
   static unsigned char state[65536];
   size_t size;
   int i, on;

   memset(rom, 0xea, sizeof(rom));
   rom_pc = 0;
   op_frame();
   op3(0xad, 0x0282);                      /* lda SWCHB  */
   op2(0x85, 0x80);
   op3(0x4c, 0xf000);
   finish_program();
   load();
   size = core.serialize_size();

   for (i = 0; i < 3; i++)
      for (on = 0; on < 2; on++)
      {
         const unsigned first  = 1u << (on ? sides[i].on : sides[i].off);
         const unsigned second = 1u << (on ? sides[i].off : sides[i].on);
         const unsigned is_on  = on ? sides[i].bit : 0;

         check((switches(first) & sides[i].bit) == is_on, "a switch stays where it was put");
         check(core.serialize(state, size), "a state with the switch");
         check((switches(second) & sides[i].bit) != is_on, "the other side");
         check(core.unserialize(state, size), "back to the state");
         run_frames(3);
         check((ram0() & sides[i].bit) == is_on, "the switch goes back with a state");
      }
   core.unload_game();
}

/* The RAM of the console after a few frames */
static const unsigned char *seen(void)
{
   run_frames(4);
   return (const unsigned char*)core.get_memory_data(RETRO_MEMORY_SYSTEM_RAM);
}

static void op_wait(unsigned lines)
{
   while (lines--)
      op2(0x85, 0x02);
}

#define JOYSTICK "4 Up,5 Down,6 Left,7 Right,0 Fire,"
#define KEYPAD   "4 Key 2,5 Key 8,6 Key 4,7 Key 6,0 Key 5,1 Key *,8 Key 0,9 Key #,"

/* Four joysticks, two on each port */
static void run_quadtari_tests(void)
{
   /* bit INPT4; bpl, bit INPT5; bpl */
   static const unsigned char signature[] = "QUADTARI\x24\x0c\x10\x24\x0d\x10";
   static const unsigned directions[4]    = {
      RETRO_DEVICE_ID_JOYPAD_UP,   RETRO_DEVICE_ID_JOYPAD_DOWN,
      RETRO_DEVICE_ID_JOYPAD_LEFT, RETRO_DEVICE_ID_JOYPAD_RIGHT
   };
   unsigned pad, i, second;

   memset(rom, 0xea, sizeof(rom));
   rom_pc = 0;
   op_frame();
   for (second = 0; second < 2; second++)
   {
      op2(0xa9, second ? 0x80 : 0x00);
      op2(0x85, 0x01);                     /* VBLANK     */
      op_wait(4);
      op3(0xad, SWCHA);
      op2(0x85, 0x82 + second * 3);
      op2(0xa5, 0x0c);                     /* lda INPT4  */
      op2(0x85, 0x83 + second * 3);
      op2(0xa5, 0x0d);                     /* lda INPT5  */
      op2(0x85, 0x84 + second * 3);
   }
   op2(0xa9, 0x00);
   op2(0x85, 0x01);
   op3(0x4c, 0xf000);
   finish_program();
   memcpy(rom + 0xe00, signature, sizeof(signature) - 1);
   load();
   check(strstr(buttons[0], "3 Reset,") && !strstr(buttons[1], "Reset"), "one pad has the switches");
   check(strstr(buttons[0], JOYSTICK) && !strcmp(buttons[1], JOYSTICK) &&
         !strcmp(buttons[2], JOYSTICK) && !strcmp(buttons[3], JOYSTICK), "the names of four joysticks");

   for (pad = 0; pad < 4; pad++)
   {
      const unsigned right = pad & 1;      /* 1 and 3 are on the right port */
      const unsigned place = (pad >> 1) * 3;

      for (i = 0; i < 4; i++)
      {
         const unsigned char *ram;
         const unsigned bit = (right ? 0x01 : 0x10) << i;

         pressed_on[pad] = 1u << directions[i];
         ram             = seen();
         check(ram[0x02 + place] == (0xff ^ bit) && ram[0x05 - place] == 0xff,
               "a direction on one of four pads");
      }
      pressed_on[pad] = 1u << RETRO_DEVICE_ID_JOYPAD_B;
      for (i = 0; i < 4; i++)
         check((seen()[0x03 + (i >> 1) * 3 + (i & 1)] >> 7) == (i != pad),
               "the button of one of four pads");
      pressed_on[pad] = 0;
   }
   core.unload_game();

   /* With a SaveKey on the right, which needs no pad */
   opt_right = "savekey";
   load();
   check(!strcmp(buttons[1], JOYSTICK) && !buttons[2][0], "two joysticks and a SaveKey");
   pressed_on[1] = 1u << RETRO_DEVICE_ID_JOYPAD_UP;
   check(((seen()[2] & seen()[5]) & 0xf0) == 0xe0, "the second pad is the second joystick");
   pressed_on[1] = 0;
   core.unload_game();
   opt_right = "auto";
}

/* New frontends get descriptions as well, but the options are the same */
static void run_option_list_test(void)
{
   static char old[sizeof(options_text)];

   options_text[0] = '\0';
   options_version = 0;
   core.set_environment(environment);
   strcpy(old, options_text);
   options_text[0] = '\0';
   options_version = 2;
   core.set_environment(environment);
   check(strstr(old, "stella_phosphor_blend; 60|0|5|10|") != NULL, "the options of an old frontend");
   check(!strcmp(old, options_text), "and those of a new one");
}

/* What does nothing for a ROM with this signature is hidden */
static int hides(const unsigned char *signature, size_t size, const char *expected)
{
   memset(rom, 0, sizeof(rom));
   rom_pc = 0;
   op_frame();
   op3(0x4c, 0xf000);
   finish_program();
   memcpy(rom + 0xe00, signature, size);
   load();
   hidden[0] = '\0';
   show_options();
   core.unload_game();
   return !strcmp(hidden, expected);
}

static void run_hidden_options_test(void)
{
#define ALL_INPUTS " paddle_joypad_sensitivity paddle_analog_sensitivity paddle_analog_deadzone" \
   " paddle_analog_absolute paddle_mouse_sensitivity"
   static const unsigned char joystick[] = { 0x24, 0x0c, 0x10 };
   static const unsigned char gun[]      = { 0xea, 0xea, 0xea, 0x24, 0x0d, 0x10 };

   hidden[0] = '\0';
   show_options();
   check(!hidden[0], "without content all options are shown");
   check(hides(joystick, sizeof(joystick),
            ALL_INPUTS " lightgun_crosshair phosphor_blend pal_aspect"), "a joystick");
   check(hides(gun, sizeof(gun), ALL_INPUTS " phosphor_blend pal_aspect"), "a light gun");
   opt_console = "pal";
   check(hides(gun, sizeof(gun), ALL_INPUTS " phosphor_blend ntsc_aspect"), "PAL");
   opt_console = "auto";

   load();
   load();                                 /* without retro_unload_game */
   check(!show_options(), "nothing changes by itself");
   check(num_regions == 1, "a cartridge without RAM");
   opt_phosphor = "on";
   check(show_options(), "the blend is shown with phosphor");
   check(!show_options(), "and then it is");
   opt_phosphor = "off";
   check(show_options(), "and hidden without");
   opt_phosphor = NULL;
   core.unload_game();
}

/* The pictures of 200 frames, with one after each that is undone */
static unsigned long flicker_pictures(const char *mode, const char *later, int run_ahead)
{
   static unsigned char state[65536];
   unsigned long sum;
   int i;

   opt_phosphor = mode;
   load();
   run_frames(60);
   opt_phosphor = later;
   opt_updated  = 1;
   run_frames(40);
   video_sum = 0;
   for (i = 0; i < 100; i++)
   {
      av_enable = -1;
      run_frames(1);
      if (!run_ahead)
         continue;
      core.serialize(state, core.serialize_size());
      av_enable = 0;
      run_frames(1);
      core.unserialize(state, core.serialize_size());
   }
   av_enable = -1;
   sum       = video_sum;
   core.unload_game();
   opt_phosphor = NULL;
   return sum;
}

static void run_flicker_tests(void)
{
   static const char *const modes[2] = { "while flickering", "after flickering" };
   int flickers, i, run_ahead;

   for (flickers = 0; flickers < 2; flickers++)
   {
      unsigned long off, on;
      unsigned loop;

      memset(rom, 0xea, sizeof(rom));
      rom_pc = 0;
      op2(0xa9, 0x02);
      op2(0x85, 0x00);                     /* VSYNC on      */
      op_wait(3);
      op2(0xa9, 0x00);
      op2(0x85, 0x00);                     /* VSYNC off     */
      op2(0xa2, 0x00);
      loop = rom_pc;
      op2(0x85, 0x02);
      op2(0x86, 0x09);                     /* COLUBK: every line is another one */
      op1(0xca);
      branch(0xd0, loop);
      op_wait(3);
      op2(0xa9, 0x0e);
      op2(0x85, 0x08);                     /* COLUPF        */
      op2(0xe6, 0x80);                     /* inc $80       */
      op2(0xa5, 0x80);
      op2(0x29, flickers);                 /* and #flickers */
      op2(0x85, 0x0e);                     /* PF1           */
      op3(0x4c, 0xf000);
      finish_program();

      off = flicker_pictures("off", "off", 0);
      on  = flicker_pictures("on",  "on",  0);
      check((on != off) == flickers, "phosphor changes a picture that flickers");
      check(flicker_pictures("on", "auto", 0) == off, "from on to auto");
      check(flicker_pictures("auto", "on", 0) == on,  "from auto to on");
      for (i = 0; i < 2; i++)
         for (run_ahead = 0; run_ahead < 2; run_ahead++)
         {
            check(flicker_pictures(modes[i], modes[i], run_ahead) == on, "flicker is found");
            check(flicker_pictures("off", modes[i], run_ahead) == on, "also later");
            check(flicker_pictures(modes[i], "off", run_ahead) == off, "until it is off");
         }
   }
}

/* A light gun that is only in the right port */
static void run_lightgun_test(void)
{
   /* Three nop, bit INPT5; bpl */
   static const unsigned char signature[] = "\xea\xea\xea\x24\x0d\x10";

   memset(rom, 0, sizeof(rom));
   rom_pc = 0;
   op_frame();
   op3(0xad, SWCHA);
   op2(0x85, 0x82);
   op3(0x4c, 0xf000);
   finish_program();
   memcpy(rom + 0xe00, signature, sizeof(signature) - 1);
   load();
   check(strstr(buttons[0], JOYSTICK) && !buttons[1][0] && !buttons[2][0], "a gun has no buttons");
   check(seen()[2] == 0xff, "a light gun without its trigger");
   trigger_on = 2;
   check(seen()[2] == 0xfe, "the trigger of a light gun on the right");
   trigger_on = 0;
   core.unload_game();
}

/* The keys that are down, a bit for each from 1 to # */
static unsigned keypad(int right)
{
   const unsigned char *ram = seen() + 0x02 + (right ? 3 : 0);
   unsigned row, column;
   unsigned keys = 0;

   for (row = 0; row < 4; row++)
      for (column = 0; column < 3; column++)
         if (!(ram[row * 6 + column] & 0x80))
            keys |= 1u << (row * 3 + column);
   return keys;
}

static void run_keypad_tests(void)
{
   static const unsigned char signature[] =
      "\x24\x0c\x10\x24\x08\x30\x24\x09\x30\x24\x0d\x10\x24\x0a\x30\x24\x0b\x30";
   static const unsigned inputs[6] = { 0x08, 0x09, 0x0c, 0x0a, 0x0b, 0x0d };
   static const unsigned keys[2][12] = {
      { '1', '2', '3', 'q', 'w', 'e', 'a', 's', 'd', 'z', 'x', 'c' },
      { '8', '9', '0', 'i', 'o', 'p', 'k', 'l', ';', ',', '.', '/' }
   };
   static const struct
   {
      unsigned buttons, key;
   } pads[] = {
      { 1u << RETRO_DEVICE_ID_JOYPAD_UP,    1 },
      { 1u << RETRO_DEVICE_ID_JOYPAD_LEFT,  3 },
      { 1u << RETRO_DEVICE_ID_JOYPAD_B,     4 },
      { 1u << RETRO_DEVICE_ID_JOYPAD_RIGHT, 5 },
      { 1u << RETRO_DEVICE_ID_JOYPAD_DOWN,  7 },
      { 1u << RETRO_DEVICE_ID_JOYPAD_Y,     9 },
      { 1u << RETRO_DEVICE_ID_JOYPAD_A,    10 },
      { 1u << RETRO_DEVICE_ID_JOYPAD_X,    11 },
      { (1u << RETRO_DEVICE_ID_JOYPAD_DOWN) | (1u << RETRO_DEVICE_ID_JOYPAD_RIGHT), 8 }
   };
   unsigned row, i;
   int right;

   memset(rom, 0xea, sizeof(rom));
   rom_pc = 0;
   op_frame();
   op2(0xa9, 0xff);
   op3(0x8d, SWACNT);
   for (row = 0; row < 4; row++)
   {
      op2(0xa9, 0xff ^ (0x11 << row));
      op3(0x8d, SWCHA);
      op_wait(8);
      for (i = 0; i < 6; i++)
      {
         op2(0xa5, inputs[i]);
         op2(0x85, 0x82 + row * 6 + i);
      }
   }
   op3(0x4c, 0xf000);
   finish_program();
   memcpy(rom + 0xe00, signature, sizeof(signature) - 1);
   load();
   check(strstr(buttons[0], KEYPAD) && !strcmp(buttons[1], KEYPAD) && !buttons[2][0], "the names of keys");

   for (right = 0; right < 2; right++)
   {
      for (i = 0; i < 12; i++)
      {
         key_down[0] = keys[right][i];
         check(keypad(right) == 1u << i && !keypad(!right), "a key of a keypad");
      }
      /* A frontend can have a key on the pad as well */
      pressed_on[right] = 1u << RETRO_DEVICE_ID_JOYPAD_Y;
      key_down[0]       = keys[right][6];
      check(keypad(right) == 1u << 6, "only the key that is typed");
      key_down[0] = 0;

      for (i = 0; i < sizeof(pads) / sizeof(pads[0]); i++)
      {
         pressed_on[right] = pads[i].buttons;
         check(keypad(right) == 1u << pads[i].key && !keypad(!right), "a keypad on a pad");
      }
      pressed_on[right] = 0;
      check(!keypad(right), "no key of a keypad");
   }
   core.unload_game();
}

/* The keyboard of the CompuMate has ten columns, and is on both ports */
static void run_compumate_tests(void)
{
   static const struct
   {
      unsigned key, column, pin, shifted;
   } keys[] = {
      { RETROK_1,            8, 0, 0 }, { RETROK_0,           5, 0, 0 },
      { RETROK_q,            8, 1, 0 }, { RETROK_p,           5, 1, 0 },
      { RETROK_a,            8, 2, 0 }, { RETROK_z,           8, 3, 0 },
      { RETROK_RETURN,       5, 2, 0 }, { RETROK_SPACE,       5, 3, 0 },
      { RETROK_COMMA,        2, 3, 0 }, { RETROK_PERIOD,      6, 3, 0 },
      { RETROK_EQUALS,       7, 0, 1 }, { RETROK_MINUS,       3, 0, 1 },
      { RETROK_SLASH,        9, 0, 1 }, { RETROK_QUOTE,       5, 0, 1 },
      { RETROK_LEFTBRACKET,  2, 0, 1 }, { RETROK_RIGHTBRACKET, 6, 0, 1 }
   };
   unsigned column, i, pin, shift;

   memset(rom, 0xea, sizeof(rom));
   rom_pc = 0;
   op_frame();
   op2(0xa9, 0xf0);
   op3(0x8d, SWACNT);
   for (column = 0; column < 10; column++)
   {
      op2(0xa9, column ? 0x50 : 0x30);
      op3(0x8d, SWCHA);
      op_wait(8);
      op2(0xa5, 0x0c);                     /* lda INPT4 */
      op2(0x85, 0x82 + column * 4);
      op3(0xad, SWCHA);
      op2(0x85, 0x83 + column * 4);
      op2(0xa5, 0x0d);                     /* lda INPT5 */
      op2(0x85, 0x84 + column * 4);
      op2(0xa5, 0x0b);                     /* lda INPT3 */
      op2(0x85, 0x85 + column * 4);
   }
   op3(0x4c, 0xf000);
   rom_size = 4 * ROM_SIZE;
   finish_program();
   for (i = 1; i < 4; i++)
      memcpy(rom + i * ROM_SIZE, rom, ROM_SIZE);
   rom_name = "core_test.cm";
   load();

   for (i = 0; i < sizeof(keys) / sizeof(keys[0]); i++)
      for (shift = 0; shift < 2; shift++)
      {
         const unsigned char *ram;

         /* With Shift, two keys are other characters */
         if (shift && keys[i].shifted)
            continue;
         key_down[0] = keys[i].key;
         key_down[1] = shift ? RETROK_LSHIFT : 0;
         ram         = seen() + 0x02;
         for (column = 0; column < 10; column++)
         {
            const unsigned char *at = ram + column * 4;
            unsigned down = 0;

            down |= (at[0] & 0x80) ? 0 : 1;
            down |= (at[1] & 0x04) ? 0 : 2;
            down |= (at[2] & 0x80) ? 0 : 4;
            down |= (at[1] & 0x08) ? 0 : 8;
            pin   = column == keys[i].column ? 1u << keys[i].pin : 0;
            check(down == pin, "a key of the CompuMate");
            check((at[3] >> 7) == (shift || (keys[i].shifted && pin)), "its Shift");
         }
      }
   key_down[0] = RETROK_EQUALS;
   key_down[1] = RETROK_RSHIFT;
   check(!(seen()[0x02 + 8 * 4] & 0x80), "Shift and = is +");
   key_down[0] = key_down[1] = 0;
   core.unload_game();
   rom_size = ROM_SIZE;
   rom_name = "core_test.a26";
}

/* Has the flash of an FA2 do 'operation' and waits for it */
static void flash(unsigned operation)
{
   unsigned loop;

   op2(0xa9, operation);
   op3(0x8d, 0xf0ff);
   op3(0xad, 0xfff4);
   loop = rom_pc;
   op3(0xad, 0xfff4);
   op2(0x29, 0x40);                        /* and #$40   */
   branch(0xd0, loop);
}

/* A film for the MovieCart is played from the content, and can be longer than any ROM */
static void run_film_tests(void)
{
   static unsigned char state[65536];
   const size_t size    = (size_t)200 * 4096;
   unsigned char *film  = (unsigned char*)malloc(size);
   unsigned long before = 0;
   unsigned long after;
   struct retro_game_info info;
   unsigned i, j;
   int changes = 0;

   if (!film)
      return;
   for (i = 0; i < 200; i++)
   {
      unsigned char *field = film + i * 4096;

      /* The sound, the graphics and the colors depend on the field */
      for (j = 0; j < 4096; j++)
         field[j] = (unsigned char)(i * 7 + j / 5);
      memcpy(field, "MVC\0\x80\0\0\0\0\x03\x25\x1e\xc0", 13);
      field[8] = (unsigned char)(i % 60);
   }
   memset(&info, 0, sizeof(info));
   info.path = "core_test.bin";
   info.data = film;
   info.size = size;

   opt_phosphor = "off";   /* the glow isn't in the state */
   check(core.load_game(&info), "a film of 800K loads");
   run_frames(80);
   for (i = 0; i < 20; i++)
   {
      video_sum = 0;
      run_frames(1);
      changes += video_sum != before;
      before   = video_sum;
   }
   check(changes == 20, "every picture of a film is another one");

   check(core.serialize(state, core.serialize_size()), "a state in a film");
   video_sum = 0;
   run_frames(10);
   before = video_sum;
   run_frames(40);
   check(core.unserialize(state, core.serialize_size()), "back to it");
   video_sum = 0;
   run_frames(10);
   after = video_sum;
   check(before == after, "the film goes on where it was");
   run_frames(200);
   core.unload_game();

   film[0] = 0;
   check(!core.load_game(&info), "something else of that size doesn't");
   free(film);
   opt_phosphor = NULL;
}

/* What a cartridge keeps without power is save RAM, and a part of the states */
static void run_cart_ram_tests(void)
{
   static unsigned char state[65536];
   unsigned char *save;
   unsigned bank, loop;
   size_t size;
   int i;
   FILE *file;

   memset(rom, 0xea, sizeof(rom));
   for (bank = 0; bank < 7; bank++)
   {
      rom_pc = bank * ROM_SIZE + 0x200;
      flash(1);                            /* read       */
      op3(0xad, 0xf110);
      op2(0x85, 0x80);
      op1(0x18);
      op2(0x69, 0x01);                     /* adc #1     */
      op3(0x8d, 0xf010);
      flash(2);                            /* write      */
      loop = rom_pc & (ROM_SIZE - 1);
      op_frame();
      op3(0x4c, 0xf000 + loop);
      rom[bank * ROM_SIZE + 0xffc] = 0x00;
      rom[bank * ROM_SIZE + 0xffd] = 0xf2;
   }
   rom_size = 7 * ROM_SIZE;
   rom_name = "core_test.fa2";

   for (i = 0; i < 2; i++)
   {
      opt_right = i ? "savekey" : "auto";
      save      = load();
      check(save && core.get_memory_size(RETRO_MEMORY_SAVE_RAM) == (i ? 256 + SAVE_SIZE : 256),
            "a cartridge with flash has save RAM");
      if (!save)
      {
         core.unload_game();
         continue;
      }
      check(!save[0x10] && (!i || is_blank(save + 256)), "which starts empty");
      check(num_regions == 2 && regions[0].ptr == core.get_memory_data(RETRO_MEMORY_SYSTEM_RAM) &&
            regions[1].len == 256, "a map of both RAMs");
      save[0x10] = 0x3c;
      size       = core.serialize_size();
      check(core.serialize(state, size), "a state before it is written");
      run_frames(60);
      check(ram0() == 0x3c, "the program reads what was restored");
      check(save[0x10] == 0x3d, "and what it writes is there");
      core.reset();
      run_frames(60);
      check(ram0() == 0x3d && save[0x10] == 0x3e, "a reset keeps it");
      opt_console = "pal";
      opt_updated = true;
      run_frames(60);
      check(core.get_memory_data(RETRO_MEMORY_SAVE_RAM) == save && save[0x10] == 0x3f,
            "a restart keeps it");
      check(((const unsigned char*)regions[1].ptr)[0x10] == ram0() + 1,
            "and the RAM is still where it was");
      check(core.unserialize(state, size) && save[0x10] == 0x3c, "a state brings it back");
      opt_console = "auto";
      core.unload_game();
   }
   file = fopen("core_test_flash.dat", "rb");
   check(!file, "no flash file in the working directory");
   if (file)
      fclose(file);
   opt_right = "auto";
   rom_name  = "core_test.a26";
   rom_size  = ROM_SIZE;
}

/* The frontend makes room for the largest picture, and none is larger */
static void run_geometry_tests(void)
{
   static const char *const filters[2]  = { "disabled", "composite" };
   static const char *const consoles[2] = { "ntsc", "pal" };
   struct retro_system_av_info info;
   int i;

   for (i = 0; i < 4; i++)
   {
      opt_filter  = filters[i & 1];
      opt_console = consoles[i >> 1];
      load();
      core.get_system_av_info(&info);
      check(info.geometry.base_width  <= info.geometry.max_width &&
            info.geometry.base_height <= info.geometry.max_height, "the size of the picture");
      core.unload_game();
   }
   opt_filter  = NULL;
   opt_console = "auto";
}

int main(int argc, char **argv)
{
   void *lib;

   if (argc < 2)
   {
      fprintf(stderr, "usage: %s <core>\n", argv[0]);
      return 2;
   }
#ifdef _WIN32
   lib = (void*)LoadLibraryA(argv[1]);
#else
   lib = dlopen(argv[1], RTLD_NOW);
#endif
   if (!lib)
   {
      fprintf(stderr, "cannot load %s\n", argv[1]);
      return 2;
   }

   LOAD(set_environment);
   LOAD(set_video_refresh);
   LOAD(set_audio_sample);
   LOAD(set_audio_sample_batch);
   LOAD(set_input_poll);
   LOAD(set_input_state);
   LOAD(init);
   LOAD(deinit);
   LOAD(load_game);
   LOAD(unload_game);
   LOAD(run);
   LOAD(reset);
   LOAD(get_memory_data);
   LOAD(get_memory_size);
   LOAD(serialize_size);
   LOAD(serialize);
   LOAD(unserialize);
   LOAD(get_system_av_info);
   LOAD(cheat_reset);
   LOAD(cheat_set);

   remove(STALE_FILE);
   core.set_environment(environment);
   core.set_video_refresh(video);
   core.set_audio_sample(audio);
   core.set_audio_sample_batch(audio_batch);
   core.set_input_poll(input_poll);
   core.set_input_state(input_state);
   core.init();
   run_tests();
   run_state_tests();
   run_ahead_tests();
   run_program_state_tests();
   run_video_tests();
   run_option_tests();
   run_switch_tests();
   run_quadtari_tests();
   run_lightgun_test();
   run_flicker_tests();
   run_option_list_test();
   run_hidden_options_test();
   run_keypad_tests();
   run_compumate_tests();
   run_cart_ram_tests();
   run_film_tests();
   run_geometry_tests();
   run_playback_tests();
   run_cheat_tests();
   core.deinit();

   printf("%d failure(s)\n", failures);
   return failures ? 1 : 0;
}
