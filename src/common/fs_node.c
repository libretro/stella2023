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

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

#ifdef ZIP_SUPPORT
#include <encodings/crc32.h>
#include <zip/rzip_archive.h>

#include "bankswitch.h"
#endif

#include "fs_node.h"

/* ---------------------------------------------------------------------- */
/* Texts                                                                  */
/* ---------------------------------------------------------------------- */

#define is_separator(c) ((c) == '/' || (c) == '\\')

static bool starts_with(const char *text, const char *with, size_t length)
{
   size_t i;

   for (i = 0; i < length; i++)
      if (toupper((unsigned char)text[i]) != toupper((unsigned char)with[i]))
         return false;
   return true;
}

int fs_compare_names(const char *a, const char *b)
{
   const char *a_start = a;
   const char *b_start = b;

   for (; *a && *b; a++, b++)
   {
      int left  = toupper((unsigned char)*a);
      int right = toupper((unsigned char)*b);

      if (left != right)
         return left - right;
   }
   return (int)(strlen(a) + (size_t)(a - a_start)) - (int)(strlen(b) + (size_t)(b - b_start));
}

/* Where the last part of a path begins, regardless of a separator behind it */
static size_t last_part(const char *path, size_t length)
{
   size_t i = length > 1 ? length - 1 : 0;

   /* The root has no name. */
   if (length == 1 && is_separator(*path))
      return 1;
   while (i && !is_separator(path[i - 1]))
      i--;
   return i;
}

static char *join(const char *a, size_t a_length, const char *b, size_t b_length)
{
   char *text = (char*)malloc(a_length + b_length + 1);

   if (text)
   {
      memcpy(text, a, a_length);
      memcpy(text + a_length, b, b_length);
      text[a_length + b_length] = '\0';
   }
   return text;
}

/* ---------------------------------------------------------------------- */
/* Nodes                                                                  */
/* ---------------------------------------------------------------------- */

/* The path is that of 'directory' and 'path' together, with a separator if that
   is wanted. Any of them may be in the node itself. */
static bool set_path(fs_node_t *node, const char *directory, size_t directory_length,
      const char *path, bool with_separator, const char *name)
{
   size_t path_length = strlen(path);
   size_t name_size   = strlen(name) + 1;
   size_t length      = directory_length + path_length + (with_separator ? 1 : 0);
   char *text         = (char*)malloc(length + 1 + name_size);

   if (!text)
      return false;
   memcpy(text, directory, directory_length);
   memcpy(text + directory_length, path, path_length);
   if (with_separator)
      text[length - 1] = FS_SEPARATOR;
   text[length] = '\0';
   memcpy(text + length + 1, name, name_size);

   free(node->path);
   node->path = text;
   node->name = text + length + 1;
   return true;
}

/* 'path' is a full one. */
static bool look_up(fs_node_t *node, const char *path)
{
   size_t length = strlen(path);

   node->zip_length = 0;
   node->size       = 0;
   node->kind       = (uint8_t)fs_system_look_up(path, &node->size);
   return set_path(node, path, length, "",
         node->kind == FS_DIRECTORY && length && path[length - 1] != FS_SEPARATOR,
         path + last_part(path, length));
}

void fs_node_free(fs_node_t *node)
{
   free(node->path);
   memset(node, 0, sizeof(*node));
}

bool fs_node_copy(fs_node_t *to, const fs_node_t *from)
{
   fs_node_t copy = *from;

   copy.path = copy.name = NULL;
   if (from->path && !set_path(&copy, from->path, strlen(from->path), "", false, from->name))
      return false;
   fs_node_free(to);
   *to = copy;
   return true;
}

bool fs_node_set_name(fs_node_t *node, const char *name)
{
   return node->path && set_path(node, node->path, strlen(node->path), "", false, name);
}

bool fs_node_append(fs_node_t *node, const char *name)
{
   const char *path = fs_node_path(node);
   size_t length    = strlen(path);
   char *whole;
   bool is_done;

   if (!*name)
      return true;
   if (!(whole = (char*)malloc(length + strlen(name) + 2)))
      return false;
   memcpy(whole, path, length);
   if (length && whole[length - 1] != FS_SEPARATOR)
      whole[length++] = FS_SEPARATOR;
   strcpy(whole + length, name);
   is_done = fs_node_init(node, whole);
   free(whole);
   return is_done;
}

