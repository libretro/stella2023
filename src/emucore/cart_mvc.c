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

#include "cart_mvc.h"

/* What is drawn over the picture, for 3 seconds */
#define OSD_FRAMES      180
#define COLOR_BLUE      0x9a
#define TIMECODE_HEIGHT 12
#define LABEL_LINE      21    /* where they start, counted from the bottom */
#define BARS_LINE       7

#define BACK_SECONDS    10
#define TITLE_CYCLES    1000000

#define NUM_LEVELS      11    /* of volume and brightness */
#define DEFAULT_LEVEL   6

#define NUM_FIELD_BYTES (2 * CART_MVC_FIELD_SIZE)

enum { MODE_VOLUME = 0, MODE_BRIGHT, MODE_TIME, NUM_MODES };

enum { TITLE_DISPLAY = 0, TITLE_EXITING, TITLE_STREAM };

/* Of the program in 'kernel': the operands it is given, and what it jumps to */
enum
{
   at_transport_direction   = 0x880,
   at_transport_buttons     = 0x894,
   at_right_line            = 0x948,
   at_set_gdata6            = 0x948,
   at_set_aud_right         = 0x94e,
   at_set_gdata9            = 0x950,
   at_set_gcol9             = 0x954,
   at_set_gcol6             = 0x956,
   at_set_gdata5            = 0x95a,
   at_set_gcol5             = 0x95e,
   at_set_gdata8            = 0x962,
   at_set_colubk_r          = 0x966,
   at_set_gcol7             = 0x96a,
   at_set_gdata7            = 0x96e,
   at_set_gcol8             = 0x972,
   at_set_gdata1            = 0x982,
   at_set_gcol1             = 0x988,
   at_set_aud_left          = 0x98c,
   at_set_gdata4            = 0x990,
   at_set_gcol4             = 0x992,
   at_set_gdata0            = 0x994,
   at_set_gcol0             = 0x998,
   at_set_gdata3            = 0x99c,
   at_set_colupf_l          = 0x9a0,
   at_set_gcol2             = 0x9a4,
   at_set_gdata2            = 0x9a8,
   at_set_gcol3             = 0x9ac,
   at_pick_continue         = 0x9be,
   at_end_lines             = 0xa80,
   at_set_aud_endlines      = 0xa80,
   at_set_overscan_size     = 0xa9a,
   at_set_vsync_size        = 0xaa3,
   at_set_vblank_size       = 0xab0,
   at_pick_extra_lines      = 0xab9,
   at_pick_transport        = 0xac6,
   at_title_gap1            = 0xb2c,
   at_title_gap2            = 0xb40,
   at_title_loop            = 0xb50,
   at_audio_bank            = 0xb80
};

/* How loud each step of the sound is, for each level */
static const uint8_t scales[NUM_LEVELS][16] = {
   {  8,  8,  8,  8,  8,  8,  8,  8,  8,  8,  8,  8,  8,  8,  8,  8 },
   {  6,  6,  7,  7,  7,  7,  7,  7,  8,  8,  8,  8,  8,  8,  9,  9 },
   {  5,  5,  6,  6,  6,  7,  7,  7,  8,  8,  8,  9,  9,  9, 10, 10 },
   {  4,  4,  5,  5,  6,  6,  7,  7,  8,  8,  9,  9, 10, 10, 11, 11 },
   {  3,  3,  4,  5,  5,  6,  7,  7,  8,  9,  9, 10, 11, 11, 12, 13 },
   {  1,  2,  3,  4,  5,  5,  6,  7,  8,  9, 10, 10, 11, 12, 13, 14 },
   {  0,  1,  2,  3,  4,  5,  6,  7,  8,  9, 10, 11, 12, 13, 14, 15 },
   {  0,  0,  0,  1,  3,  4,  5,  7,  8, 10, 11, 12, 14, 15, 15, 15 },
   {  0,  0,  0,  0,  1,  3,  5,  7,  8, 10, 12, 14, 15, 15, 15, 15 },
   {  0,  0,  0,  0,  0,  2,  4,  6,  9, 11, 13, 15, 15, 15, 15, 15 },
   {  0,  0,  0,  0,  0,  1,  3,  6,  9, 12, 14, 15, 15, 15, 15, 15 }
};

/* The lowest bit doesn't matter */
static const uint8_t shift_bright[16 + NUM_LEVELS - 1] = {
     0,   0,   0,   0,   0,   0,   0,   1,   2,   3,   4,   5,   6,
     7,   8,   9,  10,  11,  12,  13,  14,  15,  15,  15,  15,  15
};

