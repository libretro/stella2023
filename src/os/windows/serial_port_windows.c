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

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <compat/strl.h>

#include "serial_port.h"

typedef struct serial_port
{
   HANDLE handle;
} serial_port_t;

static bool set_mode(HANDLE handle)
{
   DCB mode;
   COMMTIMEOUTS timeouts;

   memset(&mode, 0, sizeof(mode));
   mode.DCBlength = sizeof(mode);
   mode.BaudRate  = CBR_19200;
   mode.ByteSize  = 8;
   mode.Parity    = NOPARITY;
   mode.StopBits  = ONESTOPBIT;
   if (!SetCommState(handle, &mode))
      return false;

   memset(&timeouts, 0, sizeof(timeouts));
   timeouts.ReadIntervalTimeout      = MAXDWORD;
   timeouts.ReadTotalTimeoutConstant = 1;
   return SetCommTimeouts(handle, &timeouts) != 0;
}

void *serial_port_open(void *data, const char *name, bool *opened)
{
   serial_port_t *port = (serial_port_t*)malloc(sizeof(*port));

   (void)data;
   *opened = false;
   if (!port)
      return NULL;
   port->handle = CreateFileA(name, GENERIC_READ | GENERIC_WRITE, 0, NULL, OPEN_EXISTING,
         0, NULL);
   if (port->handle != INVALID_HANDLE_VALUE)
   {
      set_mode(port->handle);
      *opened = true;
   }
   return port;
}

void serial_port_close(void *port)
{
   if (port && ((serial_port_t*)port)->handle != INVALID_HANDLE_VALUE)
      CloseHandle(((serial_port_t*)port)->handle);
   free(port);
}

bool serial_port_cts(void *port)
{
   DWORD status        = 0;
   const HANDLE handle = ((serial_port_t*)port)->handle;

   return handle != INVALID_HANDLE_VALUE && GetCommModemStatus(handle, &status) &&
      (status & MS_CTS_ON);
}

bool serial_port_read(void *port, uint8_t *value)
{
   DWORD count         = 0;
   const HANDLE handle = ((serial_port_t*)port)->handle;

   return handle != INVALID_HANDLE_VALUE && ReadFile(handle, value, 1, &count, NULL) &&
      count == 1;
}

void serial_port_write(void *port, uint8_t value)
{
   DWORD count;
   const HANDLE handle = ((serial_port_t*)port)->handle;

   if (handle != INVALID_HANDLE_VALUE)
      WriteFile(handle, &value, 1, &count, NULL);
}

static int compare(const void *a, const void *b)
{
   return strcmp((const char*)a, (const char*)b);
}

int serial_port_list(char names[SERIAL_PORT_MAX_NAMES][SERIAL_PORT_NAME_SIZE])
{
   HKEY key;
   DWORD i;
   int count = 0;

   if (RegOpenKeyExA(HKEY_LOCAL_MACHINE, "HARDWARE\\DEVICEMAP\\SERIALCOMM", 0, KEY_READ,
            &key) != ERROR_SUCCESS)
      return 0;

   for (i = 0; count < SERIAL_PORT_MAX_NAMES; i++)
   {
      char device[2048];
      char name[SERIAL_PORT_NAME_SIZE];
      DWORD type        = 0;
      DWORD device_size = sizeof(device);
      DWORD name_size   = sizeof(name) - 1;
      const LONG result = RegEnumValueA(key, i, device, &device_size, NULL, &type,
            (LPBYTE)name, &name_size);

      if (result == ERROR_NO_MORE_ITEMS)
         break;
      if (result != ERROR_SUCCESS || type != REG_SZ)
         continue;
      name[name_size] = '\0';     /* which it need not have */
      strlcpy(names[count++], name, SERIAL_PORT_NAME_SIZE);
   }
   RegCloseKey(key);

   qsort(names, (size_t)count, sizeof(names[0]), compare);
   return count;
}