/* ---------------------------------------------------------------------- */
/* ZIP files                                                              */
/* ---------------------------------------------------------------------- */

#ifdef ZIP_SUPPORT

#define ZIP_ENCRYPTED 1

typedef struct zip_file
{
   struct file_lend file;
   rzip_archive_t *archive;
   uint32_t count;
} zip_file_t;

/* The file may have been replaced, so it is always opened as it is now. */
static bool zip_open(zip_file_t *zip, const char *path)
{
   zip->archive = NULL;
   zip->count   = 0;
   if (!file_lend_open(&zip->file, path))
      return false;
   if (rzip_archive_open_lazy(&zip->archive, zip->file.data, zip->file.size) != RZIP_OK)
   {
      file_lend_close(&zip->file);
      return false;
   }
   zip->count = rzip_archive_num_entries(zip->archive);
   return true;
}

static void zip_close(zip_file_t *zip)
{
   /* It borrows the file. */
   rzip_archive_close(zip->archive);
   file_lend_close(&zip->file);
}

/* NULL for directories, empty files, and the ones that macOS adds */
static const rzip_entry_t *zip_entry(const zip_file_t *zip, uint32_t index)
{
   const rzip_entry_t *entry = rzip_archive_metadata(zip->archive, index);

   if (!entry || !entry->size || !entry->name[0]
         || (strlen(entry->name) >= 8 && starts_with(entry->name, "__MACOSX", 8)))
      return NULL;
   return entry;
}

/* Where the path of a ZIP file ends that comes first in 'path', or 0. What goes
   on after the extension isn't one. */
static size_t zip_path_length(const char *path, size_t from)
{
   size_t i;

   for (i = from; path[i]; i++)
      if (path[i] == '.' && toupper((unsigned char)path[i + 1]) == 'Z'
            && toupper((unsigned char)path[i + 2]) == 'I'
            && toupper((unsigned char)path[i + 3]) == 'P'
            && (!path[i + 4] || is_separator(path[i + 4])))
         return i + 4;
   return 0;
}

/* 'zip_path' is the full one. 'inside' is what goes on behind the separator, and
   is empty for the ZIP file itself. */
static bool init_zip(fs_node_t *node, const char *zip_path, const char *inside)
{
   fs_node_t found = { NULL, NULL, 0, 0, FS_NOTHING };
   const rzip_entry_t *only = NULL;
   size_t length            = strlen(zip_path);
   unsigned num_roms        = 0;
   zip_file_t zip;
   bool is_done;
   uint32_t i;

   if (zip_open(&zip, zip_path))
   {
      for (i = 0; i < zip.count; i++)
      {
         const rzip_entry_t *entry = zip_entry(&zip, i);

         if (!entry)
            continue;
         if (*inside)
         {
            if (!strcmp(entry->name, inside))
               found.size = entry->size;
         }
         else if (bankswitch_rom_extension(entry->name))
         {
            only = entry;
            num_roms++;
         }
      }
   }

   if (*inside)
      found.kind = bankswitch_rom_extension(inside) ? FS_FILE : FS_DIRECTORY;
   else if (num_roms == 1)
   {
      inside     = only->name;
      found.kind = FS_FILE;
      found.size = only->size;
   }
   else if (num_roms)
      found.kind = FS_DIRECTORY;

   found.zip_length = (uint32_t)length;
   if (*inside)
   {
      char *whole = (char*)malloc(length + strlen(inside) + 2);

      if ((is_done = whole != NULL))
      {
         memcpy(whole, zip_path, length);
         whole[length] = '/';
         strcpy(whole + length + 1, inside);
         is_done = set_path(&found, whole, strlen(whole), "", false,
               whole + last_part(whole, strlen(whole)));
         free(whole);
      }
   }
   else
      is_done = set_path(&found, zip_path, length, "", false,
            zip_path + last_part(zip_path, length));

   if (zip.archive)
      zip_close(&zip);
   if (is_done)
   {
      fs_node_free(node);
      *node = found;
   }
   return is_done;
}

static char *zip_path_of(const fs_node_t *node)
{
   return join(node->path, node->zip_length, "", 0);
}

/* What is behind the path of the ZIP file */
static const char *path_inside(const fs_node_t *node)
{
   const char *path = node->path + node->zip_length;

   return *path ? path + 1 : path;
}

