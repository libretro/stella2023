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

#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include <compat/strl.h>
#include <string/stdstring.h>

#include "machine.h"
#include "tia.h"
#include "dev_settings.h"

enum setting_kind
{
   SETTING_FLAG,
   SETTING_NUMBER,
   SETTING_TEXT
};

typedef struct dev_setting
{
   const char *name;
   size_t offset;
   unsigned char kind;
   unsigned char size;        /* of a text */
} dev_setting_t;

#define FLAG(name, member)   { name, offsetof(dev_settings_t, member), SETTING_FLAG, 0 }
#define NUMBER(name, member) { name, offsetof(dev_settings_t, member), SETTING_NUMBER, 0 }
#define TEXT(name, member) \
   { name, offsetof(dev_settings_t, member), SETTING_TEXT, \
     (unsigned char)sizeof(((dev_settings_t*)0)->member) }
#define COUNT(list) (sizeof(list) / sizeof((list)[0]))

/* Those that both have */
static const dev_setting_t common[] = {
   FLAG("stats",                shows_stats),
   FLAG("detectedinfo",         shows_detected),
   FLAG("bankrandom",           random_bank),
   FLAG("tiarandom",            random_tia),
   FLAG("ramrandom",            random_ram),
   TEXT("cpurandom",            random_cpu),
   FLAG("extaccess",            has_external),
   FLAG("debugcolors",          debug_colors),
   FLAG("colorloss",            color_loss),
   FLAG("tv.jitter",            jitter),
   NUMBER("tv.jitter_sense",    jitter_sensitivity),
   NUMBER("tv.jitter_recovery", jitter_recovery),
   FLAG("timemachine",          time_machine),
   NUMBER("tm.size",            num_states),
   NUMBER("tm.uncompressed",    num_uncompressed),
   TEXT("tm.interval",          interval),
   TEXT("tm.horizon",           horizon)
};

/* Those of the developer */
static const dev_setting_t developer[] = {
   FLAG("hsrandom",             random_hotspots),
   FLAG("tiadriven",            random_pins),
#ifdef DEBUGGER_SUPPORT
   FLAG("rwportbreak",          break_on_write_port_read),
   FLAG("wrportbreak",          break_on_read_port_write),
#endif
   FLAG("thumb.trapfatal",      traps_fatal_thumb),
   TEXT("tia.type",             tia_type)
};

/* These too, but they are only saved for a custom TIA. */
static const dev_setting_t custom_tia[] = {
   FLAG("tia.plinvphase",       inverted_player_phase),
   FLAG("tia.msinvphase",       inverted_missile_phase),
   FLAG("tia.blinvphase",       inverted_ball_phase),
   FLAG("tia.delaypfbits",      late_playfield_bits),
   FLAG("tia.delaypfcolor",     late_playfield_color),
   FLAG("tia.pfscoreglitch",    playfield_score_glitch),
   FLAG("tia.delaybkcolor",     late_background_color),
   FLAG("tia.delayplswap",      late_player_swap),
   FLAG("tia.delayblswap",      late_ball_swap)
};

static void make_key(char key[32], bool is_developer, const char *name)
{
   sprintf(key, "%s.%.27s", is_developer ? "dev" : "plr", name);
}

static void load_list(dev_settings_t *set, const settings_t *settings, bool is_developer,
      const dev_setting_t *list, size_t count)
{
   for (; count--; list++)
   {
      char *member = (char*)set + list->offset;
      char key[32];

      make_key(key, is_developer, list->name);
      if (list->kind == SETTING_FLAG)
         *(bool*)member = settings_get_bool(settings, key);
      else if (list->kind == SETTING_NUMBER)
         *(int*)(void*)member = settings_get_int(settings, key);
      else
         strlcpy(member, settings_get(settings, key), list->size);
   }
}

static void save_list(const dev_settings_t *set, settings_t *settings, bool is_developer,
      const dev_setting_t *list, size_t count)
{
   for (; count--; list++)
   {
      const char *member = (const char*)set + list->offset;
      char key[32];

      make_key(key, is_developer, list->name);
      if (list->kind == SETTING_FLAG)
         settings_set_int(settings, key, *(const bool*)member ? 1 : 0);
      else if (list->kind == SETTING_NUMBER)
         settings_set_int(settings, key, *(const int*)(const void*)member);
      else
         settings_set(settings, key, member);
   }
}

void dev_settings_load(dev_settings_t *set, const settings_t *settings, bool is_developer)
{
   char key[32];

   memset(set, 0, sizeof(*set));
   strcpy(set->tia_type, "standard");
   make_key(key, is_developer, "console");
   set->is_7800 = !strcmp(settings_get(settings, key), "7800");
   load_list(set, settings, is_developer, common, COUNT(common));
   if (is_developer)
   {
      load_list(set, settings, true, developer, COUNT(developer));
      load_list(set, settings, true, custom_tia, COUNT(custom_tia));
   }
}

void dev_settings_save(const dev_settings_t *set, settings_t *settings, bool is_developer)
{
   char key[32];

   make_key(key, is_developer, "console");
   settings_set(settings, key, set->is_7800 ? "7800" : "2600");
   save_list(set, settings, is_developer, common, COUNT(common));
   if (is_developer)
   {
      save_list(set, settings, true, developer, COUNT(developer));
      if (string_is_equal_case_insensitive(set->tia_type, "custom"))
         save_list(set, settings, true, custom_tia, COUNT(custom_tia));
   }
}

void dev_settings_apply(const dev_settings_t *set, console_t *console)
{
   tia_t *tia = &console->machine->tia;

   console->config.cart->random_hotspots = set->random_hotspots;
   tia_drive_unused_pins_random(tia, set->random_pins);
#ifdef DEBUGGER_SUPPORT
   console->machine->system.cpu->read_from_write_port_break = set->break_on_write_port_read;
   console->machine->system.cpu->write_to_read_port_break   = set->break_on_read_port_write;
#endif

   tia_set_pl_inverted_phase_clock(tia, set->inverted_player_phase);
   tia_set_ms_inverted_phase_clock(tia, set->inverted_missile_phase);
   tia_set_bl_inverted_phase_clock(tia, set->inverted_ball_phase);
   tia_set_pf_bits_delay(tia, set->late_playfield_bits);
   tia_set_pf_color_delay(tia, set->late_playfield_color);
   tia_set_pf_score_glitch(tia, set->playfield_score_glitch);
   tia_set_bk_color_delay(tia, set->late_background_color);
   tia_set_pl_swap_delay(tia, set->late_player_swap);
   tia_set_bl_swap_delay(tia, set->late_ball_swap);

   tia_toggle_jitter(tia, set->jitter ? 1 : 0);
   tia_set_jitter_sensitivity(tia, set->jitter_sensitivity);
   tia_set_jitter_recovery_factor(tia, set->jitter_recovery);
   tia_enable_color_loss(tia, set->color_loss);
   if (tia_using_fixed_colors(tia) != set->debug_colors)
      tia_toggle_fixed_colors(tia);
   /* The rest is asked for when it is needed. */
}
