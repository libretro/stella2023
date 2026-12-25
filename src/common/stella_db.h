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

#ifndef STELLA_DB_H
#define STELLA_DB_H

#include <retro_common_api.h>

#include "store.h"

RETRO_BEGIN_DECLS

/**
  The settings, ROM properties and high scores in 'stella.sqlite3'. A new
  one starts with what older versions of Stella have left there.

  'directory' ends with a separator. NULL if the file can't be used, which
  is told in the log. The store is freed by its close().
*/
store_t *stella_db_open(const char *directory);

/* The path of the file */
const char *stella_db_path(const store_t *store);

RETRO_END_DECLS

#endif /* STELLA_DB_H */
