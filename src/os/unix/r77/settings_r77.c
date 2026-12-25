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

#include "settings_r77.h"

static const settings_option_t values[] = {
   { "video", "opengles2" },
   { "vsync", "true" },

   { "tia.zoom", "3" },
   { "tia.fs_stretch", "false" },   /* start in 4:3 by default */

   { "audio.buffer_size", "6" },
   { "audio.enabled", "1" },
   { "audio.fragment_size", "512" },
   { "audio.headroom", "5" },
   { "audio.preset", "1" },
   { "audio.resampling_quality", "2" },
   { "audio.sample_rate", "48000" },
   { "audio.stereo", "0" },
   { "audio.volume", "100" },

   { "romdir", "/mnt/games" },
   { "snapsavedir", "/mnt/stella/snapshots" },
   { "snaploaddir", "/mnt/stella/snapshots" },

   { "launcherres", "1280x720" },
   { "launcherfont", "large12" },
   { "romviewer", "1.6" },
   { "exitlauncher", "true" },

   { "minimal_ui", "1" },
   { "basic_settings", "1" },

   { "dev.settings", "0" },
   /* record states for 60 seconds */
   { "plr.timemachine", "1" },
   { "plr.tm.size", "60" },
   { "plr.tm.uncompressed", "60" },
   { "plr.tm.interval", "1s" },

   { "threads", "1" },

   /* all TV effects off by default (aligned to StellaSettingsDialog defaults!) */
   { "tv.filter", "1" },            /* RGB */
   { "tv.phosphor", "always" },
   { "tv.phosblend", "45" },        /* level 6 */
   { "tv.scanlines", "18" },        /* level 3 */

   /* enable dejitter by default */
   { "dejitter.base", "2" },
   { "dejitter.diff", "6" }
};

void settings_r77_init(settings_t *settings)
{
   unsigned i;

   for (i = 0; i < sizeof(values) / sizeof(values[0]); i++)
      settings_put(settings, values[i].key, values[i].value);
}