static const uint8_t kernel[1024] = {
   133,   2, 185,  50, 248, 133,  27, 185,  62, 248, 133,  28, 185,  74, 248, 133,
    27, 185,  86, 248, 133, 135, 185,  98, 248, 190, 110, 248, 132, 136, 164, 135,
   132,  28, 133,  27, 134,  28, 134,  27, 164, 136, 102, 137, 176, 210, 136,  16,
   207,  96,   0,   1,   1,   1,   0,   0,  48,  48,  50,  53,  56,  48, 249, 129,
   129, 128, 248,   0,  99, 102, 102, 102, 230,  99, 140, 252, 140, 136, 112,   0,
   192,  97,  99, 102, 102, 198, 198, 198, 248, 198, 248,   0, 193,  32,  48,  24,
    24,  25,  24,  24,  24,  24, 126,   0, 249,  97,  97,  97,  97, 249,   0,   0,
     0,   0,   0,   0, 248, 128, 128, 224, 128, 248, 255, 255, 255, 255, 255, 255,
   173, 128,   2,  74,  74,  74, 133, 129, 234, 133, 128, 133, 128, 133, 128, 133,
   128,  76,  72, 249, 165,  12,  10, 173, 130,   2,  42,  41,  23, 133, 129, 234,
   133, 128, 133, 128, 133, 128,  76,  72, 249, 255, 255, 255, 255, 255, 255, 255,
   255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
   255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
   255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
   255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
   255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
   255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
   255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
   255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
   255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
   255, 255, 255, 255, 255, 255, 255, 255, 169, 159, 133,  28, 133,  42, 169,   0,
   162, 223, 133,  25, 160,  98, 169, 248, 133,   7, 169, 231, 133,  27, 169, 242,
   133,   6, 169, 247, 133,  28, 169,   0, 133,   9, 169, 172, 133,   6, 169, 253,
   133,  27, 169, 216, 133,   7, 134,  27, 132,   6, 169,   0, 133,   9, 133,  43,
   169,   0, 169, 207, 133,  42, 133,  28, 169,  54, 133,   7, 169,   0, 133,  25,
   162, 191, 160, 114, 169, 243, 133,  27, 169,  66, 133,   6, 169, 239, 133,  28,
   169,   0, 133,   8, 169, 238, 133,   6, 169, 251, 133,  27, 169, 182, 133,   7,
   134,  27, 132,   6, 169,   0, 133,   8, 169, 128, 133,  32, 133,  33,  76,  72,
   249, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
   255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
   255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
   255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
   120, 216, 162, 255, 154, 169,   0, 149,   0, 202, 208, 251, 169, 128, 133, 130,
   169, 251, 133, 131, 169,   1, 133,  37, 133,  38, 169,   3, 133,   4, 133,   5,
   133,   2, 162,   4, 133, 128, 202, 208, 251, 133, 128, 133,  16, 133,  17, 169,
   208, 133,  32, 169, 224, 133,  33, 133,   2, 133,  42, 165, 132, 106, 106, 133,
     6, 133,   7, 169,  85, 133, 137,  32,   0, 251, 176, 239, 169,   0, 133,   9,
   133,  37, 133,  27, 133,  16, 234, 133,  17, 133,  28, 133,  27, 133,  28, 169,
     6, 133,   4, 169,   2, 133,   5, 169,   1, 133,  38, 169,   0, 133,  32, 169,
   240, 133,  33, 133,  42, 162,   5, 202, 208, 253, 133,  43,  76, 128, 250, 255,
   169,   0, 162,   0, 160,   0, 132,  27, 132,  28, 133,  25, 132,  27, 169, 207,
   133,  13, 169,  51, 133,  14, 169, 204, 133,  15, 162,  29,  32, 201, 250, 169,
     2, 133,   0, 162,   3,  32, 201, 250, 169,   0, 133,   0, 169,   2, 133,   1,
   162,  37,  32, 201, 250, 162,   0, 134,   1, 162,   0, 240,   9,  32, 201, 250,
   234, 234, 133, 128, 133, 128,  76, 148, 248, 133,   2, 169,   0, 177, 130, 133,
    25, 165, 129, 240,   5, 198, 129, 173, 128,  20, 200, 202, 208, 235,  96, 255,
   255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
   255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
   162,  30,  32,  82, 251, 169,   2, 133,   0, 162,   3,  32,  82, 251, 169,   0,
   133,   0, 169,   2, 133,   1, 162,  37,  32,  82, 251, 169,   0, 133,   1, 198,
   132, 165, 132, 133, 133, 160, 255, 162,  30,  32,  88, 251, 162,  54,  32,  82,
   251, 160,  11,  32,   0, 248, 169,   0, 133,  27, 133,  28, 133,  27, 133,  28,
   162,  54,  32,  82, 251, 165, 132, 133, 133, 160,   1, 162,  30,  32,  88, 251,
    56,  96, 169,   0, 133, 133, 160,   0, 132, 134,  24, 165, 133, 101, 134, 133,
   133, 133,   2, 133,   9, 202, 208, 242,  96, 255, 255, 255, 255, 255, 255, 255,
   255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
   255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
   255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
   255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
   255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
   255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
   255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
   255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
   255, 255, 255, 255, 255, 255, 255, 255, 255, 255,   0, 250,   0, 250,   0, 250
};

/* Five bytes a line, in the lines of the even and of the odd fields */
static const uint8_t bright_label_even[70] = {
     0,   0,   0,   0,   0,
     0,   0,   0,   0,   0,
     0,   0,   0,   0,   0,
     0, 225,  48,  12, 252,
     6, 140, 231,  96,   0,
     0, 113,  48,  12,  96,
     6, 140, 192,  96,   0,
     0, 225,  49,  15,  96,
     6, 152, 195,  96,   0,
     0,  49,  48,  12,  96,
     6, 140, 231,  96,   0,
     0, 225,  48,  12,  96,
     0,   0,   0,   0,   0,
     0,   0,   0,   0,   0
};

static const uint8_t bright_label_odd[70] = {
     0,   0,   0,   0,   0,
     0,   0,   0,   0,   0,
     7, 252, 126,  99,   0,
     0, 113,  48,  12,  96,
     6, 140, 192,  96,   0,
     0,  97,  49,  12,  96,
     7, 248, 223, 224,   0,
     0, 113,  49,  12,  96,
     6, 156, 195,  96,   0,
     0, 113,  48,  12,  96,
     7, 142, 127,  96,   0,
     0,   0,   0,   0,   0,
     0,   0,   0,   0,   0,
     0,   0,   0,   0,   0
};

static const uint8_t volume_label_even[70] = {
     0,   0,   0,   0,   0,
     0,   0,   0,   0,   0,
     0,   0,   0,   0,   0,
     0, 199, 192,  14, 254,
   113, 112,  99, 112,   0,
     0, 140, 192,  14, 192,
    51,  48,  99, 240,   0,
     0,  28, 192,  15, 254,
    31,  48,  99, 240,   0,
     0,  12, 192,  15, 192,
    30, 112, 119, 176,   0,
     0,   7, 252,  12, 254,
     0,   0,   0,   0,   0,
     0,   0,   0,   0,   0
};

