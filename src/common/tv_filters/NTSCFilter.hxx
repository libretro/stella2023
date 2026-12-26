//============================================================================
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
//============================================================================

#ifndef NTSC_FILTER_HXX
#define NTSC_FILTER_HXX

class Settings;

#include "bspf.hxx"
#include "ntsc_filter.h"

/**
  Everything about the NTSC filter (see ntsc_filter.h) that the user can adjust.
*/
class NTSCFilter
{
  public:
    /**
      @param filter  The filter itself, which has to live longer
    */
    explicit NTSCFilter(ntsc_filter_t& filter);

  public:
    // Set one of the available preset adjustments (Composite, S-Video, RGB, etc)
    enum class Preset {
      OFF,
      RGB,
      SVIDEO,
      COMPOSITE,
      BAD,
      CUSTOM
    };
    enum class Adjustables {
      SHARPNESS,
      RESOLUTION,
      ARTIFACTS,
      FRINGING,
      BLEEDING,
      NUM_ADJUSTABLES
    };

    /* Normally used in conjunction with custom mode, contains all
       aspects currently adjustable in NTSC TV emulation. */
    struct Adjustable {
      uInt32 sharpness{0}, resolution{0}, artifacts{0}, fringing{0}, bleed{0};
    };

  public:
    // The following are meant to be used strictly for toggling from the GUI
    string setPreset(Preset preset);

    // Get current preset info encoded as a string
    string getPreset() const { return ntsc_preset_name(myFilter.preset); }

    // Get adjustables for the given preset
    // Values will be scaled to 0 - 100 range, independent of how
    // they're actually stored internally
    void getAdjustables(Adjustable& adjustable, Preset preset) const;

    // Set custom adjustables to given values
    // Values will be scaled to 0 - 100 range, independent of how
    // they're actually stored internally
    void setCustomAdjustables(const Adjustable& adjustable);

    // The following methods cycle through each custom adjustable
    // They are used in conjunction with the increase/decrease
    // methods, which change the currently selected adjustable
    // Changes are made this way since otherwise 20 key-combinations
    // would be needed to dynamically change each setting, and now
    // only 4 combinations are necessary
    void selectAdjustable(int direction,
                          string& text, string& valueText, Int32& value);
    void changeAdjustable(int adjustable, int direction,
                          string& text, string& valueText, Int32& newValue);
    void changeCurrentAdjustable(int direction,
                                 string& text, string& valueText, Int32& newValue);

    // Load and save NTSC-related settings
    void loadConfig(const Settings& settings);
    void saveConfig(Settings& settings) const;

    // Enable threading for the NTSC rendering
    void enableThreading(bool enable) { ntsc_filter_enable_threads(&myFilter, enable); }

  private:
    ntsc_filter_t& myFilter;

    struct AdjustableTag {
      string_view type;
      float* value{nullptr};
    };
    uInt32 myCurrentAdjustable{0};
    const std::array<AdjustableTag, 5> ourCustomAdjustables;

  private:
    // Following constructors and assignment operators not supported
    NTSCFilter() = delete;
    NTSCFilter(const NTSCFilter&) = delete;
    NTSCFilter(NTSCFilter&&) = delete;
    NTSCFilter& operator=(const NTSCFilter&) = delete;
    NTSCFilter& operator=(NTSCFilter&&) = delete;
};

#endif
