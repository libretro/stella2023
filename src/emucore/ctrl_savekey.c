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

#include "ctrl_savekey.h"
#include "logger.h"

/* Comes before the pins in a state that has the EEPROM. The pins start with a
   boolean, which is never like this. */
#define EEPROM_STATE 0x45

#define XON          0x11

static bool setup(controller_t *controller, const controller_config_t *config)
{
   savekey_t *savekey            = (savekey_t*)controller;
   const controller_host_t *host = &controller->host;
   uint8_t *data                 = host->eeprom_lend ? host->eeprom_lend(host->data) : NULL;

   (void)config;
   if (!data)
   {
      data = savekey->buffer = (uint8_t*)malloc(EEPROM_SIZE);
      if (!data)
         return false;
   }
   eeprom_init(&savekey->eeprom, data);

   if (savekey->buffer
         && !(host->eeprom_read && host->eeprom_read(host->data, controller->type, data)))
   {
      memset(data, EEPROM_INITIAL_VALUE, EEPROM_SIZE);
      savekey->eeprom.changed = true;
   }
   savekey->open = true;
   return true;
}

void savekey_close(controller_t *controller)
{
   savekey_t *savekey            = (savekey_t*)controller;
   const controller_host_t *host = &controller->host;

   if (savekey->open && savekey->buffer && savekey->eeprom.changed && host->eeprom_write)
      host->eeprom_write(host->data, controller->type, savekey->buffer);
   savekey->eeprom.changed = false;
   savekey->open           = false;
}

static void free_savekey(controller_t *controller)
{
   savekey_t *savekey = (savekey_t*)controller;

   savekey_close(controller);
   free(savekey->buffer);
   free(savekey->about);
   if (savekey->port)
      controller->host.serial_close(savekey->port);
}

void savekey_erase_current(controller_t *controller)
{
   eeprom_erase(&((savekey_t*)controller)->eeprom, true);
}

bool savekey_is_page_used(const controller_t *controller, unsigned page)
{
   return page < EEPROM_NUM_PAGES && ((const savekey_t*)controller)->eeprom.page_used[page];
}

static void reset(controller_t *controller)
{
   savekey_t *savekey = (savekey_t*)controller;

   savekey->last_bit = 0;
   eeprom_reset(&savekey->eeprom);
}

/* The time of an access matters, so that these can't wait for the end of the
   frame: pin three is the data of the EEPROM, and pin four its clock */
static bool read(controller_t *controller, unsigned pin)
{
   if (pin == CONTROLLER_PIN_THREE)
      controller->digital[pin] = eeprom_read_sda(&((savekey_t*)controller)->eeprom);
   return controller->digital[pin];
}

static void tell_player(const controller_host_t *host, unsigned done)
{
   if (host->message)
      host->message(host->data, done & EEPROM_HAS_WRITTEN ? "AtariVox/SaveKey EEPROM write"
                                                          : "AtariVox/SaveKey EEPROM read", false);
}

static void write(controller_t *controller, unsigned pin, bool value)
{
   unsigned done;
   uint64_t now;
   eeprom_t *eeprom = &((savekey_t*)controller)->eeprom;

   if (pin < CONTROLLER_PIN_THREE)
      return;

   now                      = controller->system->cycles;
   controller->digital[pin] = value;
   if (pin == CONTROLLER_PIN_THREE)
      done = eeprom_write_sda(eeprom, value, now);
   else
      done = eeprom_write_scl(eeprom, value, now);
   if (done)
      tell_player(&controller->host, done);
}

static bool save(const controller_t *controller, serializer_t *out)
{
   const savekey_t *savekey = (const savekey_t*)controller;

   serializer_put_byte(out, EEPROM_STATE);
   if (!controller_save_pins(controller, out))
      return false;
   eeprom_save(&savekey->eeprom, out);

   /* The contents are of this ROM if somebody lends the memory. A file is shared
      by all, and left alone. */
   serializer_put_bool(out, !savekey->buffer);
   if (!savekey->buffer)
      serializer_put_byte_array(out, savekey->eeprom.data, EEPROM_SIZE);

   return serializer_ok(out);
}