static const uint8_t volume_label_odd[70] = {
     0,   0,   0,   0,   0,
     0,   0,   0,   0,   0,
    97, 224,  99, 112,   0,
     0, 142, 192,  14, 192,
    51, 112,  99, 112,   0,
     0,  28, 192,  15, 192,
    59,  48,  99, 240,   0,
     0,  28, 192,  15, 192,
    30, 112,  99, 176,   0,
     0,  14, 192,  13, 192,
    14, 224,  62,  48,   0,
     0,   0,   0,   0,   0,
     0,   0,   0,   0,   0,
     0,   0,   0,   0,   0
};

/* 8 lines for each level */
static const uint8_t level_bars_even[440] = {
     0,   0,   0,   0,   0, 127, 127, 127, 127, 127,  65,  65,  65,  65,  65,  65,  65,  65,  65,  65,
    65,  65,  65,  65,  65,  65,  65,  65,  65,  65, 127, 127, 127, 127, 127,   0,   0,   0,   0,   0,
     0,   0,   0,   0,   0, 127, 127, 127, 127, 127,  65,  65,  65,  65,  65, 127,  65,  65,  65,  65,
    65,  65,  65,  65,  65, 127,  65,  65,  65,  65, 127, 127, 127, 127, 127,   0,   0,   0,   0,   0,
     0,   0,   0,   0,   0, 127, 127, 127, 127, 127, 127,  65,  65,  65,  65, 127,  65,  65,  65,  65,
   127,  65,  65,  65,  65, 127,  65,  65,  65,  65, 127, 127, 127, 127, 127,   0,   0,   0,   0,   0,
     0,   0,   0,   0,   0, 127, 127, 127, 127, 127, 127,  65,  65,  65,  65, 127, 127,  65,  65,  65,
   127,  65,  65,  65,  65, 127, 127,  65,  65,  65, 127, 127, 127, 127, 127,   0,   0,   0,   0,   0,
     0,   0,   0,   0,   0, 127, 127, 127, 127, 127, 127, 127,  65,  65,  65, 127, 127,  65,  65,  65,
   127, 127,  65,  65,  65, 127, 127,  65,  65,  65, 127, 127, 127, 127, 127,   0,   0,   0,   0,   0,
     0,   0,   0,   0,   0, 127, 127, 127, 127, 127, 127, 127,  65,  65,  65, 127, 127, 127,  65,  65,
   127, 127,  65,  65,  65, 127, 127, 127,  65,  65, 127, 127, 127, 127, 127,   0,   0,   0,   0,   0,
     0,   0,   0,   0,   0, 127, 127, 127, 127, 127, 127, 127, 127,  65,  65, 127, 127, 127,  65,  65,
   127, 127, 127,  65,  65, 127, 127, 127,  65,  65, 127, 127, 127, 127, 127,   0,   0,   0,   0,   0,
     0,   0,   0,   0,   0, 127, 127, 127, 127, 127, 127, 127, 127,  65,  65, 127, 127, 127, 127,  65,
   127, 127, 127,  65,  65, 127, 127, 127, 127,  65, 127, 127, 127, 127, 127,   0,   0,   0,   0,   0,
     0,   0,   0,   0,   0, 127, 127, 127, 127, 127, 127, 127, 127, 127,  65, 127, 127, 127, 127,  65,
   127, 127, 127, 127,  65, 127, 127, 127, 127,  65, 127, 127, 127, 127, 127,   0,   0,   0,   0,   0,
     0,   0,   0,   0,   0, 127, 127, 127, 127, 127, 127, 127, 127, 127,  65, 127, 127, 127, 127, 127,
   127, 127, 127, 127,  65, 127, 127, 127, 127, 127, 127, 127, 127, 127, 127,   0,   0,   0,   0,   0,
     0,   0,   0,   0,   0, 127, 127, 127, 127, 127, 127, 127, 127, 127, 127, 127, 127, 127, 127, 127,
   127, 127, 127, 127, 127, 127, 127, 127, 127, 127, 127, 127, 127, 127, 127,   0,   0,   0,   0,   0
};

static const uint8_t level_bars_odd[440] = {
   127, 127, 127, 127, 127,  65,  65,  65,  65,  65,  65,  65,  65,  65,  65,  65,  65,  65,  65,  65,
    65,  65,  65,  65,  65, 127, 127, 127, 127, 127,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
   127, 127, 127, 127, 127, 127,  65,  65,  65,  65,  65,  65,  65,  65,  65, 127,  65,  65,  65,  65,
    65,  65,  65,  65,  65, 127, 127, 127, 127, 127,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
   127, 127, 127, 127, 127, 127,  65,  65,  65,  65, 127,  65,  65,  65,  65, 127,  65,  65,  65,  65,
   127,  65,  65,  65,  65, 127, 127, 127, 127, 127,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
   127, 127, 127, 127, 127, 127, 127,  65,  65,  65, 127,  65,  65,  65,  65, 127, 127,  65,  65,  65,
   127,  65,  65,  65,  65, 127, 127, 127, 127, 127,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
   127, 127, 127, 127, 127, 127, 127,  65,  65,  65, 127, 127,  65,  65,  65, 127, 127,  65,  65,  65,
   127, 127,  65,  65,  65, 127, 127, 127, 127, 127,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
   127, 127, 127, 127, 127, 127, 127, 127,  65,  65, 127, 127,  65,  65,  65, 127, 127, 127,  65,  65,
   127, 127,  65,  65,  65, 127, 127, 127, 127, 127,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
   127, 127, 127, 127, 127, 127, 127, 127,  65,  65, 127, 127, 127,  65,  65, 127, 127, 127,  65,  65,
   127, 127, 127,  65,  65, 127, 127, 127, 127, 127,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
   127, 127, 127, 127, 127, 127, 127, 127, 127,  65, 127, 127, 127,  65,  65, 127, 127, 127, 127,  65,
   127, 127, 127,  65,  65, 127, 127, 127, 127, 127,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
   127, 127, 127, 127, 127, 127, 127, 127, 127,  65, 127, 127, 127, 127,  65, 127, 127, 127, 127,  65,
   127, 127, 127, 127,  65, 127, 127, 127, 127, 127,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
   127, 127, 127, 127, 127, 127, 127, 127, 127, 127, 127, 127, 127, 127,  65, 127, 127, 127, 127, 127,
   127, 127, 127, 127,  65, 127, 127, 127, 127, 127,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
   127, 127, 127, 127, 127, 127, 127, 127, 127, 127, 127, 127, 127, 127, 127, 127, 127, 127, 127, 127,
   127, 127, 127, 127, 127, 127, 127, 127, 127, 127,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0
};

