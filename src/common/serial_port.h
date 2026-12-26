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

#ifndef SERIAL_PORT_H
#define SERIAL_PORT_H

#include <stdint.h>

#include <boolean.h>
#include <retro_common_api.h>

RETRO_BEGIN_DECLS

/**
  A serial port of the host, for a real AtariVox: 19200 baud, 8 bits, no parity,
  one stop bit and no flow control.

  The functions for a port are those that a controller_host_t needs.
*/

#define SERIAL_PORT_NAME_SIZE 64
#define SERIAL_PORT_MAX_NAMES 16

/* Always a port, but for lack of memory; if it could not be opened, reading and
   writing fail. */
void *serial_port_open(void *data, const char *name, bool *opened);
void serial_port_close(void *port);
bool serial_port_cts(void *port);
bool serial_port_read(void *port, uint8_t *value);
void serial_port_write(void *port, uint8_t value);

/* The ports that there are, sorted by their names. Returns their number. */
int serial_port_list(char names[SERIAL_PORT_MAX_NAMES][SERIAL_PORT_NAME_SIZE]);

RETRO_END_DECLS

#endif /* SERIAL_PORT_H */