/* Something begins with this path. */
static bool zip_has(const fs_node_t *node)
{
   const char *inside = path_inside(node);
   size_t length      = strlen(inside);
   char *zip_path     = zip_path_of(node);
   bool is_found      = false;
   zip_file_t zip;
   uint32_t i;

   if (zip_path && zip_open(&zip, zip_path))
   {
      for (i = 0; i < zip.count && !is_found; i++)
      {
         const rzip_entry_t *entry = zip_entry(&zip, i);

         is_found = entry && strlen(entry->name) >= length
               && starts_with(entry->name, inside, length);
      }
      zip_close(&zip);
   }
   free(zip_path);
   return is_found;
}

static const char *zip_read(const fs_node_t *node, fs_data_t *data)
{
   const rzip_entry_t *entry;
   const char *error = NULL;
   char *zip_path    = zip_path_of(node);
   zip_file_t zip;
   int index;

   if (!zip_path || !zip_open(&zip, zip_path))
   {
      free(zip_path);
      return "ZIP file contains errors/not found";
   }
   free(zip_path);

   if ((index = rzip_archive_find(zip.archive, path_inside(node))) < 0
         || !(entry = rzip_archive_entry(zip.archive, (uint32_t)index)) || !entry->size)
      error = "File not found/readable";
   else if (entry->flags & ZIP_ENCRYPTED)
      error = "ZIP UNSUPPORTED";
   else if (entry->size > (size_t)-1)
      error = "ZIP OUT_OF_MEMORY";
   else if ((data->data = rzip_archive_entry_view(zip.archive, (uint32_t)index, &data->size)))
   {
      /* It isn't compressed, so the ZIP file itself is lent. */
      if (encoding_crc32(0, data->data, data->size) != entry->crc)
         error = "ZIP DECOMPRESS_ERROR";
      else
      {
         data->file = zip.file;
         memset(&zip.file, 0, sizeof(zip.file));
      }
   }
   else if (!(data->owned = malloc((size_t)entry->size)))
      error = "ZIP OUT_OF_MEMORY";
   else
   {
      data->data = (const uint8_t*)data->owned;
      switch (rzip_archive_extract_into(zip.archive, (uint32_t)index, (uint8_t*)data->owned,
               (size_t)entry->size, &data->size))
      {
         case RZIP_OK:                                                  break;
         case RZIP_ERROR_MEM:          error = "ZIP OUT_OF_MEMORY";     break;
         case RZIP_ERROR_UNSUPPORTED:  error = "ZIP UNSUPPORTED";       break;
         case RZIP_ERROR_CRC:          error = "ZIP DECOMPRESS_ERROR";  break;
         default:                      error = "ZIP FILE_CORRUPT";      break;
      }
   }
   zip_close(&zip);
   return error;
}

#endif /* ZIP_SUPPORT */

/* ---------------------------------------------------------------------- */

bool fs_node_init(fs_node_t *node, const char *path)
{
   char *full;
   bool is_done;

#ifdef ZIP_SUPPORT
   size_t end = 0;

   while ((end = zip_path_length(path, end)))
   {
      char *zip_path = join(path, end, "", 0);
      uint64_t size;

      full = zip_path ? fs_system_full_path(zip_path) : NULL;
      free(zip_path);
      if (!full)
         return false;
      /* A directory may be called like that, too. */
      if (fs_system_look_up(full, &size) != FS_DIRECTORY)
      {
         is_done = init_zip(node, full, path[end] ? path + end + 1 : "");
         free(full);
         return is_done;
      }
      free(full);
   }
#endif

   if (!(full = fs_system_full_path(path)))
      return false;
   is_done = look_up(node, full);
   free(full);
   return is_done;
}

bool fs_node_exists(const fs_node_t *node)
{
   if (!node->path || node->kind == FS_DRIVES)
      return false;
#ifdef ZIP_SUPPORT
   if (node->zip_length)
      return zip_has(node);
#endif
   return fs_system_can_access(node->path, 0);
}

bool fs_node_is_readable(const fs_node_t *node)
{
   if (!node->path || node->kind == FS_DRIVES)
      return false;
#ifdef ZIP_SUPPORT
   if (node->zip_length)
   {
      char *zip_path = zip_path_of(node);
      bool can       = zip_path && fs_system_can_access(zip_path, 4);

      free(zip_path);
      return can;
   }
#endif
   return fs_system_can_access(node->path, 4);
}

