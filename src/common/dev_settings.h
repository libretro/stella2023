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

#ifndef DEV_SETTINGS_H
#define DEV_SETTINGS_H

#include <boolean.h>
#include <retro_common_api.h>

#include "console.h"
#include "settings.h"

RETRO_BEGIN_DECLS

/**
  One of the two sets of settings that the developer and the player have for
  themselves. What the player can't choose is always off for him.
*/
typedef struct dev_settings
{
   /* Emulation */
   bool shows_stats;
   bool shows_detected;       /* what was found out about a ROM */
   bool has_external;         /* AtariVox, SaveKey and PlusROM may be used */
   bool is_7800;
   bool random_bank;
   bool random_tia;
   bool random_ram;
   bool random_hotspots;
   bool random_pins;          /* those of the TIA that aren't driven */
   bool break_on_write_port_read;
   bool break_on_read_port_write;
   bool traps_fatal_thumb;
   char random_cpu[16];       /* the registers */

   /* TIA */
   char tia_type[16];
   bool inverted_player_phase;       /* all of these for the type "custom" */
   bool inverted_missile_phase;
   bool inverted_ball_phase;
   bool late_playfield_bits;
   bool late_playfield_color;
   bool playfield_score_glitch;
   bool late_background_color;
   bool late_player_swap;
   bool late_ball_swap;

   /* Picture */
   bool debug_colors;
   bool color_loss;
   bool jitter;
   int jitter_sensitivity;
   int jitter_recovery;

   /* States */
   bool time_machine;
   int num_states;
   int num_uncompressed;
   char interval[16];
   char horizon[16];
} dev_settings_t;

void dev_settings_load(dev_settings_t *set, const settings_t *settings, bool is_developer);
void dev_settings_save(const dev_settings_t *set, settings_t *settings, bool is_developer);
/* The console works like this from now on. */
void dev_settings_apply(const dev_settings_t *set, console_t *console);

RETRO_END_DECLS

#endif /* DEV_SETTINGS_H */
