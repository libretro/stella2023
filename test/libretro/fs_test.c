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
  Checks files, directories and ZIP files, and what is read from a ROM file.
  It works in a new directory in /tmp.

  Build and run, from the top of the tree:

    cc -std=c89 -D_GNU_SOURCE -DZIP_SUPPORT -DHAVE_MMAP -Isrc/emucore \
       -Isrc/common -Ilibretro-common/include test/libretro/fs_test.c \
       src/common/fs_node.c src/os/unix/fs_unix.c src/common/file_lend.c \
       src/common/rom_file.c src/common/logger.c src/emucore/bankswitch.c \
       src/emucore/rom_detect.c src/emucore/controller_type.c \
       src/emucore/md5_text.c src/emucore/properties.c \
       src/emucore/serializer.c src/emucore/def_props.c libretro-common/formats/zip/rzip_archive.c \
       libretro-common/encodings/encoding_deflate.c \
       libretro-common/encodings/encoding_crc32.c \
       libretro-common/encodings/encoding_utf.c \
       libretro-common/file/file_path.c libretro-common/file/file_path_io.c \
       libretro-common/features/features_cpu.c \
       libretro-common/streams/file_stream.c \
       libretro-common/streams/interface_stream.c \
       libretro-common/streams/memory_stream.c \
       libretro-common/vfs/vfs_implementation.c \
       libretro-common/string/stdstring.c libretro-common/string/rstrtod.c \
       libretro-common/compat/compat_strl.c \
       libretro-common/compat/compat_posix_string.c \
       libretro-common/compat/compat_strcasestr.c \
       libretro-common/compat/fopen_utf8.c libretro-common/time/rtime.c \
       libretro-common/utils/md5.c -o fs_test \
       && ./fs_test
*/
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include <encodings/crc32.h>

#include "md5_text.h"
#include "rom_file.h"

static int failures;
static char top[64] = "/tmp/fs_test_XXXXXX";

static void check(bool ok, const char *what)
{
   if (ok)
      return;
   printf("FAILED: %s\n", what);
   failures++;
}

static const char *in_top(const char *name)
{
   static char path[512];

   sprintf(path, "%s/%s", top, name);
   return path;
}

static void write_file(const char *name, const void *data, size_t size)
{
   FILE *file = fopen(in_top(name), "wb");

   check(file && fwrite(data, 1, size, file) == size && !fclose(file), "a file can be written");
}

/* ---------------------------------------------------------------------- */
/* ZIP files, of which nothing is compressed                              */
/* ---------------------------------------------------------------------- */

static uint8_t zip[65536];
static size_t zip_size;
static uint8_t directory[4096];
static size_t directory_size;
static unsigned zip_count;

static void put(uint8_t *to, size_t *at, uint32_t value, int bytes)
{
   for (; bytes--; value >>= 8)
      to[(*at)++] = (uint8_t)value;
}

static void put_text(uint8_t *to, size_t *at, const char *text)
{
   memcpy(to + *at, text, strlen(text));
   *at += strlen(text);
}

static void zip_add(const char *name, const void *data, size_t size)
{
   uint32_t offset = (uint32_t)zip_size;
   uint32_t crc    = encoding_crc32(0, (const uint8_t*)data, size);
   int pass;

   for (pass = 0; pass < 2; pass++)
   {
      uint8_t *to = pass ? directory : zip;
      size_t *at  = pass ? &directory_size : &zip_size;

      put(to, at, pass ? 0x02014b50 : 0x04034b50, 4);
      if (pass)
         put(to, at, 20, 2);
      put(to, at, 20, 2);
      put(to, at, 0, 4);
      put(to, at, 0x5a210000, 4);
      put(to, at, crc, 4);
      put(to, at, (uint32_t)size, 4);
      put(to, at, (uint32_t)size, 4);
      put(to, at, (uint32_t)strlen(name), 2);
      put(to, at, 0, 2);
      if (pass)
      {
         put(to, at, 0, 4);
         put(to, at, 0, 2);
         put(to, at, 0, 4);
         put(to, at, offset, 4);
      }
      put_text(to, at, name);
      if (!pass)
      {
         memcpy(to + *at, data, size);
         *at += size;
      }
   }
   zip_count++;
}

