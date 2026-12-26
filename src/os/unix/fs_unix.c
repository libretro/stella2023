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

#include <dirent.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <unistd.h>

#include "logger.h"
#include "fs_node.h"

#ifdef RETRON77
#define ROOT_DIRECTORY "/mnt/games/"
#else
#define ROOT_DIRECTORY "/"
#endif

#ifndef PATH_MAX              /* it has no limit on Hurd */
#define PATH_MAX 4096
#endif

static char *copy(const char *a, const char *b)
{
   size_t length = strlen(a);
   char *text    = (char*)malloc(length + strlen(b) + 1);

   if (text)
   {
      memcpy(text, a, length);
      strcpy(text + length, b);
   }
   return text;
}

const char *fs_system_home(void)
{
   return getenv("HOME");
}

char *fs_system_full_path(const char *path)
{
   if (!*path)
      path = "~";
   if (*path == '~')
   {
      const char *home = fs_system_home();

      if (home)
         return copy(home, path + 1);
   }
   else if (*path == '.')
   {
      char full[PATH_MAX + 1];

      if (realpath(path, full))
         return copy(full, "");
   }
   return copy(path, "");
}

enum fs_kind fs_system_look_up(const char *path, uint64_t *size)
{
   struct stat info;

   *size = 0;
   if (stat(path, &info))
      return FS_NOTHING;
   if (S_ISDIR(info.st_mode))
      return FS_DIRECTORY;
   if (!S_ISREG(info.st_mode))
      return FS_NOTHING;
   *size = (uint64_t)info.st_size;
   return FS_FILE;
}

bool fs_system_can_access(const char *path, int mode)
{
   return access(path, mode == 4 ? R_OK : mode == 2 ? W_OK : F_OK) == 0;
}

bool fs_system_make_directory(const char *path)
{
   return mkdir(path, 0777) == 0;
}

bool fs_system_rename(const char *path, const char *new_path)
{
   return rename(path, new_path) == 0;
}

bool fs_system_is_root(const char *path)
{
   return !strcmp(path, ROOT_DIRECTORY);
}

bool fs_system_list(const char *directory, bool of_drives, void *data,
      void (*found)(void *data, const char *name, enum fs_kind kind, uint64_t size))
{
   DIR *stream = opendir(directory);
   struct dirent *entry;

   (void)of_drives;
   if (!stream)
      return false;

   while ((entry = readdir(stream)))
   {
      struct stat info;
      enum fs_kind kind = FS_NOTHING;
      uint64_t size     = 0;

      if (entry->d_name[0] == '.')
         continue;
#ifdef DT_DIR
      if (entry->d_type == DT_DIR)
         kind = FS_DIRECTORY;
      else if (entry->d_type == DT_REG)
         kind = FS_FILE;       /* The size can wait until it is needed. */
      else if (entry->d_type == DT_LNK || entry->d_type == DT_UNKNOWN)
#endif
      if (!fstatat(dirfd(stream), entry->d_name, &info, 0))
      {
         if (S_ISDIR(info.st_mode))
            kind = FS_DIRECTORY;
         else if (S_ISREG(info.st_mode))
         {
            kind = FS_FILE;
            size = (uint64_t)info.st_size;
         }
      }
      if (kind != FS_NOTHING)
         found(data, entry->d_name, kind, size);
   }
   closedir(stream);
   return true;
}

void fs_system_directories(char **base, char **user, const char *wanted, bool in_program)
{
#if defined(RETRON77)
   (void)wanted;
   (void)in_program;
   *base = copy("/mnt/stella/", "");
   *user = copy("/mnt/stella/", "");
#elif defined(BSPF_MACOS)
   char *desktop = fs_system_full_path("~/Desktop/");
   uint64_t size;

   (void)wanted;
   (void)in_program;
   *base = copy("~/Library/Application Support/Stella/", "");
   *user = copy(desktop && fs_system_look_up(desktop, &size) == FS_DIRECTORY
         ? "~/Desktop/" : "~/", "");
   free(desktop);
#else
   const char *config = getenv("XDG_CONFIG_HOME");

   *user = copy("~/", "");
   if (wanted && !in_program)
      *base = copy(wanted, "");
   else
      *base = copy(config ? config : "~/.config", "/stella");
   if (in_program)
      logger_error("ERROR: base dir in app folder not supported");
#endif
}
