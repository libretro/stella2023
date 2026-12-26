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

#ifndef PALETTE_H
#define PALETTE_H

#include <stddef.h>
#include <stdint.h>

#include <boolean.h>
#include <retro_common_api.h>

#include "settings.h"
#include "system.h"

RETRO_BEGIN_DECLS

enum palette_type
{
   PALETTE_STANDARD = 0,
   PALETTE_Z26,
   PALETTE_USER,
   PALETTE_CUSTOM,
   PALETTE_NUM_TYPES
};

/* In degrees: the shift between two colors, which depends on the TV, and that
   of the red, green and blue of the custom palette */
#define PALETTE_NTSC_SHIFT      26.2f
#define PALETTE_PAL_SHIFT       31.3f   /* ~= 360 / 11.5 */
#define PALETTE_MAX_PHASE_SHIFT 4.5f
#define PALETTE_MAX_RGB_SHIFT   22.5f

/* The colors of the NTSC, PAL and SECAM TVs in such a file, 3 bytes each */
#define PALETTE_FILE_SIZE       ((128 + 128 + 8) * 3)

typedef struct palette
{
   /* For the custom palette */
   float phase_ntsc;
   float phase_pal;
   float scale[3];         /* of red, green and blue, 1 is normal */
   float shift[3];

   /* For all of them, from -1 to 1 */
   float hue;
   float saturation;
   float contrast;
   float brightness;
   float gamma;

   bool has_user;
   uint32_t user[3][128];
} palette_t;

void palette_init(palette_t *palette, const settings_t *settings);

/* The contents of a palette file; false if it isn't one. */
bool palette_load_user(palette_t *palette, const uint8_t *data, size_t size);

/* The standard one if there is no user palette, or for an unknown name. */
enum palette_type palette_type_from_name(const palette_t *palette, const char *name);
const char *palette_type_name(enum palette_type type);

/* All colors as 0x00RRGGBB, by the values that the TIA uses. The odd ones are
   the same in grey. */
void palette_get(const palette_t *palette, enum palette_type type,
      enum console_timing timing, uint32_t colors[256]);

RETRO_END_DECLS

#endif /* PALETTE_H */
