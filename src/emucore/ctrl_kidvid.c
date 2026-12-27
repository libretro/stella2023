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
#include <string.h>

#include "controller.h"
#include "switches.h"

/*
  The Kid Vid voice module by Coleco: a tape recorder that the game starts and
  stops, with sound for the player and data for the game. The sound comes from
  WAV files, see:

    http://www.atariage.com/2600/archives/KidVidAudio/index.html

  This was heavily borrowed from z26, by Thomas Jentzsch.
*/

#define BLOCK_SIZE    6                 /* bytes */
#define BLOCK_BITS    (BLOCK_SIZE * 8)
#define NUM_DATA      48
#define TAPE_FRAMES   60
#define LINE_SAMPLES  262               /* per frame */
#define CLICK_SAMPLES (3 * LINE_SAMPLES) /* cut from the end of a song */

/* Places in 'tape_data' */
#define DATA_START    12                /* of the tapes, a block for each */
#define DATA_PAUSE    36
#define DATA_END      42

typedef struct kidvid
{
   controller_t base;
   bool enabled;         /* one of the two games, and in the right port */
   bool bears;           /* The Berenstain Bears, and not Smurfs Save the Day */
   bool files_found;
   bool busy;            /* the game has to wait */
   bool song_playing;
   bool beep;            /* the tape stops after the song */
   uint32_t song;        /* the next one, in 'song_positions' */
   uint32_t length;      /* what is left of the one that plays */
   uint32_t tape;        /* from 1 on, or 0 */
   uint32_t bit;         /* that is sent next, in 'tape_data' */
   uint32_t bits_left;   /* of the block */
   uint32_t block;
} kidvid_t;

/* Blocks to the end of the Smurfs tapes 3, 1 and 2, and of the Berenstain
   Bears tapes 1, 2 and 3, with 40 more for the introduction */
static const uint8_t num_blocks[6] = {
   2 + 40, 2 + 21, 2 + 35,
   42 + 60, 42 + 78, 42 + 60
};

static const uint8_t tape_data[NUM_DATA] = {
   /* KVData44, Smurfs */
   0x7b,  /* 0111 1011b  ; (1)0 */
   0x1e,  /* 0001 1110b  ; 1 */
   0xc6,  /* 1100 0110b  ; 00 */
   0x31,  /* 0011 0001b  ; 01 */
   0xec,  /* 1110 1100b  ; 0 */
   0x60,  /* 0110 0000b  ; 0+ */

   /* KVData48, BBears */
   0x7b,  /* 0111 1011b  ; (1)0 */
   0x1e,  /* 0001 1110b  ; 1 */
   0xc6,  /* 1100 0110b  ; 00 */
   0x3d,  /* 0011 1101b  ; 10 */
   0x8c,  /* 1000 1100b  ; 0 */
   0x60,  /* 0110 0000b  ; 0+ */

   /* KVData00 */
   0xf6,  /* 1111 0110b */
   0x31,  /* 0011 0001b */
   0x8c,  /* 1000 1100b */
   0x63,  /* 0110 0011b */
   0x18,  /* 0001 1000b */
   0xc0,  /* 1100 0000b */

   /* KVData01 */
   0xf6,  /* 1111 0110b */
   0x31,  /* 0011 0001b */
   0x8c,  /* 1000 1100b */
   0x63,  /* 0110 0011b */
   0x18,  /* 0001 1000b */
   0xf0,  /* 1111 0000b */

   /* KVData02 */
   0xf6,  /* 1111 0110b */
   0x31,  /* 0011 0001b */
   0x8c,  /* 1000 1100b */
   0x63,  /* 0110 0011b */
   0x1e,  /* 0001 1110b */
   0xc0,  /* 1100 0000b */

   /* KVData03 */
   0xf6,  /* 1111 0110b */
   0x31,  /* 0011 0001b */
   0x8c,  /* 1000 1100b */
   0x63,  /* 0110 0011b */
   0x1e,  /* 0001 1110b */
   0xf0,  /* 1111 0000b */

   /* KVPause */
   0x3f,  /* 0011 1111b */
   0xf0,  /* 1111 0000b */
   0x00,  /* 0000 0000b */
   0x00,  /* 0000 0000b */
   0x00,  /* 0000 0000b */
   0x00,  /* 0000 0000b */

   /* KVData80 */
   0xf7,  /* 1111 0111b  ; marks end of tape (green/yellow screen) */
   0xb1,  /* 1011 0001b */
   0x8c,  /* 1000 1100b */
   0x63,  /* 0110 0011b */
   0x18,  /* 0001 1000b */
   0xc0   /* 1100 0000b */
};

