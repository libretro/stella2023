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

/* For macOS as well */

#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <termios.h>
#include <unistd.h>
#include <dirent.h>
#include <sys/ioctl.h>
#include <sys/types.h>

#include "serial_port.h"

typedef struct serial_port
{
   int handle;       /* -1 if it isn't open */
} serial_port_t;

static int open_device(const char *name)
{
   return open(name, O_RDWR | O_NOCTTY | O_NONBLOCK);
}

static void set_mode(int handle)
{
   struct termios mode;

   memset(&mode, 0, sizeof(mode));
#ifdef __APPLE__
   cfmakeraw(&mode);
   cfsetspeed(&mode, 19200);
   /* Read, ignore the modem control lines, 8 bits, and inbound DTR */
   mode.c_cflag = CREAD | CLOCAL | CS8 | CDTR_IFLOW;
#else
   tcflush(handle, TCIOFLUSH);
   fcntl(handle, F_SETFL, O_NONBLOCK);
   mode.c_cflag = CREAD | CLOCAL | CS8;
   cfsetispeed(&mode, B19200);
   cfsetospeed(&mode, B19200);
#endif
   tcsetattr(handle, TCSANOW, &mode);
}

void *serial_port_open(void *data, const char *name, bool *opened)
{
   serial_port_t *port = (serial_port_t*)malloc(sizeof(*port));

   (void)data;
   *opened = false;
   if (!port)
      return NULL;
   if ((port->handle = open_device(name)) >= 0)
   {
      set_mode(port->handle);
      *opened = true;
   }
   return port;
}

void serial_port_close(void *port)
{
   if (port && ((serial_port_t*)port)->handle >= 0)
      close(((serial_port_t*)port)->handle);
   free(port);
}

bool serial_port_cts(void *port)
{
   int status       = 0;
   const int handle = ((serial_port_t*)port)->handle;

   return handle >= 0 && ioctl(handle, TIOCMGET, &status) == 0 && (status & TIOCM_CTS);
}

bool serial_port_read(void *port, uint8_t *value)
{
   const int handle = ((serial_port_t*)port)->handle;

   return handle >= 0 && read(handle, value, 1) == 1;
}

void serial_port_write(void *port, uint8_t value)
{
   const int handle = ((serial_port_t*)port)->handle;

   if (handle >= 0 && write(handle, &value, 1) != 1)
      return;        /* nobody can do anything about it */
}

static bool is_serial(const char *name)
{
#ifdef __APPLE__
   return !strncmp(name, "cu.usb", 6);
#else
   return !strncmp(name, "ttyACM", 6) || !strncmp(name, "ttyUSB", 6);
#endif
}

static int compare(const void *a, const void *b)
{
   return strcmp((const char*)a, (const char*)b);
}

int serial_port_list(char names[SERIAL_PORT_MAX_NAMES][SERIAL_PORT_NAME_SIZE])
{
   const struct dirent *entry;
   int count = 0;
   DIR *dir  = opendir("/dev");

   if (!dir)
      return 0;
   while (count < SERIAL_PORT_MAX_NAMES && (entry = readdir(dir)))
   {
      int handle;

      if (!is_serial(entry->d_name) || strlen(entry->d_name) > SERIAL_PORT_NAME_SIZE - 6)
         continue;
      sprintf(names[count], "/dev/%.*s", SERIAL_PORT_NAME_SIZE - 6, entry->d_name);

      /* Only those that can be opened */
      if ((handle = open_device(names[count])) >= 0)
      {
         close(handle);
         count++;
      }
   }
   closedir(dir);

   qsort(names, (size_t)count, sizeof(names[0]), compare);
   return count;
}