/* Everything that can be drawn over the picture, for the states */
typedef struct override_table
{
   const uint8_t *data;
   size_t size;
} override_table_t;

static const override_table_t override_tables[] = {
   { bright_label_even, sizeof(bright_label_even) },
   { bright_label_odd,  sizeof(bright_label_odd) },
   { volume_label_even, sizeof(volume_label_even) },
   { volume_label_odd,  sizeof(volume_label_odd) },
   { level_bars_even,   sizeof(level_bars_even) },
   { level_bars_odd,    sizeof(level_bars_odd) }
};

#define NUM_OVERRIDES (sizeof(override_tables) / sizeof(override_tables[0]))

#define write_rom(cart, address, value) \
   ((void)((cart)->rom[(address) & 1023] = (uint8_t)(value)))

/* A jump in the program goes there */
static void write_jump(cart_mvc_t *cart, uint16_t address, uint16_t target)
{
   write_rom(cart, address + 1, target & 0xff);
   write_rom(cart, address + 2, (target >> 8) | 0x10);
}

/* The next byte of the field from one of the positions in it */
static uint8_t read_field(const cart_mvc_t *cart, uint16_t *position)
{
   const uint16_t at = *position;

   *position = (uint16_t)((at + 1) % NUM_FIELD_BYTES);
   return cart->fields[at / CART_MVC_FIELD_SIZE][at % CART_MVC_FIELD_SIZE];
}

static uint8_t read_graph(cart_mvc_t *cart)
{
   return cart->graph_override ? *cart->graph_override++ : read_field(cart, &cart->graph);
}

/* Goes to the start of the field in one of the buffers, where its header is:
     "MVC" and 0, the format, the time (hour, minute, second, frame), the lines
     of vsync, vblank, overscan and picture, the rate
   and then the sound of every line, 5 bytes a line of graphics and of colors,
   one of background color, and 60 bytes with the picture of the time.
   Older films don't have the lines, and the time comes before the colors. */
static void start_field(cart_mvc_t *cart, bool index)
{
   unsigned lines;
   const uint8_t *header = cart->fields[index ? 0 : 1];
   const unsigned start  = index ? 0 : CART_MVC_FIELD_SIZE;
   const bool is_new     = (header[4] & 0x80) != 0;

   if (is_new)
   {
      cart->embedded_frame = header[8] + 1;
      cart->vsync_lines    = header[9];
      cart->blank_lines    = header[10];
      cart->overscan_lines = header[11];
      cart->visible_lines  = header[12];
   }
   else
   {
      cart->embedded_frame = header[6];
      cart->vsync_lines    = 3;
      cart->blank_lines    = 37;
      cart->overscan_lines = 30;
      cart->visible_lines  = 192;
   }

   lines = cart->vsync_lines + cart->blank_lines + cart->overscan_lines + cart->visible_lines;
   cart->audio = (uint16_t)(start + (is_new ? 14 : 7));
   cart->graph = (uint16_t)(cart->audio + lines);
   if (is_new)
   {
      cart->color    = cart->graph + 5 * cart->visible_lines;
      cart->color_bk = cart->color + 5 * cart->visible_lines;
      cart->timecode = cart->color_bk + cart->visible_lines;
   }
   else
   {
      cart->timecode = cart->graph + 5 * cart->visible_lines;
      cart->color    = cart->timecode + 60;
      cart->color_bk = cart->color + 5 * cart->visible_lines;
   }

   if (!cart->odd)
      cart->color_bk++;
}

/* The two fields are half a line apart, one of them has none at an end */
static void blank_partial_line(cart_mvc_t *cart, bool top)
{
   int i;
   uint8_t *fields     = cart->fields[0];
   const unsigned line = cart->color + (top || !cart->visible_lines
                                        ? 0 : 5 * (cart->visible_lines - 1));

   for (i = 0; i < 5; i++)
      fields[(line + i) % NUM_FIELD_BYTES] = 0;
   fields[cart->color_bk % NUM_FIELD_BYTES] = 0;
}

static bool load_field(cart_mvc_t *cart, uint32_t number, bool index)
{
   if (!serializer_is_open(&cart->file)
         || number >= cart->file_size / CART_MVC_FIELD_SIZE)
      return false;

   serializer_set_position(&cart->file, (size_t)number * CART_MVC_FIELD_SIZE);
   serializer_get_byte_array(&cart->file, cart->fields[index ? 0 : 1], CART_MVC_FIELD_SIZE);
   return true;
}

