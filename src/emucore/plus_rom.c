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

#include <retro_atomic.h>

#include "plus_rom.h"
#include "Version.hxx"

#if defined(HTTP_LIB_SUPPORT)
#include <net/net_compat.h>
#include <net/net_http.h>
#include <rthreads/rthreads.h>

#ifdef _MSC_VER
#pragma comment(lib, "ws2_32.lib")
#endif

#define TIMEOUT_MSEC         3000

#define WRITE_TO_BUFFER      0x1FF0
#define WRITE_SEND_BUFFER    0x1FF1
#define RECEIVE_BUFFER       0x1FF2
#define RECEIVE_BUFFER_SIZE  0x1FF3

enum request_state
{
   REQUEST_CREATED,
   REQUEST_PENDING,
   REQUEST_DONE,
   REQUEST_FAILED
};

/**
  One POST. The emulation and the thread that makes the request each hold a
  reference, so either may let go of it first. The thread writes everything
  but 'references' before it sets the state to done or failed, and nothing
  after; the emulation reads nothing before.
*/
typedef struct plus_rom_request
{
   retro_atomic_int_t state;
   retro_atomic_int_t references;

   /* The response body as received, its first byte holds the size of the
      rest */
   uint8_t *response;
   size_t response_size;

   uint8_t request_size;
   uint8_t request[256];

   char url[600];
   char headers[400];
   char error[700];
} plus_rom_request_t;

static void request_release(plus_rom_request_t *request)
{
   if (retro_atomic_fetch_sub_int(&request->references, 1) == 1)
   {
      free(request->response);
      free(request);
   }
}

static void request_execute(void *data)
{
   plus_rom_request_t *request       = (plus_rom_request_t*)data;
   const char *error                 = "failed";
   struct http_t *http               = NULL;
   struct http_connection_t *connection =
      net_http_connection_new(request->url, "POST", NULL);
   char status_error[64];

   retro_atomic_store_release_int(&request->state, REQUEST_PENDING);

   if (connection)
   {
      while (!net_http_connection_iterate(connection)) { }

      if (net_http_connection_done(connection))
      {
         net_http_connection_set_headers(connection, request->headers);
         net_http_connection_set_content(connection, "application/octet-stream",
                                         request->request_size, request->request);
         http = net_http_new_isolated(connection);
      }
   }

   if (http)
   {
      bool done = false;

      /* Parks on the socket until the transfer can go on */
      while (!(done = net_http_update(http, NULL, NULL)) &&
             net_http_wait(http, TIMEOUT_MSEC)) { }

      if (done && net_http_status(http) > 0 && net_http_status(http) != 200)
      {
         sprintf(status_error, "failed with HTTP status %d", net_http_status(http));
         error = status_error;
      }
      else if (done && !net_http_error(http))
      {
         /* The buffer is ours from here on */
         request->response = net_http_data(http, &request->response_size, false);

         if (request->response && request->response_size > 0 &&
             request->response[0] == request->response_size - 1)
            error = NULL;
         else
            error = "invalid response";
      }
      net_http_delete(http);
   }

   if (connection)
      net_http_connection_free(connection);

   if (error)
      sprintf(request->error, "PlusCart: request to %s: %s", request->url, error);

   retro_atomic_store_release_int(&request->state, error ? REQUEST_FAILED : REQUEST_DONE);
   request_release(request);
}

static void drop_pending(plus_rom_t *plus, unsigned index)
{
   request_release(plus->pending[index]);
   --plus->pending_count;
   memmove(&plus->pending[index], &plus->pending[index + 1],
           (plus->pending_count - index) * sizeof(plus->pending[0]));
}

static void clear_pending(plus_rom_t *plus)
{
   while (plus->pending_count)
      drop_pending(plus, plus->pending_count - 1);
}

/* Take over what the finished requests brought. */
static void receive_responses(plus_rom_t *plus)
{
   unsigned i = 0;

   while (i < plus->pending_count)
   {
      plus_rom_request_t *request = plus->pending[i];

      switch (retro_atomic_load_acquire_int(&request->state))
      {
         case REQUEST_FAILED:
            plus->host_interface.error(plus->host_interface.data, request->error);
            plus->host_interface.message(plus->host_interface.data,
                                         "PlusROM data receiving failed!");
            drop_pending(plus, i);
            break;

         case REQUEST_DONE:
         {
            size_t k;

            plus->host_interface.message(plus->host_interface.data,
                                         "PlusROM data received successfully");
            for (k = 1; k < request->response_size; ++k)
               plus->rx_buffer[plus->rx_write_pos++] = request->response[k];

            drop_pending(plus, i);
            break;
         }

         default:
            ++i;
            break;
      }
   }
}