/* The songs of the six tapes one after the other, with bit 7 if the tape goes
   on after it. Those below 10 are in the shared file. */
static const uint8_t song_positions[44 + 38 + 42 + 62 + 80 + 62] = {
   /* kvs1 44 */
   11, 12+0x80, 13+0x80, 14, 15+0x80, 16, 8+0x80, 17, 18+0x80, 19, 20+0x80,
   21, 8+0x80, 22, 15+0x80, 23, 18+0x80, 14, 20+0x80, 16, 18+0x80,
   17, 15+0x80, 19, 8+0x80, 21, 20+0x80, 22, 18+0x80, 23, 15+0x80,
   14, 20+0x80, 16, 8+0x80, 22, 15+0x80, 23, 18+0x80, 14, 20+0x80,
   16, 8+0x80, 9,

   /* kvs2 38 */
   25+0x80, 26, 27, 28, 8, 29, 30, 26, 27, 28, 8, 29, 30, 26, 27, 28, 8, 29,
   30, 26, 27, 28, 8, 29, 30, 26, 27, 28, 8, 29, 30, 26, 27, 28, 8, 29,
   30+0x80, 9,

   /* kvs3 42 */
   32, 33, 34, 35, 36, 37, 38, 39, 40, 41, 34, 42, 36, 43, 40, 39, 38, 37,
   34, 43, 36, 39, 40, 37, 38, 43, 34, 37, 36, 43, 40, 39, 38, 37, 34, 43,
   36, 39, 40, 37, 38+0x80, 9,

   /* kvb1 62 */
   0, 1, 45, 2, 3, 46, 4, 5, 47, 6, 7, 48, 4, 3, 49, 2, 1, 50, 6, 7, 51,
   4, 5, 52, 6, 1, 53, 2, 7, 54, 6, 5, 45, 2, 1, 46, 4, 3, 47, 2, 5, 48,
   4, 7, 49, 6, 1, 50, 2, 5, 51, 6, 3, 52, 4, 7, 53, 2, 1, 54, 6+0x80, 9,

   /* kvb2 80 */
   0, 1, 56, 4, 3, 57, 2, 5, 58, 6, 7, 59, 2, 3, 60, 4, 1, 61, 6, 7, 62,
   2, 5, 63, 6, 1, 64, 4, 7, 65, 6, 5, 66, 4, 1, 67, 2, 3, 68, 6, 5, 69,
   2, 7, 70, 4, 1, 71, 2, 5, 72, 4, 3, 73, 6, 7, 74, 2, 1, 75, 6, 3, 76,
   4, 5, 77, 6, 7, 78, 2, 3, 79, 4, 1, 80, 2, 7, 81, 4+0x80, 9,

   /* kvb3 62 */
   0, 1, 83, 2, 3, 84, 4, 5, 85, 6, 7, 86, 4, 3, 87, 2, 1, 88, 6, 7, 89,
   2, 5, 90, 6, 1, 91, 4, 7, 92, 6, 5, 93, 4, 1, 94, 2, 3, 95, 6, 5, 96,
   2, 7, 97, 4, 1, 98, 6, 5, 99, 4, 3, 100, 2, 7, 101, 4, 1, 102, 2+0x80, 9
};