static void write_color(cart_mvc_t *cart, uint16_t address, uint8_t color)
{
   color = (color & 0xf0) | shift_bright[(color & 0x0f) + cart->bright];
   if (cart->force_color)
      color = cart->force_color;
   if (cart->inputs.bw)
      color &= 0x0f;

   write_rom(cart, address, color);
}

static void write_audio_data(cart_mvc_t *cart, uint16_t address, uint8_t value)
{
   write_rom(cart, address, cart->volume_scale[value & 0x0f]);
}

static void write_audio(cart_mvc_t *cart, uint16_t address)
{
   write_audio_data(cart, address, read_field(cart, &cart->audio));
}

/* The operands for one side of a line: the sound, five bytes of graphics with
   their colors, and one color for the background */
static void fill_line(cart_mvc_t *cart, uint16_t audio, const uint16_t *graph,
                      const uint16_t *color, uint16_t background)
{
   int i;

   write_audio(cart, audio + 1);
   for (i = 0; i < 5; i++)
      write_rom(cart, graph[i] + 1, read_graph(cart));
   for (i = 0; i < 5; i++)
      write_color(cart, color[i] + 1, read_field(cart, &cart->color));

   if (cart->force_color)
      write_rom(cart, background + 1, 0);
   else
      write_color(cart, background + 1, read_field(cart, &cart->color_bk));
}

static void fill_right_line(cart_mvc_t *cart)
{
   static const uint16_t graph[5] = {
      at_set_gdata5, at_set_gdata6, at_set_gdata7, at_set_gdata8, at_set_gdata9
   };
   static const uint16_t color[5] = {
      at_set_gcol5, at_set_gcol6, at_set_gcol7, at_set_gcol8, at_set_gcol9
   };

   fill_line(cart, at_set_aud_right, graph, color, at_set_colubk_r);
}

static void fill_left_line(cart_mvc_t *cart, bool again)
{
   static const uint16_t graph[5] = {
      at_set_gdata0, at_set_gdata1, at_set_gdata2, at_set_gdata3, at_set_gdata4
   };
   static const uint16_t color[5] = {
      at_set_gcol0, at_set_gcol1, at_set_gcol2, at_set_gcol3, at_set_gcol4
   };

   fill_line(cart, at_set_aud_left, graph, color, at_set_colupf_l);
   write_jump(cart, at_pick_continue, again ? at_right_line : at_end_lines);
}

static void fill_end_lines(cart_mvc_t *cart)
{
   write_audio(cart, at_set_aud_endlines + 1);
   if (!cart->odd)
      cart->first_audio_value = read_field(cart, &cart->audio);

   /* The even field has a line more after vblank */
   write_rom(cart, at_set_vsync_size + 1, cart->vsync_lines);
   write_rom(cart, at_set_overscan_size + 1, cart->overscan_lines - (cart->odd ? 1 : 0));
   write_rom(cart, at_set_vblank_size + 1, cart->blank_lines - 1);
   write_rom(cart, at_pick_extra_lines + 1, cart->odd ? 0 : 1);

   write_jump(cart, at_pick_transport,
              cart->buffer_index ? at_transport_buttons : at_transport_direction);
}

static void fill_blank_lines(cart_mvc_t *cart)
{
   uint8_t i;
   const uint8_t total = (uint8_t)(cart->overscan_lines + cart->vsync_lines
                                 + cart->blank_lines - 1);

   cart->odd = (cart->embedded_frame & 1) != 0;
   if (cart->odd)
   {
      write_audio_data(cart, at_audio_bank, cart->first_audio_value);
      for (i = 1; i < total + 1; i++)
      {
         write_audio(cart, at_audio_bank + i);
         if (i == 255)
            break;
      }
   }
   else
      for (i = 0; i < total - 1; i++)
         write_audio(cart, at_audio_bank + i);
}

/* The program tells the state of the joystick and the switches by the number
   of times it changes A10. It has to be the same twice. */
static void read_inputs(cart_mvc_t *cart)
{
   if (cart->buffer_index)
   {
      const uint8_t value = ~cart->a10_count & 0x1e;

      if (value == cart->direction_value)
      {
         cart->inputs.right = (value & 0x10) != 0;
         cart->inputs.left  = (value & 0x08) != 0;
         cart->inputs.down  = (value & 0x04) != 0;
         cart->inputs.up    = (value & 0x02) != 0;
      }
      cart->direction_value = value;
   }
   else
   {
      const uint8_t value = ~cart->a10_count & 0x17;

      if (value == cart->buttons_value)
      {
         cart->inputs.bw     = (value & 0x10) != 0;
         cart->inputs.select = (value & 0x04) != 0;
         cart->inputs.reset  = (value & 0x02) != 0;
         cart->inputs.fire   = (value & 0x01) != 0;
      }
      cart->buttons_value = value;
   }
   cart->a10_count = 0;
}

static void change_level(uint8_t *level, bool down)
{
   if (down)
   {
      if (*level > 0)
         (*level)--;
   }
   else if (*level < NUM_LEVELS - 1)
      (*level)++;
}

