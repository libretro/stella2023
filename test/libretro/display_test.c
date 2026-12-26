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
  Checks the window and what is in it: how large it is for a zoom or a full
  screen, messages, colors, which bezel belongs to a ROM and where its window
  is. It needs SDL, but nothing is really shown.

  Build and run, from the top of the tree:

    cc -std=c89 -D_GNU_SOURCE -DHAVE_THREADS -DGUI_SUPPORT -DDEBUGGER_SUPPORT \
       -DIMAGE_SUPPORT -DWINDOWED_SUPPORT -I/usr/include/SDL2 \
       -Isrc/emucore -Isrc/emucore/tia -Isrc/common -Isrc/common/tv_filters \
       -Ilibretro-common/include test/libretro/display_test.c \
       src/common/display.c src/common/tia_view.c src/common/bezel.c \
       src/common/video_sdl.c src/common/surface.c src/common/ui_palette.c \
       src/common/picture.c src/common/palette.c src/common/phosphor.c \
       src/common/file_lend.c src/common/tv_filters/ntsc_filter.c \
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
       libretro-common/rthreads/tpool.c \
       libretro-common/streams/*.c libretro-common/vfs/vfs_implementation.c \
       libretro-common/file/file_path.c libretro-common/file/file_path_io.c \
       libretro-common/time/rtime.c libretro-common/encodings/encoding_crc32.c \
       libretro-common/encodings/encoding_deflate.c \
       libretro-common/features/features_cpu.c \
       libretro-common/compat/fopen_utf8.c \
       libretro-common/compat/compat_posix_string.c \
       libretro-common/rthreads/retro_eventcount.c \
       libretro-common/queues/retro_spsc.c libretro-common/utils/md5.c \
       libretro-common/string/stdstring.c libretro-common/string/rstrtod.c \
       libretro-common/compat/compat_strl.c \
       libretro-common/encodings/encoding_utf.c -lSDL2 -lpthread -lm -o display_test \
       && ./display_test
*/
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "display.h"

static int failures;
static settings_t settings;
static audio_settings_t audio;
static state_manager_t states;
static properties_t properties;
static display_t display;
static enum event_state state = EVENT_STATE_NONE;
static int drawn;
static int rendered;
static bool needs_drawing;
static console_t console;     /* only for its properties */
static bool has_console;

static void check(bool ok, const char *what)
{
   if (ok)
      return;
   printf("FAILED: %s\n", what);
   failures++;
}

static enum event_state on_state(void *data)      { (void)data; return state; }
static console_t *on_console(void *data)          { (void)data; return has_console ? &console : NULL; }
static bool on_pause_sound(void *data, bool pause) { (void)data; (void)pause; return true; }
static void on_nothing(void *data)                { (void)data; }
static void on_palette(void *data, palette_t *palette) { (void)data; (void)palette; }
static const char *on_directory(void *data)       { (void)data; return "./"; }
static bool on_update_dialogs(void *data)         { (void)data; return needs_drawing; }
static void on_draw_dialogs(void *data, bool all) { (void)data; (void)all; drawn++; }
static void on_render_dialogs(void *data)         { (void)data; rendered++; }
static bool on_can_resize(void *data)             { (void)data; return false; }

/* 100 x 80, with a window of 60 x 40 at 20, 30 */
static bool on_load_image(void *data, const char *path, video_surface_t *surface)
{
   int x, y;

   (void)data;
   if (strcmp(path, "./zz_test (USA).png") || !video_surface_resize(surface, 100, 80))
      return false;
   for (y = 0; y < 80; y++)
      for (x = 0; x < 100; x++)
         surface->image.pixels[y * 100 + x] = x >= 20 && x < 80 && y >= 30 && y < 70 ? 0 :
            0xff102030;
   return true;
}

static void check_mode(int width, int height, int x, int y, int w, int h, const char *what)
{
   const display_mode_t *mode = &display.mode;

   if (mode->width != width || mode->height != height || mode->image.x != x ||
         mode->image.y != y || mode->image.w != w || mode->image.h != h)
   {
      printf("%d x %d, %d x %d at %d, %d\n", mode->width, mode->height, mode->image.w,
            mode->image.h, mode->image.x, mode->image.y);
      check(false, what);
   }
}

static uint32_t get_pixel(int x, int y)
{
   uint32_t pixel;
   video_rect_t rect;

   rect.x = x;
   rect.y = y;
   rect.w = 1;
   rect.h = 1;
   video_read_pixels(&display.video, &pixel, 4, &rect);
   return pixel & 0xffffff;
}