static void zip_write(const char *name)
{
   uint32_t offset = (uint32_t)zip_size;

   memcpy(zip + zip_size, directory, directory_size);
   zip_size += directory_size;
   put(zip, &zip_size, 0x06054b50, 4);
   put(zip, &zip_size, 0, 4);
   put(zip, &zip_size, zip_count, 2);
   put(zip, &zip_size, zip_count, 2);
   put(zip, &zip_size, (uint32_t)directory_size, 4);
   put(zip, &zip_size, offset, 4);
   put(zip, &zip_size, 0, 2);
   write_file(name, zip, zip_size);
   zip_size = directory_size = zip_count = 0;
}

/* ---------------------------------------------------------------------- */

static void make_files(void)
{
   static uint8_t rom[4096];
   static uint8_t large[600 * 1024];

   check(mkdtemp(top) != NULL, "a directory can be made");
   memset(rom, 0xea, sizeof(rom));
   write_file("b.bin", rom, 4096);
   write_file("A.a26", rom, 2048);
   write_file("large.bin", large, sizeof(large));
   write_file("empty.bin", "", 0);
   write_file("text.txt", "text", 4);
   write_file(".hidden.bin", rom, 4096);
   check(!mkdir(in_top("dir"), 0777) && !mkdir(in_top("dir/deep"), 0777)
         && !mkdir(in_top("real.zip"), 0777), "directories can be made");
   write_file("dir/c.bin", rom, 4096);
   write_file("dir/deep/d.bin", rom, 4096);
   write_file("real.zip/in it.bin", rom, 4096);
   check(!symlink("dir", in_top("link")) && !symlink("nothing", in_top("dead.bin")),
         "links can be made");

   zip_add("One.bin", rom, 4096);
   zip_add("__MACOSX/._One.bin", "resource", 8);
   zip_add("readme.txt", "text", 4);
   zip_write("single.zip");

   zip_add("z.bin", rom, 4096);
   zip_add("Dir/one.bin", rom, 2048);
   zip_add("Dir/more/two.bin", rom, 1024);
   zip_add("Dir2/three.bin", rom, 4096);
   zip_add("notes.txt", "text", 4);
   zip_write("many.ZIP");

   zip_add("notes.txt", "text", 4);
   zip_write("none.zip");
   write_file("broken.zip", "PK no zip", 9);
}

static void check_paths(void)
{
   fs_node_t node = { NULL, NULL, 0, 0, FS_NOTHING };
   fs_node_t other = { NULL, NULL, 0, 0, FS_NOTHING };
   char *text;

   check(!fs_node_exists(&node) && !*fs_node_path(&node) && !fs_node_has_parent(&node),
         "nothing is nothing");

   setenv("HOME", top, 1);
   check(fs_node_init(&node, "~/b.bin") && !strcmp(node.path, in_top("b.bin"))
         && !strcmp(node.name, "b.bin") && fs_node_is_file(&node) && fs_node_exists(&node)
         && fs_node_size(&node) == 4096, "a file in the home directory");
   text = fs_node_short_path(&node);
   check(text && !strcmp(text, "~/b.bin"), "its short path");
   free(text);
   text = fs_node_path_with(&node, ".pro");
   check(text && !strcmp(text, in_top("b.pro")), "another extension");
   free(text);
   text = fs_node_name_with(&node, "");
   check(text && !strcmp(text, "b"), "a name without extension");
   free(text);

   check(fs_node_parent(&node, &other) && fs_node_is_directory(&other)
         && !strcmp(other.path, in_top("")) && fs_node_append(&other, "dir")
         && !strcmp(other.path, in_top("dir/")) && !strcmp(other.name, "dir")
         && fs_node_append(&other, "c.bin") && fs_node_is_file(&other), "up and down");
   check(fs_node_copy(&node, &other) && !strcmp(node.path, other.path)
         && node.path != other.path && fs_node_set_name(&node, "..")
         && !strcmp(node.name, "..") && !strcmp(node.path, other.path), "a copy, and a name");

   check(fs_node_init(&node, "/") && !fs_node_has_parent(&node) && !*node.name
         && fs_node_parent(&node, &other) && !strcmp(other.path, "/"), "the root");
   check(fs_node_init(&node, in_top("no such.bin")) && !fs_node_exists(&node)
         && !fs_node_is_file(&node) && !fs_node_is_directory(&node), "what isn't there");

   check(fs_node_init(&node, in_top("new")) && fs_node_make_directory(&node)
         && fs_node_is_directory(&node) && !strcmp(node.path, in_top("new/"))
         && !fs_node_make_directory(&node) && fs_node_is_writable(&node), "a new directory");
   check(fs_node_rename(&node, in_top("renamed")) && !strcmp(node.path, in_top("renamed/"))
         && !rmdir(in_top("renamed")), "another name");
   fs_node_free(&node);
   fs_node_free(&other);
}

