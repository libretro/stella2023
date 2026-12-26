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

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <compat/strl.h>

#include "rewind.h"

#define FRAME ((uint64_t)76 * 262)

const rewind_span_t rewind_intervals[REWIND_NUM_INTERVALS] = {
   { "1f",  FRAME },
   { "3f",  FRAME * 3 },
   { "10f", FRAME * 10 },
   { "30f", FRAME * 30 },
   { "1s",  FRAME * 60 },
   { "3s",  FRAME * 60 * 3 },
   { "10s", FRAME * 60 * 10 }
};

const rewind_span_t rewind_horizons[REWIND_NUM_HORIZONS] = {
   { "3s",  FRAME * 60 * 3 },
   { "10s", FRAME * 60 * 10 },
   { "30s", FRAME * 60 * 30 },
   { "1m",  FRAME * 60 * 60 },
   { "3m",  FRAME * 60 * 60 * 3 },
   { "10m", FRAME * 60 * 60 * 10 },
   { "30m", FRAME * 60 * 60 * 30 },
   { "60m", FRAME * 60 * 60 * 60 }
};

/* ---------------------------------------------------------------------- */
/* Room for the states                                                    */
/* ---------------------------------------------------------------------- */

bool rewind_init(rewind_buffer_t *rewind, const settings_t *settings)
{
   memset(rewind, 0, sizeof(*rewind));
   rewind->current = -1;
   return rewind_setup(rewind, settings);
}

void rewind_free(rewind_buffer_t *rewind)
{
   unsigned i;

   for (i = 0; i < rewind->capacity; i++)
      if (rewind->states[i])
      {
         serializer_free(&rewind->states[i]->data);
         free(rewind->states[i]);
      }
   free(rewind->states);
   memset(rewind, 0, sizeof(*rewind));
   rewind->current = -1;
}

void rewind_clear(rewind_buffer_t *rewind)
{
   rewind->count   = 0;
   rewind->current = -1;
}

static unsigned get_number(const settings_t *settings, const char *name)
{
   const int value = settings_mode_get_int(settings, name);

   return value < 0 ? 0 : value > REWIND_MAX_STATES ? REWIND_MAX_STATES : (unsigned)value;
}

static uint64_t get_span(const settings_t *settings, const char *name,
      const rewind_span_t *spans, int count, int preset)
{
   int i;
   const char *value = settings_mode_get(settings, name);

   for (i = 0; i < count; i++)
      if (!strcmp(spans[i].name, value))
         return spans[i].cycles;
   return spans[preset].cycles;
}

/* The factor for which all intervals together are the horizon */
static double find_factor(unsigned capacity, unsigned uncompressed, double first,
      double horizon)
{
   double low    = 0;
   double high   = 1E8;
   double factor = 1;

   while (uncompressed < capacity)
   {
      unsigned i;
      double interval = first;
      double sum      = interval * (uncompressed + 1);

      factor = (low + high) / 2;
      /* horizon not reachable? */
      if (factor == low || factor == high)
         break;
      /* the first state is not compressed */
      for (i = uncompressed + 1; i < capacity; i++)
      {
         interval *= factor;
         sum      += interval;
      }

      if (fabs(sum - horizon) < horizon * 1E-5)
         break;
      if (sum < horizon)
         low  = factor;
      else
         high = factor;
   }
   return factor;
}

bool rewind_setup(rewind_buffer_t *rewind, const settings_t *settings)
{
   const unsigned capacity = get_number(settings, "tm.size");
   const uint64_t horizon  = get_span(settings, "tm.horizon", rewind_horizons,
         REWIND_NUM_HORIZONS, REWIND_NUM_HORIZONS - 1);

   if (capacity != rewind->capacity)
   {
      rewind_free(rewind);
      if (capacity && !(rewind->states =
               (rewind_state_t**)calloc(capacity, sizeof(*rewind->states))))
         return false;
      rewind->capacity = capacity;
   }

   rewind->is_between   = false;
   rewind->uncompressed = get_number(settings, "tm.uncompressed");
   rewind->interval     = (uint32_t)get_span(settings, "tm.interval", rewind_intervals,
         REWIND_NUM_INTERVALS, 0);
   rewind->factor       = find_factor(capacity, rewind->uncompressed, rewind->interval,
         (double)horizon);
   return true;
}