/* Where songs start in their file */
static const uint32_t song_starts[104] = {
   /* kvshared */
   44,          /* Welcome + intro Berenstain Bears */
   980829,      /* boulders in the road */
   1178398,     /* standing ovations */
   1430063,     /* brother bear */
   1691136,     /* good work */
   1841665,     /* crossing a bridge */
   2100386,     /* not bad (applause) */
   2283843,     /* ourgame */
   2629588,     /* start the parade */
   2824805,     /* rewind */
   3059116,

   /* kvs1 */
   44,          /* Harmony intro 1 */
   164685,      /* falling notes (intro 2) */
   395182,      /* instructions */
   750335,      /* high notes are high */
   962016,      /* my hat's off to you */
   1204273,     /* 1 2 3 do re mi */
   1538258,     /* Harmony */
   1801683,     /* congratulations (all of the Smurfs voted) */
   2086276,     /* line or space */
   2399093,     /* hooray */
   2589606,     /* hear yeeh */
   2801287,     /* over the river */
   3111752,     /* musical deduction */
   3436329,

   /* kvs2 */
   44,          /* Handy intro + instructions */
   778557,      /* place in shape */
   1100782,     /* sailor mate + whistle */
   1293648,     /* attention */
   1493569,     /* colours */
   1801682,     /* congratulations (Handy and friends voted) */
   2086275,

   /* kvs3 */
   44,          /* Greedy and Clumsy intro + instructions */
   686829,      /* red */
   893806,      /* don't count your chicken */
   1143119,     /* yellow */
   1385376,     /* thank you */
   1578241,     /* mixin' and matchin' */
   1942802,     /* fun / colour shake */
   2168595,     /* colours can be usefull */
   2493172,     /* hip hip horay */
   2662517,     /* green */
   3022374,     /* purple */
   3229351,     /* white */
   3720920,

   /* kvb1 */
   44,          /* 3, can be one too late! */
   592749,      /* 5 */
   936142,      /* 2 */
   1465343,     /* 4 */
   1787568,     /* 1 */
   2145073,     /* 7 */
   2568434,     /* 9 */
   2822451,     /* 8 */
   3045892,     /* 6 */
   3709157,     /* 0 */
   4219542,

   /* kvb2 */
   44,          /* A */
   303453,      /* B */
   703294,      /* C */
   1150175,     /* D */
   1514736,     /* E */
   2208577,     /* F */
   2511986,     /* G */
   2864787,     /* H */
   3306964,     /* I */
   3864389,     /* J */
   4148982,     /* K */
   4499431,     /* L */
   4824008,     /* M */
   5162697,     /* N */
   5581354,     /* O */
   5844779,     /* P */
   6162300,     /* Q */
   6590365,     /* R */
   6839678,     /* S */
   7225407,     /* T */
   7552336,     /* U */
   7867505,     /* V */
   8316738,     /* W */
   8608387,     /* X */
   8940020,     /* Y */
   9274005,     /* Z */
   9593878,

   /* kvb3 */
   44,          /* cat */
   341085,      /* one */
   653902,      /* red */
   1018463,     /* two */
   1265424,     /* dog */
   1669969,     /* six */
   1919282,     /* hat */
   2227395,     /* ten */
   2535508,     /* mom */
   3057653,     /* dad */
   3375174,     /* ball */
   3704455,     /* fish */
   4092536,     /* nine */
   4487673,     /* bear */
   5026282,     /* four */
   5416715,     /* bird */
   5670732,     /* tree */
   6225805,     /* rock */
   6736190,     /* book */
   7110159,     /* road */
   7676992
};

static bool setup(controller_t *controller, const controller_config_t *config)
{
   kidvid_t *kidvid = (kidvid_t*)controller;
   const char *md5  = config->rom_md5 ? config->rom_md5 : "";

   kidvid->bears   = !strcmp(md5, "ee6665683ebdb539e89ba620981cb0f6");
   kidvid->enabled = config->jack == CONTROLLER_JACK_RIGHT
      && (kidvid->bears || !strcmp(md5, "a204cd4fb1944c86e800120706512a64"));
   return true;
}

/* The tape from 0 to 5, first those of the Smurfs */
static unsigned tape_index(const kidvid_t *kidvid)
{
   return !kidvid->bears ? kidvid->tape - 1 : kidvid->tape == 4 ? 3 : kidvid->tape + 2;
}

static const char *song_file(const kidvid_t *kidvid, uint8_t song)
{
   static const char *const files[6] = {
      "KVS3.WAV", "KVS1.WAV", "KVS2.WAV",
      "KVB3.WAV", "KVB1.WAV", "KVB2.WAV"
   };
   return song < 10 ? "KVSHARED.WAV" : files[tape_index(kidvid)];
}

#define SONG_LENGTH(song) (song_starts[(song) + 1] - song_starts[song] - CLICK_SAMPLES)

/* The one that plays, which 'song' is already beyond */
#define CURRENT_SONG(kidvid) (song_positions[(kidvid)->song - 1] & 0x7f)

kidvid_sound_t kidvid_take_sound(controller_t *controller, uint32_t lines)
{
   uint8_t song;
   kidvid_sound_t sound = { NULL, 0, 0 };
   kidvid_t *kidvid     = (kidvid_t*)controller;

   if (controller->ops != &kidvid_ops || !kidvid->song_playing || !kidvid->length)
      return sound;

   song             = CURRENT_SONG(kidvid);
   sound.file       = song_file(kidvid, song);
   sound.position   = song_starts[song] + SONG_LENGTH(song) - kidvid->length;
   sound.length     = lines < kidvid->length ? lines : kidvid->length;
   kidvid->length  -= sound.length;
   return sound;
}