bool fs_node_is_writable(const fs_node_t *node)
{
   return node->path && !node->zip_length && node->kind != FS_DRIVES
         && fs_system_can_access(node->path, 2);
}

uint64_t fs_node_size(const fs_node_t *node)
{
   uint64_t size = node->size;

   if (!size && node->kind == FS_FILE && !node->zip_length)
      fs_system_look_up(node->path, &size);
   return size;
}

bool fs_node_has_parent(const fs_node_t *node)
{
   return node->path && node->path[0]
         && (node->zip_length || !fs_system_is_root(node->path));
}

bool fs_node_parent(const fs_node_t *node, fs_node_t *parent)
{
   char *path;
   size_t end;
   bool is_done;

   if (!fs_node_has_parent(node))
      return node == parent || fs_node_copy(parent, node);

#ifdef _WIN32
   /* Above a drive are all drives. */
   if (strlen(node->path) <= 3)
   {
      parent->kind       = FS_DRIVES;
      parent->size       = 0;
      parent->zip_length = 0;
      return set_path(parent, "", 0, "", false, "");
   }
#endif

   end = last_part(node->path, strlen(node->path));
   /* Within a ZIP file, a directory has no separator. */
   if (node->zip_length && end > node->zip_length)
      end--;
   if (!(path = join(node->path, end, "", 0)))
      return false;
   is_done = fs_node_init(parent, path);
   free(path);
   return is_done;
}

bool fs_node_make_directory(fs_node_t *node)
{
   char *path;
   bool is_done;

   if (!node->path || node->zip_length || node->kind == FS_DRIVES || fs_node_exists(node)
         || !fs_system_make_directory(node->path))
      return false;
   if (!(path = fs_system_full_path(node->path)))
      return false;
   is_done = look_up(node, path) && node->kind == FS_DIRECTORY;
   free(path);
   return is_done;
}

bool fs_node_rename(fs_node_t *node, const char *new_path)
{
   char *path;
   bool is_done;

   if (!node->path || node->zip_length || !fs_node_exists(node)
         || !fs_system_rename(node->path, new_path))
      return false;
   if (!(path = fs_system_full_path(new_path)))
      return false;
   is_done = look_up(node, path) && node->kind != FS_NOTHING;
   free(path);
   return is_done;
}

/* ---------------------------------------------------------------------- */

char *fs_node_short_path(const fs_node_t *node)
{
   const char *home = fs_system_home();
   const char *path = fs_node_path(node);
   size_t length    = home ? strlen(home) : 0;

   if (length && strlen(path) >= length && starts_with(path, home, length))
   {
      static const char start[2] = { '~', FS_SEPARATOR };

      path += length;
      return join(start, *path == FS_SEPARATOR ? 1 : 2, path, strlen(path));
   }
   return join(path, strlen(path), "", 0);
}

static char *with_extension(const char *text, const char *extension)
{
   const char *dot = strrchr(text, '.');

   return join(text, dot ? (size_t)(dot - text) : strlen(text), extension, strlen(extension));
}

char *fs_node_path_with(const fs_node_t *node, const char *extension)
{
   return node->path ? with_extension(node->path, extension) : join("", 0, "", 0);
}

char *fs_node_name_with(const fs_node_t *node, const char *extension)
{
   const char *name = fs_node_name(node);
   const char *end;

   if (!node->path)
      return join("", 0, "", 0);
   /* The name of a directory may end with a separator, and is nothing then. */
   for (end = name + strlen(name); end > name && !is_separator(end[-1]); end--);
   return with_extension(end, extension);
}

/* ---------------------------------------------------------------------- */

const char *fs_node_open(const fs_node_t *node, fs_data_t *data, size_t limit)
{
   const char *error = NULL;

   memset(data, 0, sizeof(*data));
   if (!fs_node_is_readable(node))
      return "File not found/readable";

#ifdef ZIP_SUPPORT
   if (node->zip_length)
      error = zip_read(node, data);
   else
#endif
   if (limit ? file_lend_open_part(&data->file, node->path, limit)
             : file_lend_open(&data->file, node->path))
   {
      data->data = data->file.data;
      data->size = data->file.size;
   }
   else
      error = "File open/read error";

   if (!error && !data->size)
      error = "Zero-byte file";
   if (error)
      fs_data_close(data);
   return error;
}

void fs_data_close(fs_data_t *data)
{
   file_lend_close(&data->file);
   free(data->owned);
   memset(data, 0, sizeof(*data));
}

