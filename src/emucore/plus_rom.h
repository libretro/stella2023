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
#ifndef PLUS_ROM_H
#define PLUS_ROM_H

#include <stddef.h>
#include <stdint.h>

#include <boolean.h>
#include <retro_common_api.h>

#include "serializer.h"

RETRO_BEGIN_DECLS

/**
  PlusROM: a program that talks to a server through four hotspots. What it
  writes is collected in a buffer and sent as the body of an HTTP POST; the
  answer is read back byte by byte. Host and path of the server are in the
  ROM image, at the address its NMI vector points to.

  Requests are made on threads of their own and picked up when the program
  next looks at the receive buffer; the emulation never waits for one.
*/

#define PLUS_ROM_MAX_CONCURRENT_REQUESTS 5

struct plus_rom_request;

/* Where the PlusROM gets what isn't its own. */
typedef struct plus_rom_host
{
   void *data;

   /* The debugger looks around: hotspots have no effect. */
   bool (*hotspots_locked)(void *data);
   /* The device id and nickname sent with each request, as strings of at
      most 'size' bytes with their terminator; no id, no request. */
   void (*identity)(void *data, char *id, char *nick, size_t size);
   /* Something for the user to see, and something for the log. */
   void (*message)(void *data, const char *text);
   void (*error)(void *data, const char *text);
} plus_rom_host_t;

typedef struct plus_rom
{
   plus_rom_host_t host_interface;

   /* Requests on their way, oldest first. */
   struct plus_rom_request *pending[PLUS_ROM_MAX_CONCURRENT_REQUESTS];
   unsigned pending_count;

   uint8_t rx_buffer[256];
   uint8_t tx_buffer[256];
   uint8_t rx_read_pos;
   uint8_t rx_write_pos;
   uint8_t tx_pos;

   bool is_plus_rom;

   char host[256];
   char path[256];
} plus_rom_t;

void plus_rom_init(plus_rom_t *plus, const plus_rom_host_t *host);
void plus_rom_free(plus_rom_t *plus);

/* Whether a ROM image has the code that sends to a server at all. */
bool plus_rom_is_probable(const uint8_t *image, size_t size);

/* Look for host and path in a ROM image; returns whether it is a PlusROM. */
bool plus_rom_initialize(plus_rom_t *plus, const uint8_t *image, size_t size);

#define plus_rom_is_valid(plus) ((plus)->is_plus_rom)

/**
  A read from or a write to 'address'. Return whether it was one of the
  hotspots that are meant to be read or written, respectively; a read then
  has its value in '*value'.
*/
bool plus_rom_peek_hotspot(plus_rom_t *plus, uint16_t address, uint8_t *value);
bool plus_rom_poke_hotspot(plus_rom_t *plus, uint16_t address, uint8_t value);

void plus_rom_reset(plus_rom_t *plus);

bool plus_rom_save(const plus_rom_t *plus, serializer_t *out);
bool plus_rom_load(plus_rom_t *plus, serializer_t *in);

RETRO_END_DECLS

#endif /* PLUS_ROM_H */