static bool load(controller_t *controller, serializer_t *in)
{
   savekey_t *savekey    = (savekey_t*)controller;
   const bool has_eeprom = serializer_peek_byte(in) == EEPROM_STATE;

   if (has_eeprom)
      serializer_get_byte(in);
   if (!controller_load_pins(controller, in))
      return false;
   if (!has_eeprom)
      return true;
   if (!eeprom_load(&savekey->eeprom, in))
      return false;

   if (serializer_get_bool(in))
   {
      if (!savekey->buffer)
         serializer_get_byte_array(in, savekey->eeprom.data, EEPROM_SIZE);
      else
      {
         unsigned page;
         uint8_t skipped[EEPROM_PAGE_SIZE];

         for (page = 0; page < EEPROM_NUM_PAGES; page++)
            serializer_get_byte_array(in, skipped, sizeof(skipped));
      }
   }
   return serializer_ok(in);
}

const controller_ops_t savekey_ops = {
   "SaveKey", sizeof(savekey_t), false, setup, free_savekey, reset, NULL, read, write,
   NULL, NULL, NULL, save, load, NULL, NULL
};

static bool setup_atarivox(controller_t *controller, const controller_config_t *config)
{
   static const char start[]     = " (serial port '";
   static const char invalid[]   = " (invalid serial port '";
   static const char inverted[]  = "', inverted CTS)";
   static const char end[]       = "')";
   bool opened                   = false;
   savekey_t *savekey            = (savekey_t*)controller;
   const controller_host_t *host = &controller->host;
   const char *name              = config->serial_port ? config->serial_port : "";

   if (!setup(controller, config))
      return false;

   savekey->ready = true;
   if (host->serial_open)
      savekey->port = host->serial_open(host->data, name, &opened);
   savekey->cts_inverted = opened && !host->serial_cts(savekey->port);

   savekey->about = (char*)malloc(strlen(name) + sizeof(invalid) + sizeof(inverted));
   if (!savekey->about)
      return false;
   strcpy(savekey->about, opened ? start : invalid);
   strcat(savekey->about, name);
   strcat(savekey->about, savekey->cts_inverted ? inverted : end);
   controller->about = savekey->about;
   return true;
}

/* Whether the SpeakJet is ready is on pin two */
static bool read_atarivox(controller_t *controller, unsigned pin)
{
   uint8_t flow;
   savekey_t *savekey            = (savekey_t*)controller;
   const controller_host_t *host = &controller->host;

   if (pin != CONTROLLER_PIN_TWO)
      return read(controller, pin);

   /* Some adaptors only have CTS and others only software flow control. The one
      that isn't there always says yes. */
   if (savekey->port)
   {
      if (host->serial_read(savekey->port, &flow))
         savekey->ready = flow == XON;
      controller->digital[pin] = savekey->ready
         && (host->serial_cts(savekey->port) != 0) != savekey->cts_inverted;
   }
   else
      controller->digital[pin] = savekey->ready;
   return controller->digital[pin];
}

/* It is sent 19200 bits per second, which is 62 CPU cycles for each */
static void clock_data(savekey_t *savekey, bool value)
{
   const uint64_t now = savekey->base.system->cycles;

   if (value && !savekey->shift_count)
      return;

   /* After a while it's a new byte */
   if (now < savekey->last_bit || now > savekey->last_bit + 1000)
   {
      savekey->shift_register = 0;
      savekey->shift_count    = 0;
   }

   if (now < savekey->last_bit || now >= savekey->last_bit + 62)
   {
      savekey->shift_register = (savekey->shift_register >> 1) | (value ? 0x8000 : 0);
      if (++savekey->shift_count == 10)
      {
         const unsigned bits = savekey->shift_register >> 6;

         if (!(bits & (1 << 9)))
            logger_error("AtariVox: bad start bit");
         else if (bits & 1)
            logger_error("AtariVox: bad stop bit");
         else if (savekey->port)
            savekey->base.host.serial_write(savekey->port, (uint8_t)(bits >> 1));
         savekey->shift_register = 0;
         savekey->shift_count    = 0;
      }
   }
   savekey->last_bit = now;
}

static void write_atarivox(controller_t *controller, unsigned pin, bool value)
{
   if (pin == CONTROLLER_PIN_ONE)
   {
      controller->digital[pin] = value;
      clock_data((savekey_t*)controller, value);
   }
   else
      write(controller, pin, value);
}

const controller_ops_t atarivox_ops = {
   "AtariVox", sizeof(savekey_t), false, setup_atarivox, free_savekey, reset, NULL,
   read_atarivox, write_atarivox, NULL, NULL, NULL, save, load, NULL, NULL
};