static void check_zip_paths(void)
{
   fs_node_t node = { NULL, NULL, 0, 0, FS_NOTHING };
   fs_node_t parent = { NULL, NULL, 0, 0, FS_NOTHING };

   check(fs_node_init(&node, in_top("single.zip")) && fs_node_is_file(&node)
         && !strcmp(node.path, in_top("single.zip/One.bin")) && !strcmp(node.name, "One.bin")
         && fs_node_size(&node) == 4096 && fs_node_exists(&node) && fs_node_is_readable(&node)
         && !fs_node_is_writable(&node), "a single ROM in a ZIP file");
   check(fs_node_init(&node, in_top("many.ZIP")) && fs_node_is_directory(&node)
         && !strcmp(node.path, in_top("many.ZIP")) && fs_node_parent(&node, &parent)
         && !strcmp(parent.path, in_top("")), "several of them");
   check(fs_node_init(&node, in_top("many.ZIP/Dir/more/two.bin")) && fs_node_is_file(&node)
         && fs_node_size(&node) == 1024 && fs_node_parent(&node, &parent)
         && !strcmp(parent.path, in_top("many.ZIP/Dir/more")) && fs_node_is_directory(&parent)
         && fs_node_exists(&parent) && fs_node_parent(&parent, &parent)
         && fs_node_parent(&parent, &parent) && !strcmp(parent.path, in_top("many.ZIP")),
         "the directories in there");
   check(fs_node_init(&node, in_top("many.ZIP/no.bin")) && !fs_node_exists(&node),
         "what isn't in a ZIP file");
   check(fs_node_init(&node, in_top("none.zip")) && !fs_node_is_file(&node)
         && !fs_node_is_directory(&node), "a ZIP file without ROMs");
   check(fs_node_init(&node, in_top("broken.zip")) && !fs_node_is_file(&node)
         && !fs_node_is_directory(&node) && !fs_node_exists(&node), "one that isn't one");
   check(fs_node_init(&node, in_top("real.zip/in it.bin")) && fs_node_is_file(&node)
         && !node.zip_length && fs_node_exists(&node), "a directory with that name");
   fs_node_free(&node);
   fs_node_free(&parent);
}

static bool is_rom(void *data, const fs_node_t *node)
{
   (*(int*)data)++;
   return fs_node_is_directory(node) || strstr(node->path, ".bin") || strstr(node->path, ".a26");
}

static bool after_two(void *data)
{
   return *(int*)data >= 2;
}

/* The names, with a '/' behind those that can be opened */
static void check_list(const char *path, unsigned flags, const char *wanted, const char *what)
{
   fs_node_t node = { NULL, NULL, 0, 0, FS_NOTHING };
   fs_list_t list = { NULL, 0, 0 };
   char text[1024];
   fs_filter_t filter;
   int calls = 0;
   size_t i;

   filter.data         = &calls;
   filter.wants        = is_rom;
   filter.is_cancelled = NULL;
   text[0]             = '\0';
   check(fs_node_init(&node, in_top(path)) && fs_node_list(&node, &list, flags, &filter), what);
   for (i = 0; i < list.count; i++)
   {
      strcat(text, list.nodes[i].name);
      strcat(text, fs_node_is_directory(&list.nodes[i]) ? "/ " : " ");
   }
   if (strcmp(text, wanted))
      printf("  is \"%s\"\n", text);
   check(!strcmp(text, wanted), what);
   fs_list_free(&list);
   fs_node_free(&node);
}