static void update_transport(cart_mvc_t *cart)
{
   int8_t step                     = 1;
   const uint8_t last_mode         = cart->mode;
   const cart_mvc_inputs_t *inputs = &cart->inputs;
   const cart_mvc_inputs_t *last   = &cart->last_inputs;

   cart->graph_override = NULL;
   read_inputs(cart);

   if (inputs->reset)
   {
      cart->frame_number  = 0;
      cart->playing       = true;
      cart->draw_timecode = OSD_FRAMES;
      cart->last_inputs   = cart->inputs;
      return;
   }

   if (inputs->up && !last->up)
      cart->mode = cart->mode ? cart->mode - 1 : NUM_MODES - 1;
   else if (inputs->down && !last->down)
      cart->mode = (cart->mode + 1) % NUM_MODES;

   if (inputs->left || inputs->right)
      cart->joy_repeat++;
   else
   {
      cart->joy_repeat = 0;
      cart->speed      = 1;
   }

   if (cart->joy_repeat & 16)
   {
      cart->joy_repeat = 0;
      if (cart->mode == MODE_TIME)
      {
         cart->draw_timecode = OSD_FRAMES;
         if (cart->speed <= 127 - 4)
            cart->speed += 4;
      }
      else
      {
         cart->draw_level_bars = OSD_FRAMES;
         change_level(cart->mode == MODE_VOLUME ? &cart->volume : &cart->bright, inputs->left);
      }
   }

   if (inputs->select && !last->select)
   {
      cart->draw_timecode = OSD_FRAMES;
      cart->frame_number -= 60 * BACK_SECONDS;
      cart->last_inputs   = cart->inputs;
      return;
   }

   if (inputs->fire && !last->fire)
      cart->playing = !cart->playing;

   if (cart->mode != last_mode)
   {
      if (cart->mode == MODE_TIME)
         cart->draw_timecode = OSD_FRAMES;
      else
         cart->draw_level_bars = OSD_FRAMES;
   }

   /* Only one of them */
   if (cart->draw_level_bars > cart->draw_timecode)
      cart->draw_timecode = 0;
   else
      cart->draw_level_bars = 0;

   if (cart->mute)
      cart->mute--;
   cart->volume_scale = scales[cart->playing && !cart->mute ? cart->volume : 0];

   /* A paused film shows the same two fields again and again */
   if (!cart->playing)
      step = (cart->frame_number & 1) ? -1 : 1;
   if (cart->mode == MODE_TIME)
   {
      if (cart->playing)
      {
         if (inputs->right)
            step = cart->speed;
         else if (inputs->left)
            step = -cart->speed;
      }
      else if (inputs->right && !last->right)
         step = 2;
      else if (inputs->left && !last->left)
         step = -2;
   }

   cart->frame_number += step;
   if (cart->frame_number < 0)
   {
      cart->frame_number = cart->frame_number & 1;
      cart->speed        = 1;
      cart->mute         = 4;
   }

   cart->last_inputs = cart->inputs;
}

/* What is drawn over the lines from here on */
static void start_overlay(cart_mvc_t *cart)
{
   if (cart->lines == TIMECODE_HEIGHT - 1 && cart->draw_timecode)
   {
      cart->draw_timecode--;
      cart->force_color = COLOR_BLUE;
      cart->graph       = cart->timecode;
   }

   if (cart->lines == LABEL_LINE && cart->draw_level_bars)
   {
      cart->draw_level_bars--;
      cart->force_color = COLOR_BLUE;
      if (cart->mode == MODE_BRIGHT)
         cart->graph_override = cart->odd ? bright_label_odd : bright_label_even;
      else
         cart->graph_override = cart->odd ? volume_label_odd : volume_label_even;
   }
   else if (cart->lines == BARS_LINE && cart->graph_override)
   {
      /* The label ends where the bars start */
      const unsigned level = cart->mode == MODE_BRIGHT ? cart->bright : cart->volume;

      cart->graph_override = (cart->odd ? level_bars_odd : level_bars_even) + level * 40;
   }
}

/* A7 tells which half of a line the program is in */
static void run_state_machine(cart_mvc_t *cart)
{
   switch (cart->state)
   {
      case 1:
         if (!cart->a7)
            break;
         start_overlay(cart);
         fill_right_line(cart);
         cart->lines--;
         cart->state = 2;
         break;

      case 2:
         if (cart->a7)
            break;
         if (cart->odd && ((cart->draw_timecode && cart->lines == TIMECODE_HEIGHT)
                        || (cart->draw_level_bars && cart->lines == LABEL_LINE + 1)))
            blank_partial_line(cart, true);

         if (cart->lines >= 1)
         {
            fill_left_line(cart, true);
            cart->lines--;
            cart->state = 1;
         }
         else
         {
            fill_left_line(cart, false);
            fill_end_lines(cart);

            start_field(cart, cart->buffer_index);
            blank_partial_line(cart, cart->odd);
            cart->buffer_index = !cart->buffer_index;

            update_transport(cart);
            fill_blank_lines(cart);
            cart->state = 3;
         }
         break;

      case 3:
         if (!cart->a7)
            break;
         /* Beyond the end it goes back to the last ones */
         while (cart->frame_number >= 0
               && !load_field(cart, (uint32_t)cart->frame_number, cart->buffer_index))
         {
            cart->frame_number -= 2;
            cart->speed         = 1;
            cart->mute          = 4;
         }
         cart->force_color = 0;
         cart->lines       = cart->visible_lines - 1;
         cart->state       = 1;
         break;
   }
}

/* What any access does. Whether it is in the cartridge */
static bool process(cart_mvc_t *cart, uint16_t address)
{
   const bool a10 = (address & (1 << 10)) != 0;

   if (a10 && !cart->a10)
      cart->a10_count++;
   cart->a10 = a10;

   if (address & (1 << 11))
      cart->a7 = (address & (1 << 7)) != 0;

   switch (cart->title_state)
   {
      case TITLE_DISPLAY:
         if (cart->file_size > 0 && ++cart->title_cycles == TITLE_CYCLES)
         {
            /* The program goes on once SEC has become CLC */
            write_rom(cart, at_title_loop, 0x18);
            cart->title_state  = TITLE_EXITING;
            cart->title_cycles = 0;
         }
         break;

      case TITLE_EXITING:
         if (cart->a7)
            cart->title_state = TITLE_STREAM;
         break;

      case TITLE_STREAM:
         run_state_machine(cart);
         break;
   }

   return (address & (1 << 12)) != 0;
}

