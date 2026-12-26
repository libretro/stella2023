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

#ifdef BSPF_WINDOWS
#include <windows.h>
/* It has the real main() then. */
#include <SDL.h>
#endif

#include "app.h"
#include "app_gui.h"
#include "logger.h"
#include "platform_sdl.h"
#include "profiling.h"

/* What is on the command line */
typedef struct arguments
{
   app_options_t options;
   settings_option_t *settings;
   const char *rom;
   const char *breakpoint;
   bool wants_help;
   bool wants_rom_list;
   bool wants_rom_info;
} arguments_t;

/* All other options are settings. Those need a value, but for a few. */
static bool parse_arguments(arguments_t *arguments, int argc, char **argv)
{
   app_options_t *options = &arguments->options;
   int i;

   memset(arguments, 0, sizeof(*arguments));
   arguments->rom = "";
   if (!(arguments->settings = (settings_option_t*)malloc((size_t)(argc + 1)
               * sizeof(settings_option_t))))
      return false;
   options->settings = arguments->settings;

   for (i = 1; i < argc; i++)
   {
      const char *name = argv[i] + 1;

      if (argv[i][0] != '-')
         arguments->rom = argv[i];
      else if (!strcmp(name, "help"))
         arguments->wants_help = true;
      else if (!strcmp(name, "listrominfo"))
         arguments->wants_rom_list = true;
      else if (!strcmp(name, "rominfo"))
         arguments->wants_rom_info = true;
      else if (!strcmp(name, "takesnapshot"))
         continue;
      else if (!strcmp(name, "baseinappdir"))
         options->is_base_in_program = true;
      else if (!strcmp(name, "debug") || !strcmp(name, "holdselect") || !strcmp(name, "holdreset"))
      {
         arguments->settings[options->num_settings].key     = name;
         arguments->settings[options->num_settings++].value = "1";
      }
      else if (++i >= argc)
         fprintf(stderr, "Missing argument for '%s'\n", name);
      else if (!strcmp(name, "basedir"))
         options->base_directory = argv[i];
      else if (!strcmp(name, "break"))
         arguments->breakpoint = argv[i];
      else
      {
         arguments->settings[options->num_settings].key     = name;
         arguments->settings[options->num_settings++].value = argv[i];
      }
   }
   return true;
}

/* A program with windows has no output on Windows, unless it asks for the one it
   was started from. */
static void attach_terminal(void)
{
#ifdef BSPF_WINDOWS
   CONSOLE_SCREEN_BUFFER_INFO info;
   HANDLE terminal;

   AttachConsole(ATTACH_PARENT_PROCESS);
   freopen("CONOUT$", "w", stdout);

   /* There is a new prompt already, which is hidden. */
   terminal = GetStdHandle(STD_OUTPUT_HANDLE);
   if (GetConsoleScreenBufferInfo(terminal, &info))
   {
      COORD start;

      start.X = 0;
      start.Y = info.dwCursorPosition.Y;
      SetConsoleCursorPosition(terminal, start);
      printf("%160s", "");
      fflush(stdout);
      SetConsoleCursorPosition(terminal, start);
   }
   else
      printf("\n\n");
#endif
}

static void detach_terminal(void)
{
#ifdef BSPF_WINDOWS
   printf("Press \"Enter\"\n");
   fflush(stdout);
   FreeConsole();
#endif
}

static void set_node(fs_node_t *node, const char *path)
{
   if (*path)
      fs_node_init(node, path);
}

/* True if that was all that is wanted */
static bool show_information(app_t *app, const arguments_t *arguments)
{
   if (!arguments->wants_rom_list && !arguments->wants_rom_info && !arguments->wants_help)
      return false;

   attach_terminal();
   if (arguments->wants_rom_list)
   {
      logger_debug("Showing output from 'listrominfo' ...");
      properties_set_print();
   }
   else if (arguments->wants_rom_info)
   {
      fs_node_t rom = { NULL, NULL, 0, 0, FS_NOTHING };
      char text[4096];

      logger_debug("Showing output from 'rominfo' ...");
      set_node(&rom, arguments->rom);
      app_describe_rom(app, &rom, text, sizeof(text));
      logger_error(text);
      fs_node_free(&rom);
   }
   else
   {
      logger_debug("Displaying usage");
      settings_usage();
   }
   detach_terminal();
   return true;
}

/* With a ROM, it is played; with a directory or nothing, there is the launcher. */
static bool begin(app_t *app, const arguments_t *arguments)
{
   fs_node_t node = { NULL, NULL, 0, 0, FS_NOTHING };
   bool is_open;

   set_node(&node, arguments->rom);
   if (!*arguments->rom || fs_node_is_directory(&node))
   {
      logger_debug("Attempting to use ROM launcher ...");
      if (!(is_open = app_open_launcher(app, fs_node_path(&node))))
      {
         logger_debug("Launcher could not be started, showing usage");
         settings_usage();
      }
   }
   else
   {
      is_open = !app_open_rom(app, &node, NULL);
#ifdef DEBUGGER_SUPPORT
      if (is_open && arguments->breakpoint)
         app_debugger_break_at(app->gui, arguments->breakpoint);
#endif
   }
   fs_node_free(&node);
   return is_open;
}

#ifdef BSPF_MACOS
/* Called by SDLMain.m */
int stellaMain(int argc, char *argv[]);

int stellaMain(int argc, char *argv[])
#else
int main(int argc, char *argv[])
#endif
{
   arguments_t arguments;
   app_t *app;

   if (argc > 1 && !strcmp(argv[1], "-profile"))
      return profiling_run((const char *const*)(argv + 2), argc - 2) ? 0 : 1;

   if (!parse_arguments(&arguments, argc, argv))
      return 1;
   if ((app = app_new(&arguments.options)))
   {
      if (!show_information(app, &arguments) && begin(app, &arguments))
      {
         logger_debug("Starting main loop ...");
         app_run(app);
         logger_debug("Finished main loop ...");
      }
      logger_debug("Cleanup from main");
      app_save(app);
      app_free(app);
   }
   free(arguments.settings);
   platform_quit();
   return 0;
}
