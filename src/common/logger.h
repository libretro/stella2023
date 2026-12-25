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

#ifndef LOGGER_H
#define LOGGER_H

#include <boolean.h>
#include <retro_common_api.h>

/*
  Messages for the user and the log. They can come from any thread; nobody
  waits for another one's message to be written.
*/

RETRO_BEGIN_DECLS

enum logger_level
{
   LOGGER_ERROR = 0,
   LOGGER_INFO,
   LOGGER_DEBUG,
   LOGGER_ALWAYS,
   LOGGER_MIN   = LOGGER_ERROR,
   LOGGER_MAX   = LOGGER_DEBUG
};

/* 'message' is lent for the call */
void logger_log(const char *message, enum logger_level level);

#define logger_error(message)  logger_log(message, LOGGER_ERROR)
#define logger_info(message)   logger_log(message, LOGGER_INFO)
#define logger_debug(message)  logger_log(message, LOGGER_DEBUG)
#define logger_always(message) logger_log(message, LOGGER_ALWAYS)

/* Messages above 'level' are dropped, errors are always written. A level
   out of range changes nothing */
void logger_set_parameters(int level, bool to_console);

#ifndef __LIB_RETRO__
/* Everything written so far, one message a line, valid until the next one */
const char *logger_messages(void);
#endif

RETRO_END_DECLS

#endif