static void check_modes(void)
{
   state = EVENT_STATE_LAUNCHER;
   check(display_open(&display, "launcher", DISPLAY_LAUNCHER, 800, 600, true) == DISPLAY_OK,
         "there is a window");
   check_mode(800, 600, 0, 0, 800, 600, "as large as the dialogs");

   state = EVENT_STATE_PAUSE;
   settings_set(&settings, "tia.zoom", "2.25");
   check(display_open(&display, "TIA", DISPLAY_EMULATOR, 320, 240, false) == DISPLAY_OK, "zoomed");
   check_mode(720, 540, 0, 0, 720, 540, "a zoomed picture");
   check(!strcmp(display.mode.description, "225%"), display.mode.description);
   settings_set(&settings, "tia.zoom", "1");
   display_open(&display, "TIA", DISPLAY_EMULATOR, 320, 240, false);
   check_mode(640, 480, 0, 0, 640, 480, "not too small");
   settings_set(&settings, "tia.zoom", "20");
   display_open(&display, "TIA", DISPLAY_EMULATOR, 320, 240, false);
   check(display.mode.width <= display.monitors[0].width &&
         display.mode.height <= display.monitors[0].height, "not too large");
   check(display.mode.zoom == display_max_zoom(&display), "but the largest");

   /* Those of the dummy driver */
   settings_set(&settings, "fullscreen", "1");
   settings_set(&settings, "tia.fs_overscan", "10");
   display_open(&display, "TIA", DISPLAY_EMULATOR, 320, 200, false);
   check(display.mode.width == display.video.displays[0].width, "all of the display");
   check(display.mode.image.w * 200 / 320 - display.mode.image.h <= 1, "the aspect is preserved");
   check(display.mode.image.w == (int)(display.mode.width * 0.9 + 0.5) ||
         display.mode.image.h == (int)(display.mode.height * 0.9 + 0.5), "overscan");
   settings_set(&settings, "tia.fs_stretch", "1");
   settings_set(&settings, "tia.fs_overscan", "0");
   settings_set(&settings, "fullscreen", "1");
   display_open(&display, "TIA", DISPLAY_EMULATOR, 320, 200, false);
   check_mode(display.video.displays[0].width, display.video.displays[0].height, 0, 0,
         display.video.displays[0].width, display.video.displays[0].height, "stretched");
   settings_set(&settings, "fullscreen", "0");
   settings_set(&settings, "tia.fs_stretch", "0");
}

static void check_messages(void)
{
   static const uint16_t bits[] = { 0xE000, 0xE000, 0xE000, 0xE000 };
   static const font_desc_t font = {
      "test", 4, 8, 3, 4, 0, 0, 6, 'A', 1, bits, NULL, NULL, NULL, 'A', 4
   };
   int i, x, y;

   display_set_fonts(&display, &font, &font, 2.0);
   settings_set(&settings, "tia.zoom", "2");
   state = EVENT_STATE_OPTIONS_MENU;
   display_open(&display, "TIA", DISPLAY_EMULATOR, 320, 240, false);

   drawn = rendered = 0;
   display_update(&display, 0);
   check(!drawn && rendered == 1, "once after the window was opened");
   display_update(&display, 0);
   check(!drawn && rendered == 1, "nothing has changed");
   needs_drawing = true;
   display_update(&display, 0);
   needs_drawing = false;
   check(drawn == 1, "a dialog has");

   display_say(&display, "AAAA");
   display_update(&display, 0);
   x = display.message.surface.dst.x;
   y = display.message.surface.dst.y;
   check(x + display.message.width / 2 == 320 && y + display.message.height == 475, "where it is");
   check(get_pixel(x, y) == (ui_palette_get("standard")[0]), "the border of a message");
   for (i = 0; i < 119; i++)
      display_update(&display, 0);
   check(display.message.is_shown, "for two seconds");
   display_update(&display, 0);
   display_update(&display, 0);
   check(!display.message.is_shown && display.is_pending, "and then no more");
   display_update(&display, 0);
   check(rendered == 2, "what was behind it is rendered again");

   settings_set(&settings, "uimessages", "0");
   display_say(&display, "A");
   check(!display.message.is_shown, "nobody wants them");
   display_say_at(&display, "A", MESSAGE_TOP_LEFT, true);
   check(display.message.is_shown, "but for important ones");
   settings_set(&settings, "uimessages", "1");
   display_gauge(&display, "A", "5", 5.0f, 0.0f, 20.0f);
   check(display.message.value == 25.0f, "a quarter of a gauge");
   display_update(&display, 0);

   /* One that is much too long */
   {
      char text[1000];

      memset(text, 'A', sizeof(text) - 1);
      text[sizeof(text) - 1] = '\0';
      display_gauge(&display, text, text, 5.0f, 0.0f, 20.0f);
      display_update(&display, 0);
   }
}