/* Send what is in the transmit buffer. */
static void send_request(plus_rom_t *plus)
{
   char id[64];
   char nick[64];
   plus_rom_request_t *request;
   sthread_t *thread;

   /* Try to make room by consuming any requests that have completed. */
   if (plus->pending_count >= PLUS_ROM_MAX_CONCURRENT_REQUESTS)
      receive_responses(plus);

   if (plus->pending_count >= PLUS_ROM_MAX_CONCURRENT_REQUESTS)
   {
      plus->host_interface.error(plus->host_interface.data,
                                 "PlusCart: max number of concurrent requests exceeded");

      plus->tx_pos = 0;
      return;
   }

   id[0]   = '\0';
   nick[0] = '\0';
   plus->host_interface.identity(plus->host_interface.data, id, nick, sizeof(id));

   if (!id[0])
      return;

   request = (plus_rom_request_t*)calloc(1, sizeof(*request));
   if (request)
   {
      retro_atomic_int_init(&request->state, REQUEST_CREATED);
      /* One for the emulation, one for the thread */
      retro_atomic_int_init(&request->references, 2);

      request->request_size = plus->tx_pos;
      memcpy(request->request, plus->tx_buffer, plus->tx_pos);
      sprintf(request->url, "http://%s/%s", plus->host, plus->path);
      sprintf(request->headers, "PlusROM-Info: agent=Stella; ver=%s; id=%s; nick=%s\r\n",
              STELLA_VERSION, id, nick);
   }

   plus->tx_pos = 0;

   thread = request && network_init() ? sthread_create(request_execute, request) : NULL;

   if (thread)
   {
      /* The thread touches nothing but its request, which can be evicted
         from the list at any time. receive_responses() reports the outcome. */
      sthread_detach(thread);
      plus->pending[plus->pending_count++] = request;
   }
   else
   {
      free(request);
      plus->host_interface.error(plus->host_interface.data,
                                 "PlusCart: unable to start request");
   }
}

#define is_alnum(c) \
   (((c) >= 'a' && (c) <= 'z') || ((c) >= 'A' && (c) <= 'Z') || ((c) >= '0' && (c) <= '9'))

/* Labels of letters, digits and inner hyphens, with dots in between. */
static bool is_valid_host(const char *host)
{
   const char *label = host;

   for (;;)
   {
      const char *end = label;

      while (is_alnum(*end) || *end == '-')
         ++end;

      if (end == label || !is_alnum(label[0]) || !is_alnum(end[-1]))
         return false;
      if (*end == '\0')
         return true;
      if (*end != '.')
         return false;

      label = end + 1;
   }
}

static bool is_valid_path(const char *path)
{
   for (; *path; ++path)
   {
      const int c = (unsigned char)*path;

      if (!((c > 44 && c < 58) || (c > 64 && c < 91) || (c > 96 && c < 122)))
         return false;
   }

   return true;
}

/* A string that ends within the image, and fits; returns its end. */
static size_t image_string(const uint8_t *image, size_t size, size_t i, char *text,
                           size_t text_size)
{
   size_t length = 0;

   while (i < size && image[i] != 0 && length < text_size - 1)
      text[length++] = (char)image[i++];
   text[length] = '\0';

   return i;
}
#endif

bool plus_rom_is_probable(const uint8_t *image, size_t size)
{
   size_t i;

   /* PlusCart uses this pattern to detect a PlusROM: STA $1FF1 */
   for (i = 0; i + 3 < size; ++i)
      if (image[i] == 0x8d && image[i + 1] == 0xf1 && image[i + 2] == 0x1f)
         return true;

   return false;
}

void plus_rom_init(plus_rom_t *plus, const plus_rom_host_t *host)
{
   memset(plus, 0, sizeof(*plus));
   plus->host_interface = *host;
}

void plus_rom_free(plus_rom_t *plus)
{
#if defined(HTTP_LIB_SUPPORT)
   clear_pending(plus);
#else
   (void)plus;
#endif
}