/* ---------------------------------------------------------------------- */
/* Lists                                                                  */
/* ---------------------------------------------------------------------- */

typedef struct listing
{
   const fs_node_t *directory;
   fs_list_t *list;
   const fs_filter_t *filter;
   unsigned flags;
   bool has_failed;           /* no memory, or cancelled */
} listing_t;

static fs_node_t *add_node(fs_list_t *list)
{
   if (list->count == list->capacity)
   {
      size_t capacity = list->capacity ? list->capacity * 2 : 64;
      fs_node_t *nodes;

      if (!(nodes = (fs_node_t*)realloc(list->nodes, capacity * sizeof(*nodes))))
         return NULL;
      list->nodes    = nodes;
      list->capacity = capacity;
   }
   memset(&list->nodes[list->count], 0, sizeof(*list->nodes));
   return &list->nodes[list->count++];
}

void fs_list_free(fs_list_t *list)
{
   size_t i;

   for (i = 0; i < list->count; i++)
      free(list->nodes[i].path);
   free(list->nodes);
   memset(list, 0, sizeof(*list));
}

static bool is_cancelled(listing_t *listing)
{
   const fs_filter_t *filter = listing->filter;

   if (!listing->has_failed && filter && filter->is_cancelled
         && filter->is_cancelled(filter->data))
      listing->has_failed = true;
   return listing->has_failed;
}

/* A ZIP file is where the other files are, even if it can be opened like a
   directory. */
static bool sorts_as_directory(const fs_node_t *node)
{
   return node->kind >= FS_DIRECTORY && !(node->zip_length && !node->path[node->zip_length]);
}

static int compare_nodes(const void *left, const void *right)
{
   const fs_node_t *a = (const fs_node_t*)left;
   const fs_node_t *b = (const fs_node_t*)right;
   int order          = (int)sorts_as_directory(b) - (int)sorts_as_directory(a);

   if (!order)
      order = fs_compare_names(a->name, b->name);
   return order ? order : strcmp(a->path, b->path);
}

/* Takes back what was added last, if it isn't wanted. */
static void filter_last(listing_t *listing)
{
   const fs_filter_t *filter = listing->filter;
   fs_list_t *list           = listing->list;

   if (filter && filter->wants
         && !filter->wants(filter->data, &list->nodes[list->count - 1]))
      free(list->nodes[--list->count].path);
}

static void found_on_disk(void *data, const char *name, enum fs_kind kind, uint64_t size)
{
   listing_t *listing         = (listing_t*)data;
   const fs_node_t *directory = listing->directory;
   fs_node_t *node;
   size_t length;

   if (listing->has_failed || kind == FS_NOTHING)
      return;
   if (kind == FS_FILE && !(listing->flags & FS_LIST_FILES))
      return;
   if (kind == FS_DIRECTORY && !(listing->flags & (FS_LIST_DIRECTORIES | FS_LIST_DEEP)))
      return;

   if (!(node = add_node(listing->list)))
   {
      listing->has_failed = true;
      return;
   }
   node->kind = (uint8_t)kind;
   node->size = size;
   length     = strlen(directory->path);
   if (directory->kind == FS_DRIVES)
   {
      char letter[2];

      letter[0] = name[0];
      letter[1] = '\0';
      listing->has_failed = !set_path(node, name, strlen(name), "", false, letter);
   }
   else
      listing->has_failed = !set_path(node, directory->path, length, name,
            kind == FS_DIRECTORY, name);

#ifdef ZIP_SUPPORT
   length = strlen(name);
   if (!listing->has_failed && kind == FS_FILE && length >= 4
         && starts_with(name + length - 4, ".zip", 4))
   {
      char *zip_path = join(node->path, strlen(node->path), "", 0);

      listing->has_failed = !zip_path || !init_zip(node, zip_path, "");
      free(zip_path);
   }
#endif
}