static void check_colors(void)
{
   int i;
   uint32_t colors[256];
   palette_t palette;

   for (i = 0; i < 256; i++)
      colors[i] = (uint32_t)i * 0x010203;
   display_set_palette(&display, colors);
   check(display.palette[2] == 0xff020406, "the colors of the TIA");
   settings_set(&settings, "uipalette", "dark");
   display_set_ui_palette(&display);
   check(display.palette[UI_COLOR] == 0xff646464, "and of the dialogs");

   palette_init(&palette, &settings);
   for (i = 0; i < PALETTE_NUM_ADJUSTABLES; i++)
   {
      int value;

      for (value = 0; value <= 100; value += 5)
      {
         palette_set_adjustable(&palette, (enum palette_adjustable)i, CONSOLE_PAL, value);
         check(palette_get_adjustable(&palette, (enum palette_adjustable)i, CONSOLE_PAL) == value,
               "it comes back as it was");
      }
   }
}

static void touch(const char *path, bool exists)
{
   FILE *file;

   if (!exists)
      remove(path);
   else if ((file = fopen(path, "wb")))
   {
      fputc('x', file);
      fclose(file);
   }
}

static void check_bezels(void)
{
   char name[BEZEL_NAME_SIZE];

   check(!bezel_find(&properties, "./", true, name) && !strcmp(name, "default"), "there is none");
   properties_set(&properties, PROP_CART_NAME, "zz_test (1983) (Atari)");
   touch("./zz_test (USA).png", true);
   check(bezel_find(&properties, "./", true, name) && !strcmp(name, "zz_test (USA)"),
         "by the name of the ROM");
   properties_set(&properties, PROP_CART_NAME, "zz_test");
   check(bezel_find(&properties, "./", false, name) && !strcmp(name, "zz_test (USA)"),
         "without anything in brackets");
   properties_set(&properties, PROP_BEZEL_NAME, "zz_own");
   touch("./zz_own.png", true);
   check(bezel_find(&properties, "./", true, name) && !strcmp(name, "zz_own"), "by the property");
   touch("./zz_own.png", false);

   /* It has no machine, so there can't be messages. */
   display_set_fonts(&display, NULL, NULL, 2.0);
   console.config.properties = &properties;
   has_console               = true;
   settings_set(&settings, "bezel.show", "1");
   settings_set(&settings, "bezel.windowed", "1");
   settings_set(&settings, "bezel.win.auto", "1");
   check(bezel_load(&display) && display.bezel.is_shown, "there is one");
   check(display.bezel.window.x == 20 && display.bezel.window.y == 30 &&
         display.bezel.window.w == 59 && display.bezel.window.h == 39, "with a window");
   settings_set(&settings, "bezel.win.auto", "0");
   settings_set(&settings, "bezel.win.left", "10");
   check(bezel_load(&display) && display.bezel.window.x == 10, "or with that of the settings");
   settings_set(&settings, "bezel.win.left", "60");
   settings_set(&settings, "bezel.win.right", "60");
   check(!bezel_load(&display) && !display.bezel.is_shown && bezel_ratio_x(&display.bezel) == 1.0,
         "which make no sense");
   touch("./zz_test (USA).png", false);
   has_console = false;
}

int main(void)
{
   display_host_t host;

   setenv("SDL_VIDEODRIVER", "dummy", 1);
   settings_init(&settings);
   settings_set(&settings, "video", "software");
   audio_settings_init(&audio, &settings);
   properties_init(&properties);

   memset(&host, 0, sizeof(host));
   host.state              = on_state;
   host.console            = on_console;
   host.pause_sound        = on_pause_sound;
   host.reopen             = on_nothing;
   host.end_playback       = on_nothing;
   host.take_snapshot      = on_nothing;
   host.load_image         = on_load_image;
   host.load_palette       = on_palette;
   host.bezel_directory    = on_directory;
   host.update_dialogs     = on_update_dialogs;
   host.draw_dialogs       = on_draw_dialogs;
   host.render_dialogs     = on_render_dialogs;
   host.can_resize_dialogs = on_can_resize;
   host.audio_settings     = &audio;
   host.states             = &states;
   check(display_init(&display, &settings, &host), "there is a display");

   check_modes();
   check_messages();
   check_colors();
   check_bezels();

   display_free(&display);
   properties_free(&properties);
   settings_free(&settings);
   printf("%d failures\n", failures);
   return failures != 0;
}