bool plus_rom_initialize(plus_rom_t *plus, const uint8_t *image, size_t size)
{
#if defined(HTTP_LIB_SUPPORT)
   char host[sizeof(plus->host)];
   char path[sizeof(plus->path)];
   size_t i;

   plus->is_plus_rom = false;

   if (size < 6)
      return false;

   /* Host and path are stored at the NMI vector */
   if (image[size - 5] < 16)
      return false;  /* Invalid NMI */
   i = ((size_t)(image[size - 5] - 16) << 8) | image[size - 6];  /* NMI @ $FFFA */
   if (i >= size)
      return false;  /* Invalid NMI */

   /* Path stored first, 0-terminated */
   i = image_string(image, size, i, path, sizeof(path));

   /* Did we get a valid, 0-terminated path? */
   if (i >= size || image[i] != 0 || !is_valid_path(path))
      return false;  /* Invalid path */

   i++;  /* advance past 0 terminator */

   /* Host stored next, 0-terminated */
   i = image_string(image, size, i, host, sizeof(host));

   /* Did we get a valid, 0-terminated host? */
   if (i >= size || image[i] != 0 || !is_valid_host(host))
      return false;  /* Invalid host */

   strcpy(plus->host, host);
   strcpy(plus->path, path);

   plus_rom_reset(plus);

   return plus->is_plus_rom = plus_rom_is_probable(image, size);
#else
   (void)image;
   (void)size;
   return plus->is_plus_rom = false;
#endif
}

bool plus_rom_peek_hotspot(plus_rom_t *plus, uint16_t address, uint8_t *value)
{
#if defined(HTTP_LIB_SUPPORT)
   if (plus->host_interface.hotspots_locked(plus->host_interface.data))
      return false;

   switch (address & 0x1FFF)
   {
      /* invalid reads from write addresses */
      case WRITE_TO_BUFFER:     /* Write byte to Tx buffer */
         plus->tx_buffer[plus->tx_pos++] = address & 0xff; /* TODO: value is undetermined */
         break;

      case WRITE_SEND_BUFFER:   /* Write byte to Tx buffer and send to backend
                                   (and receive into Rx buffer) */
         plus->tx_buffer[plus->tx_pos++] = address & 0xff; /* TODO: value is undetermined */
         send_request(plus);
         break;

      /* valid reads */
      case RECEIVE_BUFFER:      /* Read next byte from Rx buffer */
         receive_responses(plus);
         *value = plus->rx_buffer[plus->rx_read_pos];
         if (plus->rx_read_pos != plus->rx_write_pos)
            plus->rx_read_pos++;
         return true;

      case RECEIVE_BUFFER_SIZE: /* Get number of unread bytes in Rx buffer */
         receive_responses(plus);
         *value = plus->rx_write_pos - plus->rx_read_pos;
         return true;

      default:
         break;
   }
#else
   (void)plus;
   (void)address;
   (void)value;
#endif
   return false;
}

bool plus_rom_poke_hotspot(plus_rom_t *plus, uint16_t address, uint8_t value)
{
#if defined(HTTP_LIB_SUPPORT)
   if (plus->host_interface.hotspots_locked(plus->host_interface.data))
      return false;

   switch (address & 0x1FFF)
   {
      /* valid writes */
      case WRITE_TO_BUFFER:     /* Write byte to Tx buffer */
         plus->tx_buffer[plus->tx_pos++] = value;
         return true;

      case WRITE_SEND_BUFFER:   /* Write byte to Tx buffer and send to backend
                                   (and receive into Rx buffer) */
         plus->tx_buffer[plus->tx_pos++] = value;
         send_request(plus);
         return true;

      /* invalid writes to read addresses */
      case RECEIVE_BUFFER:      /* Read next byte from Rx buffer */
         receive_responses(plus);
         if (plus->rx_read_pos != plus->rx_write_pos)
            plus->rx_read_pos++;
         break;

      case RECEIVE_BUFFER_SIZE: /* Get number of unread bytes in Rx buffer */
         receive_responses(plus);
         break;

      default:
         break;
   }
#else
   (void)plus;
   (void)address;
   (void)value;
#endif
   return false;
}

bool plus_rom_save(const plus_rom_t *plus, serializer_t *out)
{
   serializer_put_byte_array(out, plus->rx_buffer, sizeof(plus->rx_buffer));
   serializer_put_byte_array(out, plus->tx_buffer, sizeof(plus->tx_buffer));
   serializer_put_int(out, plus->rx_read_pos);
   serializer_put_int(out, plus->rx_write_pos);
   serializer_put_int(out, plus->tx_pos);

   return serializer_ok(out);
}

bool plus_rom_load(plus_rom_t *plus, serializer_t *in)
{
   plus_rom_free(plus);

   serializer_get_byte_array(in, plus->rx_buffer, sizeof(plus->rx_buffer));
   serializer_get_byte_array(in, plus->tx_buffer, sizeof(plus->tx_buffer));
   plus->rx_read_pos  = (uint8_t)serializer_get_int(in);
   plus->rx_write_pos = (uint8_t)serializer_get_int(in);
   plus->tx_pos       = (uint8_t)serializer_get_int(in);

   return serializer_ok(in);
}

void plus_rom_reset(plus_rom_t *plus)
{
   plus->rx_read_pos  = 0;
   plus->rx_write_pos = 0;
   plus->tx_pos       = 0;
   plus_rom_free(plus);
}
