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

#ifndef CART_MVC_H
#define CART_MVC_H

#include <stddef.h>
#include <stdint.h>

#include <boolean.h>
#include <retro_common_api.h>

#include "cartridge.h"

/*
  MovieCart by Rob Bairos: 1K of memory that is repeated in all of the 4K, and
  filled with the pictures and the sound of a film while the program in it
  plays them. The film is read from its file, a field of 4K at a time.
*/

RETRO_BEGIN_DECLS

#define CART_MVC_FIELD_SIZE 4096

typedef struct cart_mvc_inputs
{
   bool bw, fire, select, reset;
   bool right, left, up, down;
} cart_mvc_inputs_t;

typedef struct cart_mvc
{
   cartridge_t base;

   char *path;
   serializer_t file;
   size_t file_size;

   const uint8_t *volume_scale;
   const uint8_t *graph_override;   /* what is drawn over the picture, or NULL */

   /* Where the next bytes of the field are in 'fields' */
   uint16_t audio;
   uint16_t graph;
   uint16_t timecode;
   uint16_t color;
   uint16_t color_bk;

   uint8_t visible_lines;
   uint8_t vsync_lines;
   uint8_t blank_lines;
   uint8_t overscan_lines;
   uint8_t embedded_frame;

   uint8_t title_state;
   int32_t title_cycles;

   int32_t frame_number;
   uint8_t state;
   uint8_t lines;
   uint8_t mode;
   uint8_t bright;
   uint8_t volume;
   uint8_t mute;
   uint8_t force_color;
   uint8_t draw_level_bars;         /* for so many frames */
   uint8_t draw_timecode;
   uint8_t joy_repeat;
   uint8_t direction_value;
   uint8_t buttons_value;
   uint8_t first_audio_value;
   uint8_t a10_count;
   int8_t speed;
   bool a7;
   bool a10;
   bool playing;
   bool odd;
   bool buffer_index;

   cart_mvc_inputs_t inputs;
   cart_mvc_inputs_t last_inputs;

   uint8_t rom[1024];
   uint8_t fields[2][CART_MVC_FIELD_SIZE];
} cart_mvc_t;

extern const cartridge_ops_t cart_mvc_ops;

/* The file it is played from. False if there is no memory */
bool cart_mvc_set_path(cart_mvc_t *cart, const char *path);

RETRO_END_DECLS

#endif
