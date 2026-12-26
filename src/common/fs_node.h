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

#ifndef FS_NODE_H
#define FS_NODE_H

#include <stddef.h>
#include <stdint.h>

#include <boolean.h>
#include <retro_common_api.h>

#include "file_lend.h"

RETRO_BEGIN_DECLS

/**
  Files and directories, on the disk as well as in ZIP files.

  A ZIP file with several ROMs is like a directory. One with a single ROM
  is like that ROM, and has the path of it. All paths of files in there are
  that of the ZIP file, a '/' and the name.
*/

#ifdef _WIN32
#define FS_SEPARATOR '\\'
#else
#define FS_SEPARATOR '/'
#endif

enum fs_kind
{
   FS_NOTHING,                /* there is nothing, or nothing of use */
   FS_FILE,
   FS_DIRECTORY,
   FS_DRIVES                  /* the list of all drives, where there are some */
};

/* All zero is a node without a path. */
typedef struct fs_node
{
   char *path;                /* of a directory, it ends with a separator */
   char *name;                /* to be shown; in the same memory */
   uint64_t size;             /* of a file in a list, 0 if it isn't known yet */
   uint32_t zip_length;       /* of the path of the ZIP file this is in, or 0 */
   uint8_t kind;
} fs_node_t;

#define fs_node_path(node)         ((node)->path ? (node)->path : "")
#define fs_node_name(node)         ((node)->path ? (node)->name : "")
#define fs_node_is_file(node)      ((node)->kind == FS_FILE)
#define fs_node_is_directory(node) ((node)->kind >= FS_DIRECTORY)

/* All of these that return a bool say whether it has worked. */

/* An empty path, or a '~' at its beginning, is the home directory. */
bool fs_node_init(fs_node_t *node, const char *path);
void fs_node_free(fs_node_t *node);
bool fs_node_copy(fs_node_t *to, const fs_node_t *from);
/* 'name' within this directory */
bool fs_node_append(fs_node_t *node, const char *name);
bool fs_node_set_name(fs_node_t *node, const char *name);

bool fs_node_exists(const fs_node_t *node);
bool fs_node_is_readable(const fs_node_t *node);
bool fs_node_is_writable(const fs_node_t *node);
uint64_t fs_node_size(const fs_node_t *node);

bool fs_node_has_parent(const fs_node_t *node);
/* The node itself if it has none */
bool fs_node_parent(const fs_node_t *node, fs_node_t *parent);

/* These are for the disk only. */
bool fs_node_make_directory(fs_node_t *node);
bool fs_node_rename(fs_node_t *node, const char *path);

/* With a '~' for the home directory; to be freed */
char *fs_node_short_path(const fs_node_t *node);
/* With 'extension' (which has a dot) instead of the one there is; to be freed */
char *fs_node_path_with(const fs_node_t *node, const char *extension);
char *fs_node_name_with(const fs_node_t *node, const char *extension);

/**
  What is in a file. It is lent from the file where that is possible, and
  otherwise read into memory.
*/
typedef struct fs_data
{
   const uint8_t *data;
   size_t size;
   struct file_lend file;
   void *owned;
} fs_data_t;

/* With a 'limit' other than 0, not more than these are read. Returns NULL, or
   what went wrong. An empty file can't be opened either. */
const char *fs_node_open(const fs_node_t *node, fs_data_t *data, size_t limit);
void fs_data_close(fs_data_t *data);

/**
  What is in a directory
*/
typedef struct fs_list
{
   fs_node_t *nodes;
   size_t count;
   size_t capacity;
} fs_list_t;

#define FS_LIST_FILES       1
#define FS_LIST_DIRECTORIES 2
#define FS_LIST_ALL         (FS_LIST_FILES | FS_LIST_DIRECTORIES)
#define FS_LIST_DEEP        4    /* all that is in the directories, not these */
#define FS_LIST_PARENT      8    /* as "..", if directories are wanted */

/* Both functions may be NULL. */
typedef struct fs_filter
{
   void *data;
   bool (*wants)(void *data, const fs_node_t *node);
   bool (*is_cancelled)(void *data);
} fs_filter_t;

/* Sorted by name, with the directories first. The list has to be empty, and is
   to be freed in any case. False if this is no directory, or if cancelled. */
bool fs_node_list(const fs_node_t *node, fs_list_t *list, unsigned flags,
      const fs_filter_t *filter);
void fs_list_free(fs_list_t *list);

/* Less than 0, 0 or more, regardless of the case */
int fs_compare_names(const char *a, const char *b);

/* ---------------------------------------------------------------------- */
/* What differs between the systems, in fs_unix.c and fs_windows.c        */
/* ---------------------------------------------------------------------- */

/* Without a separator at the end; NULL if there is none. Lent. */
const char *fs_system_home(void);
/* Absolute if it isn't, with '~' replaced; to be freed */
char *fs_system_full_path(const char *path);
enum fs_kind fs_system_look_up(const char *path, uint64_t *size);
/* 0 for its existence, 4 to read and 2 to write it */
bool fs_system_can_access(const char *path, int mode);
bool fs_system_make_directory(const char *path);
bool fs_system_rename(const char *path, const char *new_path);
/* Whether there is nothing above */
bool fs_system_is_root(const char *path);
/* Tells of all that is in a directory, but for names with a dot in front. For
   FS_DRIVES, it is told of the drives. */
bool fs_system_list(const char *directory, bool of_drives, void *data,
      void (*found)(void *data, const char *name, enum fs_kind kind, uint64_t size));

/* The directory for the files of Stella, and the one that is offered to the user
   for his own; both to be freed. 'wanted' is an option that replaces the first
   one, or NULL, and 'in_program' wants that of the program. Not all systems
   have these. */
void fs_system_directories(char **base, char **user, const char *wanted, bool in_program);

RETRO_END_DECLS

#endif /* FS_NODE_H */
