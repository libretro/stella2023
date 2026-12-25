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

#include <regex>

#include "Cart.hxx"
#include "Control.hxx"
#include "cart_cm.h"
#include "PhosphorHandler.hxx"
#include "EventHandler.hxx"
#include "rom_detect.h"
#include "Props.hxx"
#include "PropsSet.hxx"
#include "Settings.hxx"
#include "Sound.hxx"
#include "StateManager.hxx"
#include "FrameBuffer.hxx"
#include "TIASurface.hxx"
#include "OSystem.hxx"
#include "serializer.h"
#ifndef __LIB_RETRO__
  #include "TimerManager.hxx"
#endif
#include "Version.hxx"
#ifndef __LIB_RETRO__
  #include "AudioQueue.hxx"
#endif
#include "AudioSettings.hxx"
#include "DevSettingsHandler.hxx"

#ifdef CHEATCODE_SUPPORT
  #include "CheatManager.hxx"
#endif
#ifdef DEBUGGER_SUPPORT
  #include "Debugger.hxx"
#endif

#include "Console.hxx"

namespace {
  // Emulation speed is a positive float that multiplies the framerate. However,
  // the UI controls adjust speed in terms of a speedup factor (1/10,
  // 1/9 .. 1/2, 1, 2, 3, .., 10). The following mapping and formatting
  // functions implement this conversion. The speedup factor is represented
  // by an integer value between -900 and 900 (0 means no speedup).

  constexpr int MAX_SPEED = 900;
  constexpr int MIN_SPEED = -900;
  constexpr int SPEED_STEP = 10;

  int mapSpeed(float speed)
  {
    speed = std::abs(speed);

    return BSPF::clamp(
      static_cast<int>(round(100 * (speed >= 1 ? speed - 1 : -1 / speed + 1))),
      MIN_SPEED, MAX_SPEED
    );
  }

  constexpr float unmapSpeed(int speed)
  {
    const float f_speed = static_cast<float>(speed) / 100;

    return speed < 0 ? -1 / (f_speed - 1) : 1 + f_speed;
  }

  string formatSpeed(int speed) {
    stringstream ss;

    ss
      << std::setw(3) << std::fixed << std::setprecision(0)
      << (unmapSpeed(speed) * 100);

    return ss.str();
  }

