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

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef HAVE_THREADS
#include <retro_mpsc.h>
#endif

#include "logger.h"

#ifdef HAVE_THREADS
typedef struct logger_message
{
   retro_mpsc_node_t node;  /* comes first, the queue hands out nodes */
   enum logger_level level;
   char text[1];            /* as long as it takes */
} logger_message_t;

/* Messages of all threads, written out by whichever holds the token. Zero
   is how both start */
static retro_mpsc_t queue;
static retro_atomic_int_t token;
#endif

static int max_level   = LOGGER_MAX;
static bool to_stdout  = true;

#ifdef __LIB_RETRO__
extern void libretro_logger(int level, const char *message);
#else
static char *messages;
static size_t messages_size;
static size_t messages_room;

static void keep_message(const char *message, size_t len)
{
   if (messages_size + len + 2 > messages_room)
   {
      const size_t room = (messages_size + len + 2) * 2;
      char *grown       = (char*)realloc(messages, room);

      if (!grown)
         return;
      messages      = grown;
      messages_room = room;
   }

   memcpy(messages + messages_size, message, len);
   messages_size            += len;
   messages[messages_size++] = '\n';
   messages[messages_size]   = '\0';
}

const char *logger_messages(void)
{
   return messages ? messages : "";
}
#endif

static void write_message(const char *message, enum logger_level level)
{
#ifdef __LIB_RETRO__
   libretro_logger((int)level, message);
#endif

   if (level != LOGGER_ERROR && level != LOGGER_ALWAYS && (int)level > max_level)
      return;

   if (to_stdout || level == LOGGER_ERROR)
   {
      puts(message);
      fflush(stdout);
   }
#ifndef __LIB_RETRO__
   keep_message(message, strlen(message));
#endif
}

void logger_log(const char *message, enum logger_level level)
{
#ifdef HAVE_THREADS
   const size_t len         = strlen(message);
   logger_message_t *queued = (logger_message_t*)malloc(sizeof(*queued) + len);

   if (!queued)
      return;
   queued->level = level;
   memcpy(queued->text, message, len + 1);
   retro_mpsc_push(&queue, &queued->node);

   /* Nobody waits here: a thread that finds the token taken leaves its message
      to the holder, who looks at the queue again after giving the token back. */
   while (!retro_mpsc_empty(&queue) && !retro_atomic_exchange_int(&token, 1))
   {
      retro_mpsc_node_t *node = retro_mpsc_take_all(&queue);

      while (node)
      {
         queued = (logger_message_t*)node;
         node   = node->next;
         write_message(queued->text, queued->level);
         free(queued);
      }
      retro_atomic_exchange_int(&token, 0);
   }
#else
   write_message(message, level);
#endif
}

void logger_set_parameters(int level, bool to_console)
{
   if (level >= LOGGER_MIN && level <= LOGGER_MAX)
   {
      max_level = level;
      to_stdout = to_console;
   }
}
