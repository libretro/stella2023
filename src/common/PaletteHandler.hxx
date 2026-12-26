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

#ifndef PALETTE_HANDLER_HXX
#define PALETTE_HANDLER_HXX

#include "bspf.hxx"
#include "OSystem.hxx"
#include "palette.h"
#include "EventHandlerConstants.hxx"

/**
  Everything about the palettes (see palette.h) that the user can choose and
  adjust.
*/
class PaletteHandler
{
  public:
    // Setting names of palette types
    static constexpr string_view SETTING_STANDARD = "standard";
    static constexpr string_view SETTING_Z26 = "z26";
    static constexpr string_view SETTING_USER = "user";
    static constexpr string_view SETTING_CUSTOM = "custom";

    // Phase shift default and limits
    static constexpr float DEF_NTSC_SHIFT = PALETTE_NTSC_SHIFT;
    static constexpr float DEF_PAL_SHIFT = PALETTE_PAL_SHIFT;
    static constexpr float MAX_PHASE_SHIFT = PALETTE_MAX_PHASE_SHIFT;
    static constexpr float DEF_RGB_SHIFT = 0.0F;
    static constexpr float MAX_RGB_SHIFT = PALETTE_MAX_RGB_SHIFT;

    enum Adjustables : uInt32 {
      PHASE_SHIFT,
      RED_SCALE,
      GREEN_SCALE,
      BLUE_SCALE,
      RED_SHIFT,
      GREEN_SHIFT,
      BLUE_SHIFT,
      HUE,
      SATURATION,
      CONTRAST,
      BRIGHTNESS,
      GAMMA,
      CUSTOM_START = PHASE_SHIFT,
      CUSTOM_END = BLUE_SHIFT,
    };

    // Externally used adjustment parameters
    struct Adjustable {
      float phaseNtsc{0.F}, phasePal{0.F},
        redScale{0.F}, greenScale{0.F}, blueScale{0.F},
        redShift{0.F}, greenShift{0.F}, blueShift{0.F};
      uInt32 hue{0}, saturation{0}, contrast{0}, brightness{0}, gamma{0};
    };

  public:
    explicit PaletteHandler(OSystem& system);

    /**
      Cycle through available palettes.

      @param direction  +1 indicates increase, -1 indicates decrease.
    */
    void cyclePalette(int direction = +1);

    /*
      Cycle through each palette adjustable.

      @param direction  +1 indicates increase, -1 indicates decrease.
    */
    void cycleAdjustable(int direction = +1);

    /*
      Increase or decrease given palette adjustable.

      @param adjustable  The adjustable to change
      @param direction  +1 indicates increase, -1 indicates decrease.
    */
    void changeAdjustable(int adjustable, int direction);

    /*
      Increase or decrease current palette adjustable.

      @param direction  +1 indicates increase, -1 indicates decrease.
    */
    void changeCurrentAdjustable(int direction = +1);

    // Load adjustables from settings
    void loadConfig(const Settings& settings) { palette_init(&myPalette, settings.core()); }

    // Save adjustables to settings
    void saveConfig(Settings& settings) const;

    // Set adjustables
    void setAdjustables(const Adjustable& adjustable);

    // Retrieve current adjustables
    void getAdjustables(Adjustable& adjustable) const;

    /**
      Sets the palette according to the given palette name.

      @param name  The palette to switch to
    */
    void setPalette(string_view name);

    /**
      Sets the palette from current settings.
    */
    void setPalette();


  private:
    static constexpr char DEGREE = 0x1c;

    /**
      Convert RGB adjustables from/to 100% scale
    */
    static constexpr float scaleRGBFrom100(float x) { return x / 50.F; }
    static constexpr uInt32 scaleRGBTo100(float x) { return static_cast<uInt32>(50.0001F * (x - 0.F)); }

    /**
      Convert angles
    */
    static constexpr float scaleFromAngles(float x) { return x / 10.F; }
    static constexpr Int32 scaleToAngles(float x) { return static_cast<uInt32>(10.F * x); }

    /**
      Convert adjustables from/to 100% scale
    */
    static constexpr float scaleFrom100(float x) { return (x / 50.F) - 1.F; }
    static constexpr uInt32 scaleTo100(float x)  { return static_cast<uInt32>(50.0001F * (x + 1.F)); }

    /**
      Check for 'Custom' palette only adjustables
    */
    bool isCustomAdjustable() const;

    bool isPhaseShift() const;

    bool isRGBScale() const;

    bool isRGBShift() const;

    /**
      Display current adjustable with gauge bar message
    */
    void showAdjustableMessage();

    /**
      Change the "phase shift" variable.
      Note that there are two of these (NTSC and PAL).  The currently
      active mode will determine which one is used.

      @param direction  +1 indicates increase, -1 indicates decrease.
    */
    void changeColorPhaseShift(int direction = +1);

    /**
      Loads a user-defined palette file (from OSystem::paletteFile), filling the
      appropriate user-defined palette arrays.
    */
    void loadUserPalette();

  private:
    static constexpr int NUM_ADJUSTABLES = 12;

    OSystem& myOSystem;

    palette_t myPalette;

    // The currently selected adjustable
    uInt32 myCurrentAdjustable{0};

    struct AdjustableTag {
      string_view name;
      float* value{nullptr};
    };
    const std::array<AdjustableTag, NUM_ADJUSTABLES> myAdjustables =
    { {
      { "phase shift", nullptr },
      { "red scale", &myPalette.scale[0] },
      { "green scale", &myPalette.scale[1] },
      { "blue scale", &myPalette.scale[2] },
      { "red shift", &myPalette.shift[0] },
      { "green shift", &myPalette.shift[1] },
      { "blue shift", &myPalette.shift[2] },
      { "hue", &myPalette.hue },
      { "saturation", &myPalette.saturation },
      { "contrast", &myPalette.contrast },
      { "brightness", &myPalette.brightness },
      { "gamma", &myPalette.gamma },
    } };

  private:
    PaletteHandler() = delete;
    PaletteHandler(const PaletteHandler&) = delete;
    PaletteHandler(PaletteHandler&&) = delete;
    PaletteHandler& operator=(const PaletteHandler&) = delete;
    PaletteHandler& operator=(const PaletteHandler&&) = delete;
};

#endif // PALETTE_HANDLER_HXX
