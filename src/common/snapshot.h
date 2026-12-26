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

#ifndef SNAPSHOT_H
#define SNAPSHOT_H

#include <stddef.h>
#include <stdint.h>

#include <boolean.h>
#include <retro_common_api.h>

#include "display.h"
#include "fs_node.h"

RETRO_BEGIN_DECLS

/**
  Snapshots of the window, or of the picture of the TIA alone, with a note
  about what they show.
*/
typedef struct snapshots
{
   display_t *display;        /* lent, and so is all that it knows */
   int interval;              /* in frames, 0 if there is no series now */
   unsigned counter;
   uint32_t *pixels;          /* of the last one of a series */
   size_t num_pixels;
} snapshots_t;

void snapshots_init(snapshots_t *snapshots, display_t *display);
void snapshots_free(snapshots_t *snapshots);

/* Of the game in 'rom', to this directory (which ends with a separator); with a
   'number' other than 0, that is a part of the name. */
void snapshots_take(snapshots_t *snapshots, const char *directory, const fs_node_t *rom,
      uint32_t number);

/* Begin a series with one for every frame or, without 'every_frame', as often as
   the settings say; or end the one that there is. */
void snapshots_toggle(snapshots_t *snapshots, bool every_frame);
void snapshots_stop(snapshots_t *snapshots);
/* To be asked for every frame of a series */
bool snapshots_is_due(snapshots_t *snapshots);

/* A name that isn't in use: 'path' with ".png" or, if there is that one, with a
   number. To be freed. */
char *snapshot_new_path(const char *path);

RETRO_END_DECLS

#endif /* SNAPSHOT_H */
