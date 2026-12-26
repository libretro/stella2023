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

#ifndef INPUT_NAMES_H
#define INPUT_NAMES_H

#include <boolean.h>
#include <retro_common_api.h>

#include "json_text.h"

RETRO_BEGIN_DECLS

/*
  How events, keys, modes and joystick controls are written in the settings.
*/

/* "NoType" for what isn't an event */
const char *event_name(int event);
/* Also knows older names; EVENT_NoType if there is no such event. */
int event_from_name(const rjson_span_t *text);

/* "unknown" for other keys; KBDK_UNKNOWN for other names */
const char *key_name(int key);
int key_from_name(const rjson_span_t *text);
bool key_has_name(int key);

/* One name, or a list of them unless there is exactly one */
void modifiers_write(struct json_writer *out, int modifiers);
int modifiers_read(const rjson_span_t *text);

/* An enum event_mode; -1 for other names */
const char *event_mode_name(int mode);
int event_mode_from_name(const rjson_span_t *text);

/* JOY_NONE is null, as well as whatever can't be read. */
void joy_axis_write(struct json_writer *out, int axis);
int joy_axis_read(const rjson_span_t *text);
void joy_dir_write(struct json_writer *out, int dir);
int joy_dir_read(const rjson_span_t *text);
const char *joy_hat_dir_name(int dir);
int joy_hat_dir_read(const rjson_span_t *text);

RETRO_END_DECLS

#endif /* INPUT_NAMES_H */