static void next_song(kidvid_t *kidvid)
{
   uint8_t position, song;
   char text[64];
   const controller_host_t *host = &kidvid->base.host;

   if (!kidvid->files_found || kidvid->song >= sizeof(song_positions))
   {
      kidvid->beep   = true;
      kidvid->busy   = true;
      kidvid->length = TAPE_FRAMES + 32;  /* Harmony Smurf needs it without a tape */
      return;
   }

   position       = song_positions[kidvid->song];
   song           = position & 0x7f;
   kidvid->beep   = !(position & 0x80);
   kidvid->length = SONG_LENGTH(song);

   if (host->message)
   {
      sprintf(text, "Read song #%u (%s)", (unsigned)kidvid->song, song_file(kidvid, song));
      host->message(host->data, text, false);
   }
   kidvid->song_playing = true;
   kidvid->busy         = true;
   kidvid->song++;
}

/* Not while it is only looked at for its picture */
#define has_switches(kidvid)  (!(kidvid)->base.system->autodetect)
#define is_set(kidvid, which) switches_is_set((kidvid)->base.system->switches, which)

/* The keys of a keyboard controller choose a tape, or Select with the switches
   as they are for the Smurfs without a Kid Vid */
static void choose_tape(kidvid_t *kidvid)
{
   static const uint8_t game_numbers[4] = { 3, 1, 2, 3 };
   static const char *const game_names[6] = {
      "Harmony Smurf", "Handy Smurf", "Greedy Smurf",
      "Big Number Hunt", "Great Letter Roundup", "Spooky Spelling Bee"
   };
   static const uint16_t first_songs[6] = {
      44 + 38, 0, 44,
      44 + 38 + 42 + 62 + 80, 44 + 38 + 42, 44 + 38 + 42 + 62
   };
   char text[64];
   unsigned number;
   const controller_t *controller = &kidvid->base;
   const controller_host_t *host  = &controller->host;

   if (controller_event(controller, EVENT_RightKeyboard1))
      kidvid->tape = 2;
   else if (controller_event(controller, EVENT_RightKeyboard2))
      kidvid->tape = 3;
   else if (controller_event(controller, EVENT_RightKeyboard3))
      kidvid->tape = kidvid->bears ? 4 : 1;
   else if (controller_event(controller, EVENT_ConsoleSelect)
         && has_switches(kidvid))
   {
      /* A B is the first game, B A the second and B B the third */
      kidvid->tape = 1 + (is_set(kidvid, SWITCH_LEFT_A) ? 1 : 0)
                       + (is_set(kidvid, SWITCH_RIGHT_A) ? 2 : 0);
      if (kidvid->tape == 4)
         kidvid->tape = 0;
      else if (kidvid->tape == 1 && kidvid->bears)
         kidvid->tape = 4;
   }
   if (!kidvid->tape)
      return;

   kidvid->bit       = kidvid->bears ? BLOCK_BITS : 0;
   kidvid->bits_left = BLOCK_BITS;
   kidvid->block     = 0;
   kidvid->busy      = false;
   if (!kidvid->files_found)
   {
      kidvid->files_found = host->file_exists
         && host->file_exists(host->data, song_file(kidvid, 10))
         && host->file_exists(host->data, song_file(kidvid, 0));
      kidvid->length = 0;
      kidvid->song   = first_songs[tape_index(kidvid)];
   }

   if (host->message)
   {
      number = game_numbers[kidvid->tape - 1];
      sprintf(text, "Game #%u - \"%s\"", number, game_names[number + (kidvid->bears ? 2 : -1)]);
      host->message(host->data, text, true);
   }
}

static void send_bit(kidvid_t *kidvid)
{
   kidvid->base.digital[CONTROLLER_PIN_FOUR] =
      ((tape_data[kidvid->bit >> 3] << (kidvid->bit & 7)) & 0x80) != 0;

   kidvid->bit++;
   if (--kidvid->bits_left)
      return;

   if (!kidvid->block)
      kidvid->bit = (DATA_START + (kidvid->tape - 1) * BLOCK_SIZE) * 8;
   else if (kidvid->block >= num_blocks[kidvid->bears ? kidvid->tape + 1 : kidvid->tape - 1])
      kidvid->bit = DATA_END * 8;
   else
   {
      kidvid->bit = DATA_PAUSE * 8;
      next_song(kidvid);
   }
   kidvid->block++;
   kidvid->bits_left = BLOCK_BITS;
}