bool cart_mvc_set_path(cart_mvc_t *cart, const char *path)
{
   const size_t size = strlen(path) + 1;

   free(cart->path);
   if ((cart->path = (char*)malloc(size)))
      memcpy(cart->path, path, size);

   return cart->path != NULL;
}

static bool setup(cartridge_t *base, const uint8_t *image, size_t size)
{
   cart_mvc_t *cart = (cart_mvc_t*)base;

   (void)image;
   (void)size;
   cart->odd          = true;
   cart->state        = 3;
   cart->speed        = 1;
   cart->volume_scale = scales[DEFAULT_LEVEL];
   return cartridge_create_access_arrays(base, NUM_FIELD_BYTES);
}

static void cart_free(cartridge_t *base)
{
   cart_mvc_t *cart = (cart_mvc_t*)base;

   serializer_free(&cart->file);
   free(cart->path);
}

static void reset(cartridge_t *base)
{
   cart_mvc_t *cart = (cart_mvc_t*)base;

   memcpy(cart->rom, kernel, sizeof(cart->rom));
   cart->title_cycles      = 0;
   cart->title_state       = TITLE_DISPLAY;
   cart->a7                = false;
   cart->a10               = false;
   cart->a10_count         = 0;
   cart->state             = 3;
   cart->playing           = true;
   cart->mute              = 0;
   cart->odd               = true;
   cart->buffer_index      = false;
   cart->frame_number      = 0;
   cart->speed             = 1;
   cart->joy_repeat        = 0;
   cart->direction_value   = 0;
   cart->buttons_value     = 0;
   cart->lines             = 0;
   cart->force_color       = 0;
   cart->draw_level_bars   = 0;
   cart->draw_timecode     = 0;
   cart->first_audio_value = 0;
   cart->mode              = MODE_VOLUME;
   cart->volume            = DEFAULT_LEVEL;
   cart->volume_scale      = scales[DEFAULT_LEVEL];
   cart->bright            = DEFAULT_LEVEL;
   memset(&cart->inputs, 0, sizeof(cart->inputs));
   memset(&cart->last_inputs, 0, sizeof(cart->last_inputs));

   serializer_free(&cart->file);
   cart->file_size = cart->path && serializer_open(&cart->file, cart->path, SERIALIZER_READ_ONLY)
                   ? serializer_size(&cart->file) : 0;
   if (cart->file_size)
      start_field(cart, true);
}

static void console_changed(cartridge_t *base, unsigned timing)
{
   cart_mvc_t *cart  = (cart_mvc_t*)base;
   /* What the rainbows and the two lines of text of the title leave */
   const uint8_t gap = ((timing == 1 || timing == 2 ? 242 : 192) - 2 * 30 - 2 * 12) / 2;

   write_rom(cart, at_title_gap1 + 1, gap);
   write_rom(cart, at_title_gap2 + 1, gap);
}

static void install(cartridge_t *base)
{
   cartridge_claim_pages(base, 0x1000, 0x2000, SYSTEM_PAGE_READWRITE);
}

static uint8_t peek(cartridge_t *base, uint16_t address)
{
   cart_mvc_t *cart = (cart_mvc_t*)base;

   /* The debugger must not make the film go on */
   if (!base->hotspots_locked)
      process(cart, address);
   return cart->rom[address & 1023];
}

static bool poke(cartridge_t *base, uint16_t address, uint8_t value)
{
   (void)value;
   return process((cart_mvc_t*)base, address);
}

static uint16_t bank_count(const cartridge_t *base)
{
   (void)base;
   return 1;
}

static bool bank(cartridge_t *base, uint16_t which, uint16_t segment)
{
   (void)base;
   (void)which;
   (void)segment;
   return false;
}

static uint16_t get_bank(const cartridge_t *base, uint16_t address)
{
   (void)base;
   (void)address;
   return 0;
}

static bool patch(cartridge_t *base, uint16_t address, uint8_t value)
{
   write_rom((cart_mvc_t*)base, address, value);
   return true;
}

/* The start of the film; the program isn't in it */
static const uint8_t *image_of(const cartridge_t *base, size_t *size)
{
   *size = NUM_FIELD_BYTES;
   return ((const cart_mvc_t*)base)->fields[0];
}

static void save_inputs(const cart_mvc_inputs_t *inputs, serializer_t *out)
{
   serializer_put_bool(out, inputs->bw);
   serializer_put_bool(out, inputs->fire);
   serializer_put_bool(out, inputs->select);
   serializer_put_bool(out, inputs->reset);
   serializer_put_bool(out, inputs->right);
   serializer_put_bool(out, inputs->left);
   serializer_put_bool(out, inputs->up);
   serializer_put_bool(out, inputs->down);
}

static void load_inputs(cart_mvc_inputs_t *inputs, serializer_t *in)
{
   inputs->bw     = serializer_get_bool(in);
   inputs->fire   = serializer_get_bool(in);
   inputs->select = serializer_get_bool(in);
   inputs->reset  = serializer_get_bool(in);
   inputs->right  = serializer_get_bool(in);
   inputs->left   = serializer_get_bool(in);
   inputs->up     = serializer_get_bool(in);
   inputs->down   = serializer_get_bool(in);
}

/* As the number of the table, from 1 on, and the place in it */
static void save_override(const cart_mvc_t *cart, serializer_t *out)
{
   size_t i;

   for (i = 0; cart->graph_override && i < NUM_OVERRIDES; i++)
   {
      const uint8_t *data = override_tables[i].data;

      if (cart->graph_override >= data && cart->graph_override < data + override_tables[i].size)
      {
         serializer_put_byte(out, (uint8_t)(i + 1));
         serializer_put_short(out, (uint16_t)(cart->graph_override - data));
         return;
      }
   }

   serializer_put_byte(out, 0);
   serializer_put_short(out, 0);
}