#ifdef ZIP_SUPPORT
static void list_zip(listing_t *listing)
{
   const fs_node_t *directory = listing->directory;
   fs_list_t *list            = listing->list;
   const char *inside         = path_inside(directory);
   size_t length              = strlen(inside);
   char *zip_path             = zip_path_of(directory);
   size_t first_directory;
   zip_file_t zip;
   uint32_t i;
   int pass;

   if (!zip_path || !zip_open(&zip, zip_path))
   {
      free(zip_path);
      listing->has_failed = true;
      return;
   }

   /* The files, and then the directories, each of which can be the beginning of
      many names. */
   first_directory = list->count;
   for (pass = 0; pass < 2; pass++)
   {
      for (i = 0; i < zip.count && !listing->has_failed; i++)
      {
         const rzip_entry_t *entry = zip_entry(&zip, i);
         const char *name;
         size_t end;
         size_t j;
         fs_node_t *node;

         if (!entry || strlen(entry->name) <= length || !starts_with(entry->name, inside, length)
               || (length && !is_separator(entry->name[length])))
            continue;
         name = entry->name + (length ? length + 1 : 0);
         end  = strcspn(name, "/\\");
         if ((name[end] != '\0') != (pass == 1) || !end)
            continue;

         if (pass)
         {
            size_t path_length = strlen(zip_path) + 1 + (size_t)(name - entry->name) + end;

            for (j = first_directory; j < list->count; j++)
               if (strlen(list->nodes[j].path) == path_length
                     && !strncmp(list->nodes[j].name, name, end))
                  break;
            if (j < list->count)
               continue;
         }

         if (!(node = add_node(list)))
            listing->has_failed = true;
         else
         {
            char *whole = join(entry->name, (size_t)(name - entry->name) + end, "", 0);
            char *path  = whole ? (char*)malloc(strlen(zip_path) + strlen(whole) + 2) : NULL;

            if (path)
            {
               strcpy(path, zip_path);
               strcat(path, "/");
               strcat(path, whole);
               listing->has_failed = !set_path(node, path, strlen(path), "", false,
                     whole + (name - entry->name));
               node->kind       = pass ? FS_DIRECTORY : FS_FILE;
               node->size       = pass ? 0 : entry->size;
               node->zip_length = directory->zip_length;
            }
            else
               listing->has_failed = true;
            free(path);
            free(whole);
         }
      }
      if (!pass)
         first_directory = list->count;
   }
   zip_close(&zip);
   free(zip_path);
}
#endif

/* Adds what is in a directory to the list. */
static bool list_directory(listing_t *listing)
{
   fs_list_t *list     = listing->list;
   fs_list_t found     = { NULL, 0, 0 };
   bool is_listed      = true;
   size_t i;

   listing->list = &found;
#ifdef ZIP_SUPPORT
   if (listing->directory->zip_length)
      list_zip(listing);
   else
#endif
      is_listed = fs_system_list(listing->directory->path,
            listing->directory->kind == FS_DRIVES, listing, found_on_disk);
   listing->list = list;

   if (is_listed && !(listing->flags & FS_LIST_DEEP) && !is_cancelled(listing) && found.count)
      qsort(found.nodes, found.count, sizeof(*found.nodes), compare_nodes);

   for (i = 0; i < found.count && is_listed && !is_cancelled(listing); i++)
   {
      fs_node_t *node = &found.nodes[i];

      if ((listing->flags & FS_LIST_DEEP) && sorts_as_directory(node))
      {
         const fs_node_t *directory = listing->directory;

         listing->directory = node;
         /* One that can't be read is as if it was empty. */
         list_directory(listing);
         listing->directory = directory;
      }
      else
      {
         fs_node_t *added = add_node(list);

         if (!added)
         {
            listing->has_failed = true;
            break;
         }
         *added = *node;
         memset(node, 0, sizeof(*node));
         filter_last(listing);
      }
   }
   fs_list_free(&found);
   return is_listed && !listing->has_failed;
}

bool fs_node_list(const fs_node_t *node, fs_list_t *list, unsigned flags,
      const fs_filter_t *filter)
{
   listing_t listing;

   if (!node->path || !fs_node_is_directory(node))
      return false;

   listing.directory  = node;
   listing.list       = list;
   listing.filter     = filter;
   listing.flags      = flags;
   listing.has_failed = false;

   if ((flags & FS_LIST_PARENT) && (flags & FS_LIST_DIRECTORIES) && fs_node_has_parent(node))
   {
      fs_node_t *parent = add_node(list);

      if (!parent || !fs_node_parent(node, parent) || !fs_node_set_name(parent, ".."))
         return false;
   }
   if (!list_directory(&listing))
      return false;
   if ((flags & FS_LIST_DEEP) && list->count)
      qsort(list->nodes, list->count, sizeof(*list->nodes), compare_nodes);
   return true;
}
