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

#ifndef ROM_FILE_H
#define ROM_FILE_H

#include <retro_common_api.h>

#include "fs_node.h"
#include "properties.h"

RETRO_BEGIN_DECLS

/* The largest image that isn't streamed */
#define ROM_FILE_MAX_SIZE (512 * 1024)

/* Open a file if it is a ROM; to be closed by fs_data_close(). Returns NULL, or
   why it can't be used. */
const char *rom_file_open(const fs_node_t *node, fs_data_t *rom);

/* Its MD5 (see md5_text.h), or an empty text if it can't be opened */
void rom_file_md5(const fs_node_t *node, char *text);

/* Make sure that the properties of a ROM are known. Those in a '.pro' file next
   to it are for this run only. */
void rom_file_load_properties(const fs_node_t *node, const char *md5, properties_set_t *known);

RETRO_END_DECLS

#endif /* ROM_FILE_H */