static void load_override(cart_mvc_t *cart, serializer_t *in)
{
   const uint8_t table     = serializer_get_byte(in);
   const uint16_t position = serializer_get_short(in);

   cart->graph_override = table > 0 && table <= NUM_OVERRIDES
                       && position < override_tables[table - 1].size
                        ? override_tables[table - 1].data + position : NULL;
}

static bool save(const cartridge_t *base, serializer_t *out)
{
   const cart_mvc_t *cart = (const cart_mvc_t*)base;

   serializer_put_byte_array(out, cart->rom, sizeof(cart->rom));

   serializer_put_int(out, cart->title_cycles);
   serializer_put_int(out, cart->title_state);

   serializer_put_bool(out, cart->a7);
   serializer_put_bool(out, cart->a10);
   serializer_put_byte(out, cart->a10_count);

   serializer_put_byte(out, cart->state);
   serializer_put_bool(out, cart->playing);
   serializer_put_bool(out, cart->odd);
   serializer_put_bool(out, cart->buffer_index);

   serializer_put_byte(out, cart->lines);
   serializer_put_int(out, cart->frame_number);
   serializer_put_byte(out, cart->mode);
   serializer_put_byte(out, cart->bright);
   serializer_put_byte(out, cart->force_color);
   serializer_put_byte(out, cart->draw_level_bars);
   serializer_put_byte(out, cart->draw_timecode);

   serializer_put_byte_array(out, cart->fields[0], NUM_FIELD_BYTES);
   save_inputs(&cart->inputs, out);
   save_inputs(&cart->last_inputs, out);

   serializer_put_byte(out, (uint8_t)cart->speed);
   serializer_put_byte(out, cart->joy_repeat);
   serializer_put_byte(out, cart->direction_value);
   serializer_put_byte(out, cart->buttons_value);
   serializer_put_byte(out, cart->volume);
   serializer_put_byte(out, cart->first_audio_value);

   /* Where it is in the field */
   serializer_put_short(out, cart->audio);
   serializer_put_short(out, cart->graph);
   serializer_put_short(out, cart->timecode);
   serializer_put_short(out, cart->color);
   serializer_put_short(out, cart->color_bk);
   serializer_put_byte(out, cart->visible_lines);
   serializer_put_byte(out, cart->vsync_lines);
   serializer_put_byte(out, cart->blank_lines);
   serializer_put_byte(out, cart->overscan_lines);
   serializer_put_byte(out, cart->embedded_frame);
   serializer_put_byte(out, cart->mute);
   serializer_put_byte(out, (uint8_t)((cart->volume_scale - scales[0]) / 16));
   save_override(cart, out);

   return serializer_ok(out);
}

static bool load(cartridge_t *base, serializer_t *in)
{
   cart_mvc_t *cart = (cart_mvc_t*)base;

   serializer_get_byte_array(in, cart->rom, sizeof(cart->rom));

   cart->title_cycles    = (int32_t)serializer_get_int(in);
   cart->title_state     = (uint8_t)serializer_get_int(in);

   cart->a7              = serializer_get_bool(in);
   cart->a10             = serializer_get_bool(in);
   cart->a10_count       = serializer_get_byte(in);

   cart->state           = serializer_get_byte(in);
   cart->playing         = serializer_get_bool(in);
   cart->odd             = serializer_get_bool(in);
   cart->buffer_index    = serializer_get_bool(in);

   cart->lines           = serializer_get_byte(in);
   cart->frame_number    = (int32_t)serializer_get_int(in);
   cart->mode            = serializer_get_byte(in) % NUM_MODES;
   cart->bright          = serializer_get_byte(in) % NUM_LEVELS;
   cart->force_color     = serializer_get_byte(in);
   cart->draw_level_bars = serializer_get_byte(in);
   cart->draw_timecode   = serializer_get_byte(in);

   serializer_get_byte_array(in, cart->fields[0], NUM_FIELD_BYTES);
   load_inputs(&cart->inputs, in);
   load_inputs(&cart->last_inputs, in);

   cart->speed             = (int8_t)serializer_get_byte(in);
   cart->joy_repeat        = serializer_get_byte(in);
   cart->direction_value   = serializer_get_byte(in);
   cart->buttons_value     = serializer_get_byte(in);
   cart->volume            = serializer_get_byte(in) % NUM_LEVELS;
   cart->first_audio_value = serializer_get_byte(in);

   cart->audio          = serializer_get_short(in) % NUM_FIELD_BYTES;
   cart->graph          = serializer_get_short(in) % NUM_FIELD_BYTES;
   cart->timecode       = serializer_get_short(in) % NUM_FIELD_BYTES;
   cart->color          = serializer_get_short(in) % NUM_FIELD_BYTES;
   cart->color_bk       = serializer_get_short(in) % NUM_FIELD_BYTES;
   cart->visible_lines  = serializer_get_byte(in);
   cart->vsync_lines    = serializer_get_byte(in);
   cart->blank_lines    = serializer_get_byte(in);
   cart->overscan_lines = serializer_get_byte(in);
   cart->embedded_frame = serializer_get_byte(in);
   cart->mute           = serializer_get_byte(in);
   cart->volume_scale   = scales[serializer_get_byte(in) % NUM_LEVELS];
   load_override(cart, in);

   return serializer_ok(in);
}

const cartridge_ops_t cart_mvc_ops = {
   "CartridgeMVC", sizeof(cart_mvc_t), setup, cart_free, install, reset, console_changed,
   peek, poke, save, load, bank_count, bank, get_bank, patch, image_of, NULL, NULL, NULL, NULL, NULL, NULL,
   NULL
};