  void readTIAConfig(void* data, tia_config_t* config)
  {
    const Settings& settings = *static_cast<const Settings*>(data);
    const bool devSettings = settings.getBool("dev.settings");

    if(devSettings)
    {
      const string& type = settings.getString("dev.tia.type");
      const bool custom = BSPF::equalsIgnoreCase("custom", type);

      config->pl_inverted_phase_clock = custom
        ? settings.getBool("dev.tia.plinvphase")
        : BSPF::equalsIgnoreCase("koolaidman", type);
      config->ms_inverted_phase_clock = custom
        ? settings.getBool("dev.tia.msinvphase")
        : BSPF::equalsIgnoreCase("cosmicark", type);
      config->bl_inverted_phase_clock = custom
        ? settings.getBool("dev.tia.blinvphase") : false;
      config->pf_bits_delay = custom
        ? settings.getBool("dev.tia.delaypfbits")
        : BSPF::equalsIgnoreCase("pesco", type);
      config->pf_color_delay = custom
        ? settings.getBool("dev.tia.delaypfcolor")
        : BSPF::equalsIgnoreCase("quickstep", type);
      config->pf_score_glitch = custom
        ? settings.getBool("dev.tia.pfscoreglitch")
        : BSPF::equalsIgnoreCase("matchie", type);
      config->bk_color_delay = custom
        ? settings.getBool("dev.tia.delaybkcolor")
        : BSPF::equalsIgnoreCase("indy500", type);
      config->pl_swap_delay = custom
        ? settings.getBool("dev.tia.delayplswap")
        : BSPF::equalsIgnoreCase("heman", type);
      config->bl_swap_delay = custom
        ? settings.getBool("dev.tia.delayblswap") : false;
    }

    config->randomize = settings.getBool(devSettings ? "dev.tiarandom" : "plr.tiarandom");
    config->pins_driven = devSettings ? settings.getBool("dev.tiadriven") : false;

    config->jitter = settings.getBool(devSettings ? "dev.tv.jitter" : "plr.tv.jitter");
    config->jitter_sensitivity =
      settings.getInt(devSettings ? "dev.tv.jitter_sense" : "plr.tv.jitter_sense");
    config->jitter_recovery =
      settings.getInt(devSettings ? "dev.tv.jitter_recovery" : "plr.tv.jitter_recovery");
    config->color_loss = settings.getBool(devSettings ? "dev.colorloss" : "plr.colorloss");

    const string& colors = settings.getString("tia.dbgcolors");
    const size_t length = std::min(colors.size(), sizeof(config->fixed_color_letters) - 1);
    memcpy(config->fixed_color_letters, colors.data(), length);
    config->fixed_color_letters[length] = '\0';
    config->fixed_colors =
      settings.getBool(devSettings ? "dev.debugcolors" : "plr.debugcolors");

    const string& mode = settings.getString(PhosphorHandler::SETTING_MODE);
    config->auto_phosphor_auto_on = mode == PhosphorHandler::VALUE_AUTO_ON;
    config->auto_phosphor =
      config->auto_phosphor_auto_on || mode == PhosphorHandler::VALUE_AUTO;
  }
} // namespace

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
Console::Console(OSystem& osystem, unique_ptr<Cartridge>& cart,
                 const Properties& props, AudioSettings& audioSettings)
  : myOSystem{osystem},
    myEvent{osystem.eventHandler().event()},
    myProperties{props},
    myCart{std::move(cart)},
    myAudioSettings{audioSettings}
{
  const Settings& settings = myOSystem.settings();
  system_host_t host = systemHost(settings);

  host.phosphor_data = &myOSystem.frameBuffer();
  host.phosphor = [] (void* data, bool enable) {
    FrameBuffer& frameBuffer = *static_cast<FrameBuffer*>(data);

    frameBuffer.tiaSurface().enablePhosphor(enable);
#ifdef DEBUG_BUILD
    frameBuffer.showTextMessage(string("Phosphor effect automatically ") +
                                (enable ? "enabled" : "disabled"));
#endif
  };

  myMachine.reset(machine_new(myOSystem.random(), &myCart->core()->device, &host));
  if(!myMachine)
    throw std::bad_alloc();

  switches_init(switches(), &myEvent, static_cast<uInt8>(
    (myProperties.get(PropType::Console_RightDiff) == "B" ? 0 : SWITCH_RIGHT_A) |
    (myProperties.get(PropType::Console_LeftDiff) == "B" ? 0 : SWITCH_LEFT_A) |
    (myProperties.get(PropType::Console_TVType) == "COLOR" ? SWITCH_COLOR : 0)), false);
  check7800Mode();

  myOSystem.sound().stopWav();

  // Reinitialize the RNG
#ifdef __LIB_RETRO__
  // The same content and input always have to play out the same way
  rng_seed(myOSystem.random(), 0x2600);
#else
  rng_seed(myOSystem.random(), TimerManager::getTicks());
#endif

  // The real controllers for this console will be added later
  // For now, we just add dummy joystick controllers, since autodetection
  // runs the emulation for a while, and this may interfere with 'smart'
  // controllers such as the AVox and SaveKey
  myLeftControl  = make_unique<Controller>(
      controllerConfig(CONTROLLER_JOYSTICK, CONTROLLER_JACK_LEFT));
  myRightControl = make_unique<Controller>(
      controllerConfig(CONTROLLER_JOYSTICK, CONTROLLER_JACK_RIGHT));
  machine_plug(machine(), myLeftControl->core(), myRightControl->core());

  // Let the cart know how to query for the 'Cartridge.StartBank' property
  myCart->setStartBankFromPropsFunc([this]() {
    const string_view startbank = myProperties.get(PropType::Cart_StartBank);
    return (startbank == EmptyString || BSPF::equalsIgnoreCase(startbank, "AUTO"))
        ? -1 : BSPF::stoi(startbank);
  });

  // We can only initialize after all the devices/components have been created
  system_initialize(system());

  // Create developer/player settings handler (handles switching sets)
  myDevSettingsHandler = make_unique<DevSettingsHandler>(myOSystem);

  // Auto-detect NTSC/PAL mode if it's requested
  string autodetected;
  myDisplayFormat = myProperties.get(PropType::Display_Format);

  if (myDisplayFormat == "AUTO")
    myDisplayFormat = formatFromFilename();

  // Add the real controllers for this system
  // This must be done before the debugger is initialized
  setControllers(myProperties.get(PropType::Cart_MD5));

  // Pause audio and clear framebuffer while autodetection runs
  myOSystem.sound().pause(true);
  myOSystem.frameBuffer().clear();

  if(myDisplayFormat == "AUTO" || myOSystem.settings().getBool("rominfo"))
  {
    autodetectFrameLayout();

    if(myProperties.get(PropType::Display_Format) == "AUTO")
    {
      autodetected = "*";
      myCurrentFormat = 0;
      myFormatAutodetected = true;
    }
  }

  myConsoleInfo.DisplayFormat = myDisplayFormat + autodetected;

  // Set up the correct properties used when toggling format
  // Note that this can be overridden if a format is forced
  //   For example, if a PAL ROM is forced to be NTSC, it will use NTSC-like
  //   properties (60Hz, 262 scanlines, etc), but likely result in flicker
  if(myDisplayFormat == "NTSC")
  {
    myCurrentFormat = 1;
  }
  else if(myDisplayFormat == "PAL")
  {
    myCurrentFormat = 2;
  }
  else if(myDisplayFormat == "SECAM")
  {
    myCurrentFormat = 3;
  }
  else if(myDisplayFormat == "NTSC50")
  {
    myCurrentFormat = 4;
  }
  else if(myDisplayFormat == "PAL60")
  {
    myCurrentFormat = 5;
  }
  else if(myDisplayFormat == "SECAM60")
  {
    myCurrentFormat = 6;
  }
  setConsoleTiming();

  setTIAProperties();

  const bool joyallow4 = myOSystem.settings().getBool("joyallow4");
  myOSystem.eventHandler().allowAllDirections(joyallow4);

  // Reset the system to its power-on state
  system_reset(system(), false);
  m6532_update(riot());

  // Finally, add remaining info about the console
  myConsoleInfo.CartName   = myProperties.get(PropType::Cart_Name);
  myConsoleInfo.CartMD5    = myProperties.get(PropType::Cart_MD5);
  const bool swappedPorts  = properties().get(PropType::Console_SwapPorts) == "YES";
  myConsoleInfo.Control0   = myLeftControl->about(swappedPorts);
  myConsoleInfo.Control1   = myRightControl->about(swappedPorts);
  myConsoleInfo.BankSwitch = myCart->about();

  // Some carts have an associated nvram file
  myCart->setNVRamFile(myOSystem.nvramDir().getPath() + myConsoleInfo.CartName);

  // Let the other devices know about the new console
  system_console_changed(system(), timing());
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
Console::~Console()
{
  // Some smart controllers need to be informed that the console is going away
  myLeftControl->close();
  myRightControl->close();

#ifndef __LIB_RETRO__
  // The audio callback works with our timing and queue; it must not run
  // again before another console has opened the sound device
  myOSystem.sound().pause(true);

  // Close audio to prevent invalid access in the audio callback
  if(myAudioQueue)
  {
    myAudioQueue->closeSink(nullptr);  // TODO: is this needed?
    myAudioQueue.reset();
  }
#endif
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void Console::setConsoleTiming()
{
  if (myDisplayFormat == "NTSC" || myDisplayFormat == "NTSC50")
  {
    myMachine->system.timing = CONSOLE_NTSC;
  }
  else if (myDisplayFormat == "PAL" || myDisplayFormat == "PAL60")
  {
    myMachine->system.timing = CONSOLE_PAL;
  }
  else if (myDisplayFormat == "SECAM" || myDisplayFormat == "SECAM60")
  {
    myMachine->system.timing = CONSOLE_SECAM;
  }
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void Console::simulateInput(bool pressed)
{
  EventHandler& eventHandler = myOSystem.eventHandler();

  // Console
  eventHandler.handleEvent(Event::ConsoleSelect, pressed);
  eventHandler.handleEvent(Event::ConsoleReset, pressed);
  // Various controller types
  eventHandler.handleEvent(Event::LeftJoystickFire, pressed);
  eventHandler.handleEvent(Event::RightJoystickFire, pressed);
  // Required for Console::redetectFrameLayout
  eventHandler.handleEvent(Event::LeftPaddleAFire, pressed);
  eventHandler.handleEvent(Event::LeftPaddleBFire, pressed);
  eventHandler.handleEvent(Event::RightPaddleAFire, pressed);
  eventHandler.handleEvent(Event::RightPaddleBFire, pressed);
  eventHandler.handleEvent(Event::LeftDrivingFire, pressed);
  eventHandler.handleEvent(Event::RightDrivingFire, pressed);
  m6532_update(riot());
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void Console::autodetectFrameLayout(bool reset)
{
  // Run the TIA, looking for PAL scanline patterns
  // We turn off the SuperCharger progress bars, otherwise the SC BIOS
  // will take over 250 frames!
  // The 'fastscbios' option must be changed before the system is reset
  Settings& settings = myOSystem.settings();
  const bool fastscbios = settings.getBool("fastscbios");
  settings.setValue("fastscbios", true);

  frame_manager_t frameLayoutDetector;
  frame_manager_init(&frameLayoutDetector, FRAME_MANAGER_DETECTOR);
  tia_set_frame_manager(tia(), &frameLayoutDetector, true);

  if (reset) {
    system_reset(system(), true);
    m6532_update(riot());
  }

  // Sample colors, ratio is 1/5 title (if existing), 4/5 game screen.
  for(int i = 0; i < 20; ++i)
    machine_run(machine(), nullptr, MACHINE_FRAME_CYCLES);

  simulateInput(true);
  machine_run(machine(), nullptr, MACHINE_FRAME_CYCLES);
  simulateInput(false);

  for(int i = 0; i < 40; ++i)
    machine_run(machine(), nullptr, MACHINE_FRAME_CYCLES);

  switch(frame_manager_detected_layout(&frameLayoutDetector,
    settings.getBool("detectpal60"), settings.getBool("detectntsc50")))
  {
    case FRAME_LAYOUT_PAL:
      myDisplayFormat = "PAL";
      break;

    case FRAME_LAYOUT_PAL60:
      myDisplayFormat = "PAL60";
      logger_debug("TV format changed from NTSC to PAL-60");
      break;

    case FRAME_LAYOUT_NTSC50:
      myDisplayFormat = "NTSC50";
      logger_debug("TV format changed from PAL to NTSC-50");
      break;

    default:
      myDisplayFormat = "NTSC";
      break;
  }

  tia_set_frame_manager(tia(), &myMachine->frame_manager, false);

  // Don't forget to reset the SC progress bars again
  settings.setValue("fastscbios", fastscbios);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void Console::redetectFrameLayout()
{
  serializer_t s;

  serializer_init(&s);
  save(&s);
  autodetectFrameLayout(false);
  load(&s);
  serializer_free(&s);

  initializeAudio();
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
string Console::formatFromFilename() const
{
  static const BSPF::array2D<string, 8, 2> Pattern = {{
    { R"([ _\-(\[<]+NTSC[ _-]?50)",          "NTSC50"  },
    { R"([ _\-(\[<]+PAL[ _-]?N[ _\-)\]>.])", "NTSC50"  }, // PAL-N == NTSC50
    { R"([ _\-(\[<]+PAL[ _-]?60)",           "PAL60"   },
    { R"([ _\-(\[<]+SECAM[ _-]?60)",         "SECAM60" },
    { R"([ _\-(\[<]+NTSC[ _\-)\]>.])",       "NTSC"    },
    { R"([ _\-(\[<]+PAL[ _-]?M[ _\-)\]>.])", "NTSC"    }, // PAL-M == NTSC
    { R"([ _\-(\[<]+PAL[ _\-)\]>.])",        "PAL"     },
    { R"([ _\-(\[<]+SECAM[ _\-)\]>.])",      "SECAM"   }
  }};

  // Get filename, and search using regex's above
  const string_view filename = myOSystem.romFile().getName();
  for(const auto& pat: Pattern)
  {
    try
    {
      const std::regex rgx(pat[0], std::regex_constants::icase);
      if(std::regex_search(filename.cbegin(), filename.cend(), rgx))
        return pat[1];
    }
    catch(...)
    {
      continue;
    }
  }

  // Nothing found
  return "AUTO";
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
bool Console::save(serializer_t* out) const
{
  return machine_save(machine(), out);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
bool Console::load(serializer_t* in)
{
  return machine_load(machine(), in);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void Console::selectFormat(int direction)
{
  Int32 format = myCurrentFormat;

  format = BSPF::clampw(format + direction, 0, 6);

  setFormat(format, true);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void Console::setFormat(uInt32 format, bool force)
{
  if(!force && myCurrentFormat == format)
    return;

  string saveformat, message, autodetected;

  myCurrentFormat = format;
  switch(myCurrentFormat)
  {
    case 0:  // auto-detect
    {
      if (!force && myFormatAutodetected) return;

      myDisplayFormat = formatFromFilename();
      if (myDisplayFormat == "AUTO")
      {
        redetectFrameLayout();
        myFormatAutodetected = true;
        autodetected = "*";
        message = "Auto-detect mode: " + myDisplayFormat;
      }
      else
      {
        message = myDisplayFormat + " mode";
      }
      saveformat = "AUTO";
      setConsoleTiming();
      break;
    }
    case 1:
      saveformat = myDisplayFormat = "NTSC";
      myMachine->system.timing = CONSOLE_NTSC;
      message = "NTSC mode";
      myFormatAutodetected = false;
      break;
    case 2:
      saveformat = myDisplayFormat = "PAL";
      myMachine->system.timing = CONSOLE_PAL;
      message = "PAL mode";
      myFormatAutodetected = false;
      break;
    case 3:
      saveformat = myDisplayFormat = "SECAM";
      myMachine->system.timing = CONSOLE_SECAM;
      message = "SECAM mode";
      myFormatAutodetected = false;
      break;
    case 4:
      saveformat = myDisplayFormat = "NTSC50";
      myMachine->system.timing = CONSOLE_NTSC;
      message = "NTSC50 mode";
      myFormatAutodetected = false;
      break;
    case 5:
      saveformat = myDisplayFormat = "PAL60";
      myMachine->system.timing = CONSOLE_PAL;
      message = "PAL60 mode";
      myFormatAutodetected = false;
      break;
    case 6:
      saveformat = myDisplayFormat = "SECAM60";
      myMachine->system.timing = CONSOLE_SECAM;
      message = "SECAM60 mode";
      myFormatAutodetected = false;
      break;
    default:  // satisfy compiler
      break;
  }
  myProperties.set(PropType::Display_Format, saveformat);

  myConsoleInfo.DisplayFormat = myDisplayFormat + autodetected;

  setTIAProperties();
  if(myOSystem.eventHandler().inTIAMode())
  {
    initializeVideo();    // takes care of refreshing the screen
    initializeAudio();    // ensure that audio synthesis is set up to match emulation rate
    myOSystem.resetFps(); // Reset FPS measurement

    enableColorLoss(myOSystem.settings().getBool(
      myOSystem.settings().getBool("dev.settings") ? "dev.colorloss" : "plr.colorloss"));

    myOSystem.frameBuffer().showTextMessage(message);
  }

  // Let the other devices know about the console change
  system_console_changed(system(), timing());
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void Console::toggleColorLoss(bool toggle)
{
  bool colorloss = tia_color_loss_enabled(tia());
  if(toggle)
  {
    colorloss = !colorloss;
    if(tia_enable_color_loss(tia(), colorloss))
      myOSystem.settings().setValue(
        myOSystem.settings().getBool("dev.settings") ? "dev.colorloss" : "plr.colorloss", colorloss);
    else {
      myOSystem.frameBuffer().showTextMessage(
        "PAL color-loss not available in non PAL modes");
      return;
    }
  }
  const string message = string("PAL color-loss ") + (colorloss ? "enabled" : "disabled");
  myOSystem.frameBuffer().showTextMessage(message);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void Console::enableColorLoss(bool state)
{
  tia_enable_color_loss(tia(), state);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void Console::toggleInter(bool toggle)
{
  if(myOSystem.settings().getString("video") != "software")
  {
    bool enabled = myOSystem.settings().getBool("tia.inter");

    if(toggle)
    {
      enabled = !enabled;

      myOSystem.settings().setValue("tia.inter", enabled);

      // Apply potential setting changes to the TIA surface
      myOSystem.frameBuffer().tiaSurface().updateSurfaceSettings();
    }
    ostringstream ss;

    ss << "Interpolation " << (enabled ? "enabled" : "disabled");
    myOSystem.frameBuffer().showTextMessage(ss.str());
  }
  else
    myOSystem.frameBuffer().showTextMessage(
      "Interpolation not available for Software renderer");
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void Console::toggleTurbo()
{
  const bool enabled = myOSystem.settings().getBool("turbo");

  myOSystem.settings().setValue("turbo", !enabled);

  // update rate
  initializeAudio();

  // update VSync
  initializeVideo();

  ostringstream ss;
  ss << "Turbo mode " << (!enabled ? "enabled" : "disabled");
  myOSystem.frameBuffer().showTextMessage(ss.str());
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void Console::changeSpeed(int direction)
{
  int speed = mapSpeed(myOSystem.settings().getFloat("speed"));
  const bool turbo = myOSystem.settings().getBool("turbo");

  speed = BSPF::clamp(speed + direction * SPEED_STEP, MIN_SPEED, MAX_SPEED);
  myOSystem.settings().setValue("speed", unmapSpeed(speed));

  // update rate
  initializeAudio();

  if(turbo)
  {
    myOSystem.settings().setValue("turbo", false);
    // update VSync
    initializeVideo();
  }

  ostringstream val;

  val << formatSpeed(speed) << "%";
  myOSystem.frameBuffer().showGaugeMessage("Emulation speed", val.str(), speed, MIN_SPEED, MAX_SPEED);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void Console::togglePhosphor(bool toggle)
{
  bool enable = myOSystem.frameBuffer().tiaSurface().phosphorEnabled();

  if(toggle)
  {
    enable = !enable;
    if(!enable)
      myProperties.set(PropType::Display_Phosphor, "NO");
    else
      myProperties.set(PropType::Display_Phosphor, "YES");
    myOSystem.frameBuffer().tiaSurface().enablePhosphor(enable);

    // disable auto-phosphor
    tia_enable_auto_phosphor(tia(), false, false);
  }

  ostringstream msg;
  msg << "Phosphor effect " << (enable ? "enabled" : "disabled");
  myOSystem.frameBuffer().showTextMessage(msg.str());
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void Console::cyclePhosphorMode(int direction)
{
  static constexpr std::array<string_view, PhosphorHandler::NumTypes> MESSAGES = {
    "by ROM", "always on", "auto-enabled", "auto-enabled/disabled"
  };
  PhosphorHandler::PhosphorMode mode =
    PhosphorHandler::toPhosphorMode(myOSystem.settings().getString(PhosphorHandler::SETTING_MODE));

  if(direction)
  {
    mode = static_cast<PhosphorHandler::PhosphorMode>
      (BSPF::clampw(mode + direction, 0, static_cast<int>(PhosphorHandler::NumTypes - 1)));
    switch(mode)
    {
      case PhosphorHandler::Always:
        myOSystem.frameBuffer().tiaSurface().enablePhosphor(
          true, myOSystem.settings().getInt(PhosphorHandler::SETTING_BLEND));
        tia_enable_auto_phosphor(tia(), false, false);
        break;

      case PhosphorHandler::Auto_on:
      case PhosphorHandler::Auto:
        myOSystem.frameBuffer().tiaSurface().enablePhosphor(
          false, myOSystem.settings().getInt(PhosphorHandler::SETTING_BLEND));
        tia_enable_auto_phosphor(tia(), true, mode == PhosphorHandler::Auto_on);
        break;

      default: // PhosphorHandler::ByRom
        myOSystem.frameBuffer().tiaSurface().enablePhosphor(
          myProperties.get(PropType::Display_Phosphor) == "YES",
          BSPF::stoi(myProperties.get(PropType::Display_PPBlend)));
        tia_enable_auto_phosphor(tia(), false, false);
        break;
    }
    myOSystem.settings().setValue(PhosphorHandler::SETTING_MODE,
                                  PhosphorHandler::toPhosphorName(mode));
  }
  ostringstream msg;
  msg << "Phosphor mode " << MESSAGES[mode];
  myOSystem.frameBuffer().showTextMessage(msg.str());
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void Console::changePhosphor(int direction)
{
  int blend = BSPF::stoi(myProperties.get(PropType::Display_PPBlend));

  if(direction)
  {
    blend = BSPF::clamp(blend + direction * 2, 0, 100);
    myOSystem.frameBuffer().tiaSurface().enablePhosphor(true, blend);
  }

  ostringstream val;
  val << blend;
  myProperties.set(PropType::Display_PPBlend, val.str());
  if(blend)
    val << "%";
  else
  {
    val.str("");
    val << "Off";
  }
  myOSystem.frameBuffer().showGaugeMessage("Phosphor blend", val.str(), blend);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void Console::setProperties(const Properties& props)
{
  myProperties = props;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
FBInitStatus Console::initializeVideo(bool full)
{
  FBInitStatus fbstatus = FBInitStatus::Success;

  if(full)
  {
    auto size = myOSystem.settings().getBool("tia.correct_aspect") ?
      Common::Size(TIA_VIEWABLE_WIDTH, TIA_VIEWABLE_HEIGHT) :
      Common::Size(2 * tia_width(tia()), tia_height(tia()));

    const bool devSettings = myOSystem.settings().getBool("dev.settings");
    const string title = string{"Stella "} + STELLA_VERSION +
                   ": \"" + myProperties.get(PropType::Cart_Name) + "\"";
    fbstatus = myOSystem.frameBuffer().createDisplay(title,
        BufferType::Emulator, size, false);
    if(fbstatus != FBInitStatus::Success)
      return fbstatus;

    myOSystem.frameBuffer().showFrameStats(
      myOSystem.settings().getBool(devSettings ? "dev.stats" : "plr.stats"));
  }
  return fbstatus;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void Console::initializeAudio()
{
  myEmulationTiming
    .updatePlaybackRate(myAudioSettings.sampleRate())
    .updatePlaybackPeriod(myAudioSettings.fragmentSize())
    .updateAudioQueueExtraFragments(myAudioSettings.bufferSize())
    .updateAudioQueueHeadroom(myAudioSettings.headroom())
    .updateSpeedFactor(myOSystem.settings().getBool("turbo")
      ? 50.0F
      : myOSystem.settings().getFloat("speed"));

#ifdef __LIB_RETRO__
  tia_set_audio_stereo(tia(), useStereoAudio());
#else
  createAudioQueue();
  tia_audio_set_queue(&tia()->audio,
    [] (void* queue, Int16* fragment) {
      return static_cast<AudioQueue*>(queue)->enqueue(fragment);
    },
    myAudioQueue.get(), myAudioQueue->enqueue(), myAudioQueue->fragmentSize(),
    myAudioQueue->isStereo());
  tia_set_audio_rewind_mode(tia(), myOSystem.state().mode() != StateManager::Mode::Off);

  myOSystem.sound().open(myAudioQueue, &myEmulationTiming);
#endif
}

/* Original frying research and code by Fred Quimby.
   I've tried the following variations on this code:
   - Both OR and Exclusive OR instead of AND. This generally crashes the game
     without ever giving us realistic "fried" effects.
   - Loop only over the RIOT RAM. This still gave us frying-like effects, but
     it seemed harder to duplicate most effects. I have no idea why, but
     munging the TIA regs seems to have some effect (I'd think it wouldn't).

   Fred says he also tried mangling the PC and registers, but usually it'd just
   crash the game (e.g. black screen, no way out of it).

   It's definitely easier to get some effects (e.g. 255 lives in Battlezone)
   with this code than it is on a real console. My guess is that most "good"
   frying effects come from a RIOT location getting cleared to 0. Fred's
   code is more likely to accomplish this than frying a real console is...

   Until someone comes up with a more accurate way to emulate frying, I'm
   leaving this as Fred posted it.   -- B.
*/
// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void Console::fry() const
{
  for(int i = 0; i < 0x100; i += rng_next(system()->rng) % 4)
    system_poke(system(), i, system_peek(system(), i, SYSTEM_ACCESS_NONE) & rng_next(system()->rng),
                SYSTEM_ACCESS_NONE);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void Console::changeVerticalCenter(int direction)
{
  Int32 vcenter = tia_vcenter(tia());

  vcenter = BSPF::clamp(vcenter + direction, tia_min_vcenter(tia()), tia_max_vcenter(tia()));

  ostringstream ss, val;
  ss << vcenter;

  myProperties.set(PropType::Display_VCenter, ss.str());
  if (vcenter != tia_vcenter(tia())) tia_set_vcenter(tia(), vcenter);

  val << (vcenter ? vcenter > 0 ? "+" : "" : " ") << vcenter << "px";
  myOSystem.frameBuffer().showGaugeMessage("V-Center", val.str(), vcenter,
                                      tia_min_vcenter(tia()), tia_max_vcenter(tia()));
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void Console::updateVcenter(Int32 vcenter)
{
  if ((vcenter > TIA_MAX_VCENTER) || (vcenter < TIA_MIN_VCENTER))
    return;

  if (vcenter != tia_vcenter(tia())) tia_set_vcenter(tia(), vcenter);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void Console::changeVSizeAdjust(int direction)
{
  Int32 newAdjustVSize = tia_adjust_vsize(tia());

  newAdjustVSize = BSPF::clamp(newAdjustVSize + direction, -5, 5);

  if (newAdjustVSize != tia_adjust_vsize(tia())) {
      tia_set_adjust_vsize(tia(), newAdjustVSize);
      myOSystem.settings().setValue("tia.vsizeadjust", newAdjustVSize);
      initializeVideo();
  }

  ostringstream val;

  val << (newAdjustVSize ? newAdjustVSize > 0 ? "+" : "" : " ")
      << newAdjustVSize << "%";
  myOSystem.frameBuffer().showGaugeMessage("V-Size", val.str(), newAdjustVSize, -5, 5);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void Console::toggleCorrectAspectRatio(bool toggle)
{
  bool enabled = myOSystem.settings().getBool("tia.correct_aspect");

  if(toggle)
  {
    enabled = !enabled;
    myOSystem.settings().setValue("tia.correct_aspect", enabled);
    initializeVideo();
  }
  const string& message = string("Correct aspect ratio ") +
      (enabled ? "enabled" : "disabled");

  myOSystem.frameBuffer().showTextMessage(message);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void Console::setTIAProperties()
{
  const Int32 vcenter = BSPF::clamp(
    static_cast<Int32>(BSPF::stoi(myProperties.get(PropType::Display_VCenter))), FRAME_MANAGER_MIN_VCENTER, FRAME_MANAGER_MAX_VCENTER
  );

  if(gameRefreshRate() == 60)
  {
    // Assume we've got ~262 scanlines (NTSC-like format)
    tia_set_layout(tia(), FRAME_LAYOUT_NTSC);
  }
  else
  {
    // Assume we've got ~312 scanlines (PAL-like format)
    tia_set_layout(tia(), FRAME_LAYOUT_PAL);
  }

  tia_set_adjust_vsize(tia(), myOSystem.settings().getInt("tia.vsizeadjust"));
  tia_set_vcenter(tia(), vcenter);

  myEmulationTiming.updateFrameLayout(tia_frame_layout(tia()));
  myEmulationTiming.updateConsoleTiming(timing());
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
bool Console::useStereoAudio() const
{
  return myOSystem.settings().getBool(AudioSettings::SETTING_STEREO)
    || myProperties.get(PropType::Cart_Sound) == "STEREO";
}

#ifndef __LIB_RETRO__
// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void Console::createAudioQueue()
{
  myAudioQueue = make_shared<AudioQueue>(
    myEmulationTiming.audioFragmentSize(),
    myEmulationTiming.audioQueueCapacity(),
    useStereoAudio()
  );
}
#endif

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void Console::setControllers(const string& romMd5)
{
  // The new ones may need the EEPROM file or the serial port of the old ones
  myLeftControl->close();
  myRightControl->close();

  // Check for CompuMate scheme; it is special in that its keyboard is both of
  // the controllers
  if(myCart->detectedType() == "CM")
  {
    // The cartridge says which column of the keyboard is read
    auto* const cart = reinterpret_cast<cart_cm_t*>(
        myCart->core());
    cart->column = 0;

    myLeftControl  = make_unique<Controller>(
        controllerConfig(CONTROLLER_COMPUMATE, CONTROLLER_JACK_LEFT));
    myRightControl = make_unique<Controller>(
        controllerConfig(CONTROLLER_COMPUMATE, CONTROLLER_JACK_RIGHT));
    controller_link_compumate(myLeftControl->core(), myRightControl->core(), &cart->column);
    myOSystem.eventHandler().defineKeyControllerMappings(
        CONTROLLER_COMPUMATE, CONTROLLER_JACK_LEFT, myProperties);
    myOSystem.eventHandler().defineJoyControllerMappings(
        CONTROLLER_COMPUMATE, CONTROLLER_JACK_LEFT, myProperties);
  }
  else
  {
    // Setup the controllers based on properties
    controller_type leftType =
        controller_type_from_prop(myProperties.get(PropType::Controller_Left).c_str());
    controller_type rightType =
        controller_type_from_prop(myProperties.get(PropType::Controller_Right).c_str());
    size_t size = 0;
    const uInt8* const image = myCart->getImage(size);
    const bool swappedPorts =
        myProperties.get(PropType::Console_SwapPorts) == "YES";

    // Try to detect controllers
    if(image != nullptr && size != 0)
    {
      logger_debug((myProperties.get(PropType::Cart_Name) + ":").c_str());
      leftType = rom_detect_controller(image, size, leftType,
          !swappedPorts ? CONTROLLER_JACK_LEFT : CONTROLLER_JACK_RIGHT, myOSystem.settings().getBool("rominfo"), false);
      rightType = rom_detect_controller(image, size, rightType,
          !swappedPorts ? CONTROLLER_JACK_RIGHT : CONTROLLER_JACK_LEFT, myOSystem.settings().getBool("rominfo"), false);
    }

    unique_ptr<Controller>
      leftC = getControllerPort(leftType, CONTROLLER_JACK_LEFT, romMd5),
      rightC = getControllerPort(rightType, CONTROLLER_JACK_RIGHT, romMd5);

    // Swap the ports if necessary
    if(!swappedPorts)
    {
      myLeftControl = std::move(leftC);
      myRightControl = std::move(rightC);
    }
    else
    {
      myLeftControl = std::move(rightC);
      myRightControl = std::move(leftC);
    }
  }

  machine_plug(machine(), myLeftControl->core(), myRightControl->core());

  // now that we know the controllers, enable the event mappings
  myOSystem.eventHandler().enableEmulationKeyMappings();
  myOSystem.eventHandler().enableEmulationJoyMappings();

  myOSystem.eventHandler().setMouseControllerMode(myOSystem.settings().getString("usemouse"));
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void Console::changeLeftController(int direction)
{
  int type = static_cast<int>(controller_type_from_prop(myProperties.get(PropType::Controller_Left).c_str()));
  if(!type)
    type = static_cast<int>(controller_type_from_prop(leftController().name().c_str()));
  type = BSPF::clampw(type + direction,
                      1, static_cast<int>(CONTROLLER_LAST) - 1);

  myProperties.set(PropType::Controller_Left, controller_list[type].prop_name);
  setControllers(myProperties.get(PropType::Cart_MD5));

  ostringstream msg;
  msg << "Left controller " << controller_list[type].name;
  myOSystem.frameBuffer().showTextMessage(msg.str());
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void Console::changeRightController(int direction)
{
  int type = static_cast<int>(controller_type_from_prop(myProperties.get(PropType::Controller_Right).c_str()));
  if(!type)
    type = static_cast<int>(controller_type_from_prop(rightController().name().c_str()));
  type = BSPF::clampw(type + direction,
                      1, static_cast<int>(CONTROLLER_LAST) - 1);

  myProperties.set(PropType::Controller_Right, controller_list[type].prop_name);
  setControllers(myProperties.get(PropType::Cart_MD5));

  ostringstream msg;
  msg << "Right controller " << controller_list[type].name;
  myOSystem.frameBuffer().showTextMessage(msg.str());
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
controller_config_t Console::controllerConfig(controller_type type, controller_jack port) const
{
  controller_config_t config{};

  config.events = &myEvent;
  config.system = system();
  config.host   = Controller::host(myOSystem);
  config.type   = type;
  config.jack   = port;

  return config;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void Console::getQuadTariTypes(controller_jack port, controller_type types[2]) const
{
  const bool left = port == CONTROLLER_JACK_LEFT;

  types[0] = controller_type_from_prop(myProperties.get(
      left ? PropType::Controller_Left1 : PropType::Controller_Right1).c_str());
  types[1] = controller_type_from_prop(myProperties.get(
      left ? PropType::Controller_Left2 : PropType::Controller_Right2).c_str());

  // This will detect the same controller for 1st and 2nd controller
  size_t size = 0;
  const uInt8* const image = myCart->getImage(size);

  if(image != nullptr && size != 0 &&
     (types[0] == CONTROLLER_UNKNOWN || types[1] == CONTROLLER_UNKNOWN))
  {
    const controller_type detected = rom_detect_controller(image, size,
        CONTROLLER_UNKNOWN, port, myOSystem.settings().getBool("rominfo"), true);

    if(types[0] == CONTROLLER_UNKNOWN)
      types[0] = detected;
    if(types[1] == CONTROLLER_UNKNOWN)
      types[1] = detected;
  }
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
unique_ptr<Controller> Console::getControllerPort(
    controller_type type, controller_jack port, const string& romMd5)
{
  EventHandler& eventHandler = myOSystem.eventHandler();

  if(type != CONTROLLER_QUAD_TARI)
  {
    eventHandler.defineKeyControllerMappings(type, port, myProperties);
    eventHandler.defineJoyControllerMappings(type, port, myProperties);
  }

  switch(type)
  {
    case CONTROLLER_PADDLES:
    case CONTROLLER_PADDLES_IAXIS:
    case CONTROLLER_PADDLES_IAXDR:
      paddles_set_center(0, BSPF::stoi(myProperties.get(PropType::Controller_PaddlesXCenter)));
      paddles_set_center(1, BSPF::stoi(myProperties.get(PropType::Controller_PaddlesYCenter)));
      paddles_set_sensitivity(myOSystem.settings().getInt("psense"));
      break;

    case CONTROLLER_COMPUMATE:
      // It doesn't work without its cartridge, but it may have been changed
      // by user dialog
      type = CONTROLLER_JOYSTICK;
      break;

    default:
      break;
  }

  const string& serialPort = myOSystem.settings().getString("avoxport");
  controller_config_t config = controllerConfig(type, port);

  config.rom_md5      = romMd5.c_str();
  config.serial_port  = serialPort.c_str();
  config.swap_paddles = myProperties.get(PropType::Controller_SwapPaddles) == "YES";
  if(type == CONTROLLER_QUAD_TARI)
    getQuadTariTypes(port, config.attached);

  unique_ptr<Controller> controller = make_unique<Controller>(config);

  if(type == CONTROLLER_QUAD_TARI)
  {
    const controller_type first  = controller->firstController().type(),
                          second = controller->secondController().type();

    eventHandler.defineKeyControllerMappings(type, port, myProperties, first, second);
    eventHandler.defineJoyControllerMappings(type, port, myProperties, first, second);
  }

  return controller;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void Console::toggleSwapPorts(bool toggle)
{
  bool swapped = myProperties.get(PropType::Console_SwapPorts) == "YES";

  if(toggle)
  {
    swapped = !swapped;
    myProperties.set(PropType::Console_SwapPorts, (swapped ? "YES" : "NO"));
    //myOSystem.propSet().insert(myProperties);
    setControllers(myProperties.get(PropType::Cart_MD5));
  }

  ostringstream msg;
  msg << "Swap ports " << (swapped ? "enabled" : "disabled");
  myOSystem.frameBuffer().showTextMessage(msg.str());
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void Console::toggleSwapPaddles(bool toggle)
{
  bool swapped = myProperties.get(PropType::Controller_SwapPaddles) == "YES";

  if(toggle)
  {
    swapped = !swapped;
    myProperties.set(PropType::Controller_SwapPaddles, (swapped ? "YES" : "NO"));
    //myOSystem.propSet().insert(myProperties);
    setControllers(myProperties.get(PropType::Cart_MD5));
  }

  ostringstream msg;
  msg << "Swap paddles " << (swapped ? "enabled" : "disabled");
  myOSystem.frameBuffer().showTextMessage(msg.str());
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void Console::changePaddleCenterX(int direction)
{
  const int center =
    BSPF::clamp(BSPF::stoi(myProperties.get(PropType::Controller_PaddlesXCenter)) + direction,
                PADDLES_MIN_ANALOG_CENTER, PADDLES_MAX_ANALOG_CENTER);
  myProperties.set(PropType::Controller_PaddlesXCenter, std::to_string(center));
  paddles_set_center(0, center);

  ostringstream val;
  val << (center ? center > 0 ? "+" : "" : " ") << center * 5 << "px";
  myOSystem.frameBuffer().showGaugeMessage("Paddles x-center ", val.str(), center,
                                           PADDLES_MIN_ANALOG_CENTER, PADDLES_MAX_ANALOG_CENTER);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void Console::changePaddleCenterY(int direction)
{
  const int center =
    BSPF::clamp(BSPF::stoi(myProperties.get(PropType::Controller_PaddlesYCenter)) + direction,
                PADDLES_MIN_ANALOG_CENTER, PADDLES_MAX_ANALOG_CENTER);
  myProperties.set(PropType::Controller_PaddlesYCenter, std::to_string(center));
  paddles_set_center(1, center);

  ostringstream val;
  val << (center ? center > 0 ? "+" : "" : " ") << center * 5 << "px";
  myOSystem.frameBuffer().showGaugeMessage("Paddles y-center ", val.str(), center,
                                           PADDLES_MIN_ANALOG_CENTER, PADDLES_MAX_ANALOG_CENTER);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void Console::changePaddleAxesRange(int direction)
{
  istringstream m_axis(myProperties.get(PropType::Controller_MouseAxis));
  string mode = "AUTO";
  int range{0};

  m_axis >> mode;
  if(!(m_axis >> range))
    range = PADDLES_MAX_MOUSE_RANGE;

  range = BSPF::clamp(range + direction,
                      PADDLES_MIN_MOUSE_RANGE, PADDLES_MAX_MOUSE_RANGE);

  ostringstream control;
  control << mode;
  if(range != 100)
    control << " " << std::to_string(range);
  myProperties.set(PropType::Controller_MouseAxis, control.str());

  paddles_set_range(range);

  ostringstream val;
  val << range << "%";
  myOSystem.frameBuffer().showGaugeMessage("Mouse axes range", val.str(), range);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void Console::toggleAutoFire(bool toggle)
{
  bool enabled = myOSystem.settings().getBool("autofire");

  if(toggle)
  {
    enabled = !enabled;
    myOSystem.settings().setValue("autofire", enabled);
    controller_set_auto_fire(enabled);
  }

  ostringstream ss;
  ss << "Autofire " << (enabled ? "enabled" : "disabled");
  myOSystem.frameBuffer().showTextMessage(ss.str());
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void Console::changeAutoFireRate(int direction)
{
  const Int32 scanlines = std::max<Int32>(tia_scanlines_last_frame(tia()), 240);
  const bool isNTSC = scanlines <= 287;

  int rate = myOSystem.settings().getInt("autofirerate");

  rate = BSPF::clamp(rate + direction, 0, isNTSC ? 30 : 25);

  myOSystem.settings().setValue("autofirerate", rate);
  controller_set_auto_fire_rate(rate, true);

  ostringstream val;

  if(rate)
  {
    myOSystem.settings().setValue("autofire", true);
    controller_set_auto_fire(true);
    val << rate << " Hz";
  }
  else
    val << "Off";

  myOSystem.frameBuffer().showGaugeMessage("Autofire rate", val.str(), rate, 0, isNTSC ? 30 : 25);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
float Console::currentFrameRate() const
{
  return
    (timing() == CONSOLE_NTSC ? 262.F * 60.F : 312.F * 50.F) /
     tia_frame_buffer_scanlines_last_frame(tia());
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
int Console::gameRefreshRate() const
{
  return
    myDisplayFormat == "NTSC" || myDisplayFormat == "PAL60" ||
    myDisplayFormat == "SECAM60" ? 60 : 50;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void Console::toggleDeveloperSet(bool toggle)
{
  bool devSettings = myOSystem.settings().getBool("dev.settings");
  if(toggle)
  {
    devSettings = !devSettings;
    const DevSettingsHandler::SettingsSet set = devSettings
      ? DevSettingsHandler::SettingsSet::developer
      : DevSettingsHandler::SettingsSet::player;

    myOSystem.settings().setValue("dev.settings", devSettings);
    myDevSettingsHandler->loadSettings(set);
    myDevSettingsHandler->applySettings(set);
  }
  const string message = (devSettings ? "Developer" : "Player") + string(" settings enabled");

  myOSystem.frameBuffer().showTextMessage(message);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void Console::toggleTIABit(enum tia_bit bit, string_view bitname,
                           bool show, bool toggle) const
{
  const bool result = tia_toggle_bit(tia(), bit, toggle ? 2 : 3);
  const string message = string{bitname} + (result ? " enabled" : " disabled");

  myOSystem.frameBuffer().showTextMessage(message);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void Console::toggleBits(bool toggle) const
{
  const bool enabled = tia_toggle_bits(tia(), toggle);
  const string message = string("TIA bits ") + (enabled ? "enabled" : "disabled");

  myOSystem.frameBuffer().showTextMessage(message);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void Console::toggleTIACollision(enum tia_bit bit, string_view bitname,
                                 bool show, bool toggle) const
{
  const bool result = tia_toggle_collision(tia(), bit, toggle ? 2 : 3);
  const string message = string{bitname} +
      (result ? " collision enabled" : " collision disabled");

  myOSystem.frameBuffer().showTextMessage(message);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void Console::toggleCollisions(bool toggle) const
{
  const bool enabled = tia_toggle_collisions(tia(), toggle);
  const string message = string("TIA collisions ") + (enabled ? "enabled" : "disabled");

  myOSystem.frameBuffer().showTextMessage(message);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void Console::toggleFixedColors(bool toggle) const
{
  const bool enabled = toggle ? tia_toggle_fixed_colors(tia()) : tia_using_fixed_colors(tia());
  const string message = string("Fixed debug colors ") + (enabled ? "enabled" : "disabled");

  myOSystem.frameBuffer().showTextMessage(message);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void Console::toggleJitter(bool toggle) const
{
  const bool enabled = tia_toggle_jitter(tia(), toggle ? 2 : 3);
  const string message = string("TV scanline jitter ") + (enabled ? "enabled" : "disabled");

  myOSystem.settings().setValue(
    myOSystem.settings().getBool("dev.settings") ? "dev.tv.jitter" : "plr.tv.jitter", enabled);
  myOSystem.frameBuffer().showTextMessage(message);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void Console::changeJitterSense(int direction) const
{
  const string prefix = myOSystem.settings().getBool("dev.settings") ? "dev." : "plr.";
  int sensitivity = myOSystem.settings().getInt(prefix + "tv.jitter_sense");
  const bool enabled = direction ? sensitivity + direction > 0 : tia_toggle_jitter(tia(), 3);

  // if disabled, enable before first before increasing recovery
  if(!tia_toggle_jitter(tia(), 3))
    direction = 0;

  sensitivity = BSPF::clamp(static_cast<Int32>(sensitivity + direction),
    JITTER_MIN_SENSITIVITY, JITTER_MAX_SENSITIVITY);
  myOSystem.settings().setValue(prefix + "tv.jitter", enabled);

  if(enabled)
  {
    ostringstream val;

    tia_toggle_jitter(tia(), 1);
    tia_set_jitter_sensitivity(tia(), sensitivity);
    myOSystem.settings().setValue(prefix + "tv.jitter_sense", sensitivity);
    val << sensitivity;
    myOSystem.frameBuffer().showGaugeMessage("TV jitter sensitivity", val.str(), sensitivity,
      0, JITTER_MAX_SENSITIVITY);
  }
  else
  {
    tia_toggle_jitter(tia(), 0);
    myOSystem.frameBuffer().showTextMessage("TV scanline jitter disabled");
  }
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void Console::changeJitterRecovery(int direction) const
{
  const string prefix = myOSystem.settings().getBool("dev.settings") ? "dev." : "plr.";
  int recovery = myOSystem.settings().getInt(prefix + "tv.jitter_recovery");
  const bool enabled = direction ? recovery + direction > 0 : tia_toggle_jitter(tia(), 3);

  // if disabled, enable before first before increasing recovery
  if(!tia_toggle_jitter(tia(), 3))
    direction = 0;

  recovery = BSPF::clamp(static_cast<Int32>(recovery + direction),
    JITTER_MIN_RECOVERY, JITTER_MAX_RECOVERY);
  myOSystem.settings().setValue(prefix + "tv.jitter", enabled);

  if(enabled)
  {
    ostringstream val;

    tia_toggle_jitter(tia(), 1);
    tia_set_jitter_recovery_factor(tia(), recovery);
    myOSystem.settings().setValue(prefix + "tv.jitter_recovery", recovery);
    val << recovery;
    myOSystem.frameBuffer().showGaugeMessage("TV jitter roll", val.str(), recovery,
      0, JITTER_MAX_RECOVERY);
  }
  else
  {
    tia_toggle_jitter(tia(), 0);
    myOSystem.frameBuffer().showTextMessage("TV scanline jitter disabled");
  }
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
bool Console::check7800Mode()
{
  const Settings& settings = myOSystem.settings();

  switches()->is_7800 =
    settings.getString(settings.getBool("dev.settings") ? "dev.console" : "plr.console") == "7800";
  return switches()->is_7800;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
system_host_t Console::systemHost(const Settings& theSettings)
{
  system_host_t host{};

  host.data = const_cast<Settings*>(&theSettings);

  host.cpu_config = [] (void* data, m6502_config_t* config) {
    const Settings& settings = *static_cast<const Settings*>(data);
    const bool devSettings = settings.getBool("dev.settings");
    const string& random = settings.getString(devSettings ? "dev.cpurandom" : "plr.cpurandom");

    config->random_sp = BSPF::containsIgnoreCase(random, "S");
    config->random_a  = BSPF::containsIgnoreCase(random, "A");
    config->random_x  = BSPF::containsIgnoreCase(random, "X");
    config->random_y  = BSPF::containsIgnoreCase(random, "Y");
    config->random_ps = BSPF::containsIgnoreCase(random, "P");

    config->ghost_reads_trap = settings.getBool("dbg.ghostreadstrap");
    config->read_from_write_port_break = devSettings && settings.getBool("dev.rwportbreak");
    config->write_to_read_port_break = devSettings && settings.getBool("dev.wrportbreak");
    config->log_breaks = settings.getBool("dbg.logbreaks");
    config->log_trace = settings.getBool("dbg.logtrace");
  };

  host.ram_config = [] (void* data, bool* console7800, bool* ramRandom) {
    const Settings& settings = *static_cast<const Settings*>(data);
    const bool devSettings = settings.getBool("dev.settings");

    *console7800 = settings.getString(devSettings ? "dev.console" : "plr.console") == "7800";
    *ramRandom = settings.getBool(devSettings ? "dev.ramrandom" : "plr.ramrandom");
  };

  host.tia_config = readTIAConfig;

  return host;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void Console::stateChanged(EventHandlerState state)
{
  // only the CompuMate used to care about state changes
}
