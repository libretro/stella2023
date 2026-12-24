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
} core_t;

static core_t core;
static unsigned char rom[ROM_SIZE];
static unsigned rom_pc;
static const char *opt_right   = "auto";
static const char *opt_console = "auto";
static bool opt_updated;
static int transfer_frames; /* shown in the middle of each EEPROM transfer */
static unsigned video_frames;
static unsigned long video_sum;
static unsigned long audio_sum;
static unsigned long audio_frames;
static int failures;

static void check(int ok, const char *what)
{
   printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
   if (!ok)
      failures++;
}

/* Frontend side */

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
            return var->value != NULL;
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

   if (!row)
      return;
   while (height--)
   {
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
   audio_frames += (unsigned long)frames;
   return frames;
}

static void RETRO_CALLCONV input_poll(void) { }

static int16_t RETRO_CALLCONV input_state(unsigned port, unsigned device,
      unsigned index, unsigned id)
{
   (void)port;
   (void)device;
   (void)index;
   (void)id;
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
   info.path = "core_test.a26";
   info.data = rom;
   info.size = sizeof(rom);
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

   /* Two samples a line, and less than one half frame may still be queued */
   build_rom(0x0123, 0x5a, 0, 6);
   load();
   audio_frames = 0;
   run_frames(300);
   check(audio_frames + 262 >= frames + 300 * 6 * 2,
         "all audio of longer frames is delivered");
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
   run_playback_tests();
   core.deinit();

   printf("%d failure(s)\n", failures);
   return failures ? 1 : 0;
}