/* Pin one runs the tape, and pin four has its data */
static void write(controller_t *controller, unsigned pin, bool value)
{
   if (pin == CONTROLLER_PIN_ONE)
      controller->digital[pin] = value;
}

static void update(controller_t *controller)
{
   kidvid_t *kidvid = (kidvid_t*)controller;

   if (!kidvid->enabled)
      return;

   if (!kidvid->bears && controller_event(controller, EVENT_ConsoleReset))
   {
      /* Rewind, which the Bears don't do */
      kidvid->tape         = 0;
      kidvid->files_found  = false;
      kidvid->song_playing = false;
      kidvid->length       = 0;
   }
   else if (controller_event(controller, EVENT_RightKeyboard6)
         || controller_event(controller, EVENT_ConsoleSelect)
         || (has_switches(kidvid) && !is_set(kidvid, SWITCH_COLOR)))
   {
      /* Skip a song, but not the first one of the Bears or of Harmony Smurf,
         which the game keeps time with */
      if (kidvid->song_playing && song_positions[kidvid->song - 1] != 0
            && song_positions[kidvid->song - 1] != 11)
         kidvid->length = 0;
   }

   if (!kidvid->tape)
      choose_tape(kidvid);

   if (kidvid->tape && controller->digital[CONTROLLER_PIN_ONE] && !kidvid->busy)
      send_bit(kidvid);

   if (!kidvid->files_found)
   {
      if (kidvid->length)
      {
         kidvid->length--;
         kidvid->busy = kidvid->length > TAPE_FRAMES;
      }
   }
   else if (kidvid->song_playing)
   {
      kidvid->busy = kidvid->length > LINE_SAMPLES * TAPE_FRAMES || !kidvid->beep;
      if (!kidvid->length)
      {
         kidvid->song_playing = false;
         kidvid->busy         = !kidvid->beep;
         if (!kidvid->beep)
            next_song(kidvid);
      }
   }
}

static bool save(const controller_t *controller, serializer_t *out)
{
   const kidvid_t *kidvid = (const kidvid_t*)controller;

   serializer_put_int(out, kidvid->tape);
   serializer_put_bool(out, kidvid->files_found);
   serializer_put_bool(out, kidvid->busy);
   serializer_put_bool(out, kidvid->beep);
   serializer_put_bool(out, kidvid->song_playing);
   serializer_put_int(out, kidvid->song);
   serializer_put_int(out, kidvid->length);
   serializer_put_int(out, kidvid->bit);
   serializer_put_int(out, kidvid->bits_left);
   serializer_put_int(out, kidvid->block);

   return controller_save_pins(controller, out);
}

static bool load(controller_t *controller, serializer_t *in)
{
   bool valid;
   kidvid_t *kidvid = (kidvid_t*)controller;

   kidvid->tape         = serializer_get_int(in);
   kidvid->files_found  = serializer_get_bool(in);
   kidvid->busy         = serializer_get_bool(in);
   kidvid->beep         = serializer_get_bool(in);
   kidvid->song_playing = serializer_get_bool(in);
   kidvid->song         = serializer_get_int(in);
   kidvid->length       = serializer_get_int(in);
   kidvid->bit          = serializer_get_int(in);
   kidvid->bits_left    = serializer_get_int(in);
   kidvid->block        = serializer_get_int(in);

   /* These are places in the tables */
   valid = kidvid->tape <= (kidvid->bears ? 4u : 3u) && !(kidvid->bears && kidvid->tape == 1)
        && kidvid->song <= sizeof(song_positions)
        && kidvid->bits_left <= BLOCK_BITS
        && kidvid->bit + kidvid->bits_left <= NUM_DATA * 8
        && (!kidvid->tape || kidvid->bits_left);
   if (!valid)
   {
      kidvid->tape         = 0;
      kidvid->song         = 0;
      kidvid->song_playing = false;
   }
   kidvid->song_playing = kidvid->song_playing && kidvid->files_found
                       && kidvid->tape && kidvid->song;
   if (kidvid->song_playing && kidvid->length > SONG_LENGTH(CURRENT_SONG(kidvid)))
      kidvid->length = 0;

   return controller_load_pins(controller, in) && valid;
}

const controller_ops_t kidvid_ops = {
   "KidVid", sizeof(kidvid_t), false, setup, NULL, NULL, NULL, NULL, write, NULL, update,
   NULL, save, load, NULL, NULL
};