static void check_lists(void)
{
   fs_node_t node = { NULL, NULL, 0, 0, FS_NOTHING };
   fs_list_t list = { NULL, 0, 0 };
   fs_filter_t filter;
   int calls = 0;

   check_list("", FS_LIST_ALL | FS_LIST_PARENT, "../ dir/ link/ real.zip/ A.a26 b.bin empty.bin "
         "large.bin many.ZIP/ One.bin ", "all files and directories");
   check_list("", FS_LIST_DIRECTORIES, "dir/ link/ real.zip/ ", "only directories");
   check_list("", FS_LIST_FILES | FS_LIST_PARENT,
         "A.a26 b.bin empty.bin large.bin many.ZIP/ One.bin ", "only files");
   check_list("", FS_LIST_ALL | FS_LIST_DEEP | FS_LIST_PARENT, "../ A.a26 b.bin c.bin c.bin d.bin "
         "d.bin empty.bin in it.bin large.bin many.ZIP/ One.bin ", "all that is below");
   check_list("many.ZIP", FS_LIST_ALL | FS_LIST_PARENT, "../ Dir/ Dir2/ z.bin ", "a ZIP file");
   check_list("many.ZIP/Dir", FS_LIST_ALL, "more/ one.bin ", "a directory in it");
   check_list("many.ZIP", FS_LIST_ALL | FS_LIST_DEEP, "one.bin three.bin two.bin z.bin ",
         "all in it");

   filter.data         = &calls;
   filter.wants        = is_rom;
   filter.is_cancelled = after_two;
   check(fs_node_init(&node, top) && !fs_node_list(&node, &list, FS_LIST_ALL, &filter)
         && list.count <= 2, "it can be cancelled");
   fs_list_free(&list);
   check(fs_node_init(&node, in_top("b.bin")) && !fs_node_list(&node, &list, FS_LIST_ALL, NULL),
         "a file has no list");
   fs_node_free(&node);
}

static void check_open(const char *path, const char *wanted_error, size_t size)
{
   fs_node_t node = { NULL, NULL, 0, 0, FS_NOTHING };
   fs_data_t rom;
   const char *error;

   check(fs_node_init(&node, in_top(path)), path);
   error = rom_file_open(&node, &rom);
   if (wanted_error)
      check(error && !strcmp(error, wanted_error) && !rom.data, path);
   else
   {
      char md5[MD5_TEXT_SIZE], same[MD5_TEXT_SIZE];

      check(!error && rom.size == size && rom.data[0] == 0xea && rom.data[size - 1] == 0xea, path);
      if (!error)
      {
         md5_text(rom.data, rom.size, md5);
         rom_file_md5(&node, same);
         check(!strcmp(md5, same), "its MD5");
      }
   }
   fs_data_close(&rom);
   fs_node_free(&node);
}

static void check_roms(void)
{
   static const char text[] = "\"Cart.MD5\" \"00112233445566778899aabbccddeeff\"\n"
         "\"Cart.Name\" \"Found\"\n\"\"\n";
   fs_node_t node = { NULL, NULL, 0, 0, FS_NOTHING };
   properties_set_t known;
   properties_t properties;
   fs_data_t data;

   check_open("b.bin", NULL, 4096);
   check_open("single.zip", NULL, 4096);
   check_open("many.ZIP/Dir/one.bin", NULL, 2048);
   check_open("large.bin", "ROM file too large", 0);
   check_open("empty.bin", "Zero-byte file", 0);
   check_open("text.txt", "Unrecognized ROM file type", 0);
   check_open("no.bin", "Unrecognized ROM file type", 0);
   check_open("many.ZIP", "Unrecognized ROM file type", 0);
   check_open("many.ZIP/no.bin", "File not found/readable", 0);

   check(fs_node_init(&node, in_top("b.bin")) && !fs_node_open(&node, &data, 100)
         && data.size == 100, "only the beginning of a file");
   fs_data_close(&data);

   write_file("b.pro", text, sizeof(text) - 1);
   properties_set_init(&known);
   rom_file_load_properties(&node, "00112233445566778899aabbccddeeff", &known);
   properties_init(&properties);
   check(properties_set_find(&known, "00112233445566778899aabbccddeeff", &properties, false)
         && !strcmp(properties_get(&properties, PROP_CART_NAME), "Found"),
         "the properties next to a ROM");
   rom_file_load_properties(&node, "ffffffffffffffffffffffffffffffff", &known);
   check(properties_set_find(&known, "ffffffffffffffffffffffffffffffff", &properties, false)
         && !strcmp(properties_get(&properties, PROP_CART_NAME), "b"),
         "the name of an unknown one");
   properties_free(&properties);
   properties_set_free(&known);
   fs_node_free(&node);
}

int main(void)
{
   char command[128];

   make_files();
   check_paths();
   check_zip_paths();
   check_lists();
   check_roms();
   sprintf(command, "rm -r '%s'", top);
   check(!system(command), "it can be removed");
   printf("%d failures\n", failures);
   return failures != 0;
}
