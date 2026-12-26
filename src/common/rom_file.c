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

#include "bankswitch.h"
#include "logger.h"
#include "md5_text.h"
#include "rom_detect.h"
#include "rom_file.h"

const char *rom_file_open(const fs_node_t *node, fs_data_t *rom)
{
   const char *path = fs_node_path(node);
   size_t streamed;

   memset(rom, 0, sizeof(*rom));
   if (!fs_node_is_file(node) || !bankswitch_rom_extension(path))
      return "Unrecognized ROM file type";
   /* Of a movie, only the beginning is needed. */
   if (!(streamed = rom_detect_streamed(path)) && fs_node_size(node) > ROM_FILE_MAX_SIZE)
      return "ROM file too large";
   return fs_node_open(node, rom, streamed);
}

void rom_file_md5(const fs_node_t *node, char *text)
{
   fs_data_t rom;

   text[0] = '\0';
   if (!rom_file_open(node, &rom))
   {
      md5_text(rom.data, rom.size, text);
      fs_data_close(&rom);
   }
}

void rom_file_load_properties(const fs_node_t *node, const char *md5, properties_set_t *known)
{
   char *path     = fs_node_path_with(node, ".pro");
   fs_node_t file = { NULL, NULL, 0, 0, FS_NOTHING };
   bool is_new;
   properties_t properties;

   if (path && fs_node_init(&file, path) && fs_node_exists(&file))
   {
      fs_data_t data;
      const char *error = fs_node_open(&file, &data, 0);

      if (error)
         logger_error(error);
      else
      {
         const char *text = (const char*)data.data;

         properties_init(&properties);
         properties_read(&properties, &text, text + data.size);
         properties_set_insert(known, &properties, false);
         properties_free(&properties);
         fs_data_close(&data);
      }
   }
   fs_node_free(&file);
   free(path);

   /* Without properties, at least the name is known. */
   properties_init(&properties);
   if ((is_new = !properties_set_find(known, md5, &properties, false)))
      properties_set(&properties, PROP_CART_MD5, md5);
   if (is_new || !properties_get(&properties, PROP_CART_NAME)[0])
   {
      char *name = fs_node_name_with(node, "");

      if (name)
         properties_set(&properties, PROP_CART_NAME, name);
      free(name);
      properties_set_insert(known, &properties, false);
   }
   properties_free(&properties);
}