static void drop(rewind_buffer_t *rewind, unsigned index)
{
   rewind_state_t *state = rewind->states[index];

   rewind->count--;
   memmove(rewind->states + index, rewind->states + index + 1,
         (rewind->count - index) * sizeof(*rewind->states));
   rewind->states[rewind->count] = state;
}

/* Make room for another one */
static void compress(rewind_buffer_t *rewind)
{
   unsigned i;
   double expected    = rewind->interval * rewind->factor * (1 + rewind->factor);
   double max_error   = 1.5;
   unsigned candidate = 0;   /* unless another one is much too close to the others */

   for (i = rewind->count - 2; i > 0 && i < rewind->count; i--)
      if (rewind->uncompressed > rewind->capacity || i < rewind->capacity - rewind->uncompressed)
      {
         double error;

         expected *= rewind->factor;
         error     = expected / (rewind->states[i + 1]->cycles - rewind->states[i - 1]->cycles);
         if (error > max_error)
         {
            max_error = error;
            candidate = i;
         }
      }
   drop(rewind, candidate);
}

/* An empty one at the end, which is the current one then */
static rewind_state_t *append(rewind_buffer_t *rewind)
{
   rewind_state_t *state;

   if (!rewind->capacity)
      return NULL;
   if (rewind->count == rewind->capacity)
      compress(rewind);

   if (!(state = rewind->states[rewind->count]))
   {
      if (!(state = (rewind_state_t*)malloc(sizeof(*state))))
         return NULL;
      serializer_init(&state->data);
      rewind->states[rewind->count] = state;
   }
   rewind->current = (int)rewind->count++;
   serializer_rewind(&state->data);
   return state;
}

static void remove_last(rewind_buffer_t *rewind)
{
   rewind->current = (int)--rewind->count - 1;
}

/* ---------------------------------------------------------------------- */
/* Going back and forth                                                   */
/* ---------------------------------------------------------------------- */

static uint32_t get_scanlines(const machine_t *machine)
{
   const uint32_t lines = tia_scanlines_last_frame(&machine->tia);

   return lines < 240 ? 240 : lines;
}

bool rewind_add(rewind_buffer_t *rewind, machine_t *machine, const char *message,
                bool only_if_due)
{
   rewind_state_t *state;
   const uint64_t now = machine->system.cycles;

   if (only_if_due && rewind->current >= 0)
   {
      uint32_t interval = rewind->interval;

      /* Those that are meant as frames depend on their length */
      if (interval <= FRAME * 30)
         interval = interval * get_scanlines(machine) / 262;
      if (now - rewind_current_cycles(rewind) < interval)
         return false;
   }

   rewind->count = (unsigned)(rewind->current + 1);
   if (!(state = append(rewind)))
      return false;

   if (!machine_save_state(machine, &state->data) ||
         !tia_save_display(&machine->tia, &state->data))
   {
      remove_last(rewind);
      return false;
   }
   strlcpy(state->message, message, sizeof(state->message));
   state->cycles      = now;
   rewind->is_between = only_if_due;
   return true;
}

void rewind_time_text(const machine_t *machine, int64_t cycles, char text[40])
{
   static const char *const names[5] = { "cycle", "scanline", "frame", "second", "minute" };
   const uint32_t scanlines = get_scanlines(machine);
   const uint32_t second    = scanlines <= 287 ? 1193182 : 1182298;
   const uint64_t time      = (uint64_t)(cycles < 0 ? -cycles : cycles);
   uint64_t units[5];
   unsigned long number;
   int i;

   units[0] = 1;
   units[1] = 76;
   units[2] = 76 * scanlines;
   units[3] = second;
   units[4] = second * 60;

   /* Use the lower unit up to twice the next one, except for an exact match */
   for (i = 0; i < 4; i++)
      if (!time || (time < units[i + 1] * 2 && time % units[i + 1]))
         break;

   number = (unsigned long)(time / units[i]);
   sprintf(text, "%lu %s%s", number, names[i], number != 1 ? "s" : "");
}

