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

#include <stdlib.h>
#include <string.h>
#include <io.h>
#include <windows.h>
#include <shlobj.h>

#include "fs_node.h"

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

static bool get_folder(int id, char *path)
{
   path[0] = '\0';
   return SHGetFolderPathA(NULL, id | CSIDL_FLAG_CREATE, NULL, 0, path) == S_OK;
}

const char *fs_system_home(void)
{
   static char path[MAX_PATH];

   if (!path[0] && !get_folder(CSIDL_PROFILE, path))
      return NULL;
   return path;
}

char *fs_system_full_path(const char *path)
{
   char full[MAX_PATH];
   char *whole = NULL;
   DWORD length;

   if (!*path)
      path = "~";
   if (*path == '~')
   {
      const char *home = fs_system_home();

      if (!(whole = copy(home ? home : "", path + 1)))
         return NULL;
      path = whole;
   }
   length = GetFullPathNameA(path, MAX_PATH, full, NULL);
   if (length && length < MAX_PATH)
   {
      free(whole);
      return copy(full, "");
   }
   return whole ? whole : copy(path, "");
}

static uint64_t whole_size(DWORD high, DWORD low)
{
   return ((uint64_t)high << 32) | low;
}

enum fs_kind fs_system_look_up(const char *path, uint64_t *size)
{
   WIN32_FILE_ATTRIBUTE_DATA info;

   *size = 0;
   if (!GetFileAttributesExA(path, GetFileExInfoStandard, &info))
      return FS_NOTHING;
   if (info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
      return FS_DIRECTORY;
   *size = whole_size(info.nFileSizeHigh, info.nFileSizeLow);
   return FS_FILE;
}

bool fs_system_can_access(const char *path, int mode)
{
   return _access(path, mode) == 0;
}

bool fs_system_make_directory(const char *path)
{
   return CreateDirectoryA(path, NULL) != 0;
}

bool fs_system_rename(const char *path, const char *new_path)
{
   return MoveFileA(path, new_path) != 0;
}

bool fs_system_is_root(const char *path)
{
   (void)path;
   return false;              /* The drives are above. */
}

bool fs_system_list(const char *directory, bool of_drives, void *data,
      void (*found)(void *data, const char *name, enum fs_kind kind, uint64_t size))
{
   WIN32_FIND_DATAA entry;
   HANDLE search;
   char *pattern;

   if (of_drives)
   {
      char drives[128];
      const char *drive;
      DWORD length = GetLogicalDriveStringsA(sizeof(drives) - 1, drives);

      if (!length || length >= sizeof(drives))
         return false;
      for (drive = drives; *drive; drive += strlen(drive) + 1)
         found(data, drive, FS_DIRECTORY, 0);
      return true;
   }

   if (!(pattern = copy(directory, "*")))
      return false;
   search = FindFirstFileA(pattern, &entry);
   free(pattern);
   if (search == INVALID_HANDLE_VALUE)
      return false;
   do
   {
      if (entry.cFileName[0] == '.')
         continue;
      if (entry.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
         found(data, entry.cFileName, FS_DIRECTORY, 0);
      else
         found(data, entry.cFileName, FS_FILE,
               whole_size(entry.nFileSizeHigh, entry.nFileSizeLow));
   } while (FindNextFileA(search, &entry));
   FindClose(search);
   return true;
}

void fs_system_directories(char **base, char **user, const char *wanted, bool in_program)
{
   char path[MAX_PATH];

   *base = NULL;
   *user = copy(get_folder(CSIDL_DESKTOPDIRECTORY, path) ? path : "", "");
   if (in_program)
   {
      DWORD length = GetModuleFileNameA(NULL, path, sizeof(path));
      char *end    = length < sizeof(path) ? strrchr(path, '\\') : NULL;

      if (end)
      {
         end[1] = '\0';
         *base  = copy(path, "");
      }
   }
   else if (wanted)
      *base = copy(wanted, "");
   if (!*base)
      *base = copy(get_folder(CSIDL_APPDATA, path) ? path : "", "\\Stella\\");
}
