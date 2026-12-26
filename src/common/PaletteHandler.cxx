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

#include "Console.hxx"
#include "FrameBuffer.hxx"

#include "PaletteHandler.hxx"

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
PaletteHandler::PaletteHandler(OSystem& system)
  : myOSystem{system}
{
  palette_init(&myPalette, system.settings().core());
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void PaletteHandler::cyclePalette(int direction)
{
  static constexpr std::array<string_view, PALETTE_NUM_TYPES> MESSAGES = {
    "Standard Stella", "Z26", "User-defined", "Custom"
  };
  int type = palette_type_from_name(&myPalette,
      settings_get(myOSystem.settings().core(), "palette"));

  do {
    type = BSPF::clampw(type + direction, 0, PALETTE_NUM_TYPES - 1);
  } while(type == PALETTE_USER && !myPalette.has_user);

  const string message = string{MESSAGES[type]} + " palette";

  myOSystem.frameBuffer().showTextMessage(message);

  setPalette(palette_type_name(static_cast<palette_type>(type)));
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
bool PaletteHandler::isCustomAdjustable() const
{
  return myCurrentAdjustable <= CUSTOM_END;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
bool PaletteHandler::isPhaseShift() const
{
  return myCurrentAdjustable == PHASE_SHIFT;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
bool PaletteHandler::isRGBScale() const
{
  return myCurrentAdjustable >= RED_SCALE && myCurrentAdjustable <= BLUE_SCALE;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
bool PaletteHandler::isRGBShift() const
{
  return myCurrentAdjustable >= RED_SHIFT && myCurrentAdjustable <= BLUE_SHIFT;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void PaletteHandler::showAdjustableMessage()
{
  ostringstream msg, buf;

  msg << "Palette " << myAdjustables[myCurrentAdjustable].name;
  if(isPhaseShift())
  {
    const console_timing timing = myOSystem.console().timing();
    const bool isNTSC = timing == CONSOLE_NTSC;
    const float value =
        myOSystem.console().timing() == CONSOLE_PAL ? myPalette.phase_pal : myPalette.phase_ntsc;
    buf << std::fixed << std::setprecision(1) << value << DEGREE;
    myOSystem.frameBuffer().showGaugeMessage(
        "Palette phase shift", buf.str(), value,
        (isNTSC ? DEF_NTSC_SHIFT : DEF_PAL_SHIFT) - MAX_PHASE_SHIFT,
        (isNTSC ? DEF_NTSC_SHIFT : DEF_PAL_SHIFT) + MAX_PHASE_SHIFT);
  }
  else if(isRGBShift())
  {
    const float value = *myAdjustables[myCurrentAdjustable].value;

    buf << std::fixed << std::setprecision(1) << value << DEGREE;
    myOSystem.frameBuffer().showGaugeMessage(
      msg.str(), buf.str(), value, -MAX_RGB_SHIFT, +MAX_RGB_SHIFT);
  }
  else
  {
    const int value = isRGBScale()
      ? scaleRGBTo100(*myAdjustables[myCurrentAdjustable].value)
      : scaleTo100(*myAdjustables[myCurrentAdjustable].value);
    buf << value << "%";
    myOSystem.frameBuffer().showGaugeMessage(
      msg.str(), buf.str(), value);
  }
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void PaletteHandler::cycleAdjustable(int direction)
{
  const bool isCustomPalette =
      SETTING_CUSTOM == myOSystem.settings().getString("palette");
  bool isCustomAdj = false;

  do {
    myCurrentAdjustable = BSPF::clampw(static_cast<int>(myCurrentAdjustable + direction), 0,
        NUM_ADJUSTABLES - 1);
    isCustomAdj = isCustomAdjustable();
    // skip phase shift when 'Custom' palette is not selected
    if(!direction && isCustomAdj && !isCustomPalette)
      myCurrentAdjustable++;
  } while(isCustomAdj && !isCustomPalette);

  showAdjustableMessage();
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void PaletteHandler::changeAdjustable(int adjustable, int direction)
{
  myCurrentAdjustable = adjustable;
  changeCurrentAdjustable(direction);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void PaletteHandler::changeCurrentAdjustable(int direction)
{
  if(isPhaseShift())
    changeColorPhaseShift(direction);
  else
  {
    if(isRGBScale())
    {
      int newVal = scaleRGBTo100(*myAdjustables[myCurrentAdjustable].value);

      newVal = BSPF::clamp(newVal + direction * 1, 0, 100);
      *myAdjustables[myCurrentAdjustable].value = scaleRGBFrom100(newVal);
    }
    else if(isRGBShift())
    {
      float newShift = *myAdjustables[myCurrentAdjustable].value;

      newShift = BSPF::clamp(newShift + direction * 0.5F, -MAX_RGB_SHIFT, MAX_RGB_SHIFT);
      *myAdjustables[myCurrentAdjustable].value = newShift;
    }
    else
    {
      int newVal = scaleTo100(*myAdjustables[myCurrentAdjustable].value);

      newVal = BSPF::clamp(newVal + direction * 1, 0, 100);
      *myAdjustables[myCurrentAdjustable].value = scaleFrom100(newVal);
    }
    showAdjustableMessage();
    setPalette();
  }
  saveConfig(myOSystem.settings());
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void PaletteHandler::changeColorPhaseShift(int direction)
{
  const console_timing timing = myOSystem.console().timing();

  // SECAM is not supported
  if(timing != CONSOLE_SECAM)
  {
    const bool isNTSC = timing == CONSOLE_NTSC;
    const float shift = isNTSC ? DEF_NTSC_SHIFT : DEF_PAL_SHIFT;
    float newPhase = isNTSC ? myPalette.phase_ntsc : myPalette.phase_pal;

    newPhase = BSPF::clamp(newPhase + direction * 0.3F, shift - MAX_PHASE_SHIFT, shift + MAX_PHASE_SHIFT);

    if(isNTSC)
      myPalette.phase_ntsc = newPhase;
    else
      myPalette.phase_pal = newPhase;

    setPalette(SETTING_CUSTOM);

    showAdjustableMessage();
  }
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void PaletteHandler::saveConfig(Settings& settings) const
{
  // Save adjustables
  settings.setValue("pal.phase_ntsc", myPalette.phase_ntsc);
  settings.setValue("pal.phase_pal", myPalette.phase_pal);
  settings.setValue("pal.red_scale", myPalette.scale[0] - 1.F);
  settings.setValue("pal.green_scale", myPalette.scale[1] - 1.F);
  settings.setValue("pal.blue_scale", myPalette.scale[2] - 1.F);
  settings.setValue("pal.red_shift", myPalette.shift[0]);
  settings.setValue("pal.green_shift", myPalette.shift[1]);
  settings.setValue("pal.blue_shift", myPalette.shift[2]);

  settings.setValue("pal.hue", myPalette.hue);
  settings.setValue("pal.saturation", myPalette.saturation);
  settings.setValue("pal.contrast", myPalette.contrast);
  settings.setValue("pal.brightness", myPalette.brightness);
  settings.setValue("pal.gamma", myPalette.gamma);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void PaletteHandler::setAdjustables(const Adjustable& adjustable)
{
  myPalette.phase_ntsc   = scaleFromAngles(adjustable.phaseNtsc);
  myPalette.phase_pal    = scaleFromAngles(adjustable.phasePal);
  myPalette.scale[0]    = scaleRGBFrom100(adjustable.redScale);
  myPalette.scale[1]  = scaleRGBFrom100(adjustable.greenScale);
  myPalette.scale[2]   = scaleRGBFrom100(adjustable.blueScale);
  myPalette.shift[0]    = scaleFromAngles(adjustable.redShift);
  myPalette.shift[1]  = scaleFromAngles(adjustable.greenShift);
  myPalette.shift[2]   = scaleFromAngles(adjustable.blueShift);

  myPalette.hue         = scaleFrom100(adjustable.hue);
  myPalette.saturation  = scaleFrom100(adjustable.saturation);
  myPalette.contrast    = scaleFrom100(adjustable.contrast);
  myPalette.brightness  = scaleFrom100(adjustable.brightness);
  myPalette.gamma       = scaleFrom100(adjustable.gamma);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void PaletteHandler::getAdjustables(Adjustable& adjustable) const
{
  adjustable.phaseNtsc   = scaleToAngles(myPalette.phase_ntsc);
  adjustable.phasePal    = scaleToAngles(myPalette.phase_pal);
  adjustable.redScale    = scaleRGBTo100(myPalette.scale[0]);
  adjustable.greenScale  = scaleRGBTo100(myPalette.scale[1]);
  adjustable.blueScale   = scaleRGBTo100(myPalette.scale[2]);
  adjustable.redShift    = scaleToAngles(myPalette.shift[0]);
  adjustable.greenShift  = scaleToAngles(myPalette.shift[1]);
  adjustable.blueShift   = scaleToAngles(myPalette.shift[2]);

  adjustable.hue         = scaleTo100(myPalette.hue);
  adjustable.saturation  = scaleTo100(myPalette.saturation);
  adjustable.contrast    = scaleTo100(myPalette.contrast);
  adjustable.brightness  = scaleTo100(myPalette.brightness);
  adjustable.gamma       = scaleTo100(myPalette.gamma);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void PaletteHandler::setPalette(string_view name)
{
  myOSystem.settings().setValue("palette", name);

  setPalette();
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void PaletteHandler::setPalette()
{
  if(myOSystem.hasConsole())
  {
    const string_view name = myOSystem.settings().getString("palette");

    // Load user-defined palette for this ROM
    if(name == SETTING_USER)
      loadUserPalette();

    PaletteArray palette{0};

    palette_get(&myPalette,
        palette_type_from_name(&myPalette, settings_get(myOSystem.settings().core(), "palette")),
        myOSystem.console().timing(), palette.data());
    myOSystem.frameBuffer().setTIAPalette(palette);
  }
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void PaletteHandler::loadUserPalette()
{
  if (!myOSystem.checkUserPalette(true))
    return;

  try
  {
    ByteBuffer in;
    const size_t size = myOSystem.paletteFile().read(in);
    palette_load_user(&myPalette, in.get(), size);
  }
  catch(...) { }
}