static void load_current(rewind_buffer_t *rewind, machine_t *machine, bool tell_message,
      char *text)
{
   char time[40];
   rewind_state_t *state = rewind->states[rewind->current];
   const int64_t passed  = (int64_t)(machine->system.cycles - state->cycles);

   serializer_set_position(&state->data, 0);
   if (machine_load_state(machine, &state->data))
      tia_load_display(&machine->tia, &state->data);

   rewind_time_text(machine, passed, time);
   sprintf(text, "%s%s [%u/%u]", !passed ? "No wind" : passed > 0 ? "Rewind " : "Unwind ",
         passed ? time : "", rewind_position(rewind), rewind->count);
   if (tell_message && state->message[0])
      sprintf(text + strlen(text), " (%s)", state->message);
}

unsigned rewind_back(rewind_buffer_t *rewind, machine_t *machine, unsigned count, char *text)
{
   unsigned i;

   for (i = 0; i < count && !rewind_at_first(rewind); i++)
      if (rewind->is_between)
         rewind->is_between = false;   /* back to the last one */
      else
         rewind->current--;

   if (i)
      load_current(rewind, machine, i == 1, text);
   else
      strcpy(text, "Rewind not possible");
   return i;
}

unsigned rewind_forward(rewind_buffer_t *rewind, machine_t *machine, unsigned count, char *text)
{
   const unsigned left = rewind->count - rewind_position(rewind);

   if (count > left)
      count = left;
   if (count)
   {
      rewind->current += (int)count;
      load_current(rewind, machine, count == 1, text);
   }
   else
      strcpy(text, "Unwind not possible");
   return count;
}

/* ---------------------------------------------------------------------- */
/* All of them                                                            */
/* ---------------------------------------------------------------------- */

bool rewind_save_all(const rewind_buffer_t *rewind, const char *path, char *text)
{
   serializer_t out;
   unsigned i;
   bool ok;

   if (!rewind->count)
   {
      strcpy(text, "Nothing to save");
      return false;
   }
   if (!serializer_open(&out, path, SERIALIZER_READ_WRITE_TRUNC))
   {
      strcpy(text, "Can't save to all states file");
      return false;
   }

   serializer_put_string(&out, MACHINE_STATE_HEADER, strlen(MACHINE_STATE_HEADER));
   serializer_put_short(&out, (uint16_t)rewind->count);
   for (i = 0; i < rewind->count; i++)
   {
      rewind_state_t *state = rewind->states[i];
      const size_t size     = serializer_size(&state->data);

      serializer_put_int(&out, (uint32_t)size);
      serializer_put_byte_array(&out, serializer_data(&state->data), size);
      serializer_put_string(&out, state->message, strlen(state->message));
      serializer_put_long(&out, state->cycles);
   }
   ok = serializer_ok(&out);
   serializer_free(&out);

   if (ok)
      sprintf(text, "Saved %u states", rewind->count);
   else
      strcpy(text, "Error saving all states");
   return ok;
}

bool rewind_load_all(rewind_buffer_t *rewind, machine_t *machine, const char *path, char *text)
{
   serializer_t in;
   char header[sizeof(MACHINE_STATE_HEADER) + 1];
   char message[REWIND_TEXT_SIZE];
   size_t file_size;
   unsigned i, count;
   bool ok = true;

   if (!serializer_open(&in, path, SERIALIZER_READ_ONLY))
   {
      strcpy(text, "Can't load from all states file");
      return false;
   }

   rewind_clear(rewind);
   serializer_get_string(&in, header, sizeof(header));
   if (!serializer_ok(&in) || strcmp(header, MACHINE_STATE_HEADER) != 0)
   {
      serializer_free(&in);
      strcpy(text, "Incompatible all states file");
      return false;
   }

   file_size = serializer_size(&in);
   count     = serializer_get_short(&in);
   for (i = 0; i < count && ok; i++)
   {
      const uint32_t size   = serializer_get_int(&in);
      rewind_state_t *state = append(rewind);
      uint8_t *data         = state && size <= file_size ?
         serializer_reserve(&state->data, size) : NULL;

      if (!data)
      {
         ok = false;
         break;
      }
      serializer_get_byte_array(&in, data, size);
      serializer_get_string(&in, state->message, sizeof(state->message));
      state->cycles = serializer_get_long(&in);
      ok            = serializer_ok(&in);
   }
   serializer_free(&in);

   if (!ok || !rewind->count)
   {
      rewind_clear(rewind);
      strcpy(text, "Error loading all states");
      return false;
   }

   load_current(rewind, machine, false, message);
   rewind->is_between = false;
   sprintf(text, "Loaded %u states", count);
   return true;
}
