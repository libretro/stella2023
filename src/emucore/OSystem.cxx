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

#include "bspf.hxx"
#include "logger.h"

#include "MediaFactory.hxx"

#ifdef CHEATCODE_SUPPORT
  #include "CheatManager.hxx"
#endif
#ifdef DEBUGGER_SUPPORT
  #include "Debugger.hxx"
#endif
#ifdef GUI_SUPPORT
  #include "BrowserDialog.hxx"
  #include "OptionsMenu.hxx"
  #include "CommandMenu.hxx"
  #include "HighScoresMenu.hxx"
  #include "MessageMenu.hxx"
  #include "PlusRomsMenu.hxx"
  #include "Launcher.hxx"
  #include "TimeMachine.hxx"
#endif

#include "FSNode.hxx"
#include "md5_text.h"
#include "Cart.hxx"
#include "palette.h"
#include "rom_detect.h"
#include "FrameBuffer.hxx"
#include "tia_constants.h"
#include "Settings.hxx"
#include "PropsSet.hxx"
#include "EventHandler.hxx"
#include "PNGLibrary.hxx"
#include "JPGLibrary.hxx"
#include "Console.hxx"
#include "rng.h"
#include "serial_port.h"
#ifdef GUI_SUPPORT
  #include "HighScoresManager.hxx"
#endif
#include "version.h"
#include "tia.h"
#include "dispatch_result.h"
#include "m6532.h"

#include <features/features_cpu.h>
#include "TimerManager.hxx"

#include "OSystem.hxx"


// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
OSystem::OSystem()
{
  // Get built-in features
  #ifdef SOUND_SUPPORT
    myFeatures += "Sound ";
  #endif
  #ifdef JOYSTICK_SUPPORT
    myFeatures += "Joystick ";
  #endif
  #ifdef DEBUGGER_SUPPORT
    myFeatures += "Debugger ";
  #endif
  #ifdef CHEATCODE_SUPPORT
    myFeatures += "Cheats ";
  #endif
  #ifdef IMAGE_SUPPORT
    myFeatures += "Images ";
  #endif
  #ifdef ZIP_SUPPORT
    myFeatures += "ZIP";
  #endif

  // Get build info
  ostringstream info;
  info << "Build " << STELLA_BUILD << ", using " << MediaFactory::backendName()
       << " [" << BSPF::ARCH << "]";
  myBuildInfo = info.str();

  mySettings = MediaFactory::createSettings();

  myPropSet = make_unique<PropertiesSet>();

  logger_set_parameters(LOGGER_MAX, false);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
OSystem::~OSystem()
{
  emulation_worker_free(&myWorker);
  state_manager_free(&myStates);

#ifdef GUI_SUPPORT
  // BrowserDialog is a special dialog that is statically allocated
  // So we need to make sure that it is destroyed in the normal d'tor chain;
  // not at the very end of program exit, when some objects it requires
  // have already been destroyed
  BrowserDialog::hide();
#endif

  // The files of the controllers are written with the help of what is
  // destroyed before the console
  if(myConsole)
  {
    console_close_controllers(myConsole->core());
  }
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
bool OSystem::initialize(const std::vector<settings_option_t>& options)
{
  loadConfig(options);

  ostringstream buf;
  buf << "Stella " << STELLA_VERSION << '\n'
      << "  Features: " << myFeatures << '\n'
      << "  " << myBuildInfo << "\n\n"
      << "Base directory:     '"
      << myBaseDir.getShortPath() << "'\n"
      << "State directory:    '"
      << myStateDir.getShortPath() << "'\n"
      << "NVRam directory:    '"
      << myNVRamDir.getShortPath() << "'\n"
      << "Persistence:        '"
      << describeStore() << "'\n"
      << "Cheat file:         '"
      << myCheatFile.getShortPath() << "'\n"
      << "Palette file:       '"
      << myPaletteFile.getShortPath() << "'\n";
  logger_info(buf.str().c_str());

  // NOTE: The framebuffer MUST be created before any other object!!!
  // Get relevant information about the video hardware
  // This must be done before any graphics context is created, since
  // it may be needed to initialize the size of graphical objects
  try
  {
    myFrameBuffer = make_unique<FrameBuffer>(*this);
    myFrameBuffer->initialize();
  }
  catch(const runtime_error& e)
  {
    logger_error(e.what());
    return false;
  }

  // Create the event handler for the system
  myEventHandler = make_unique<EventHandler>(*this);
  myEventHandler->initialize();

  if(!state_manager_init(&myStates, mySettings->core(), myStateDir.getPath().c_str(),
      [] (void* data, const char* text, bool isWind) {
        const OSystem& self = *static_cast<const OSystem*>(data);
        const EventHandlerState state = self.eventHandler().state();

        // The time machine shows it by itself
        if(!isWind || (state != EventHandlerState::TIMEMACHINE &&
                       state != EventHandlerState::PLAYBACK))
          self.frameBuffer().showTextMessage(text);
      }, this))
    return false;

  audio_settings_init(&myAudioSettings, mySettings->core());

  // Create the sound object; the sound subsystem isn't actually
  // opened until needed, so this is non-blocking (on those systems
  // that only have a single sound device (no hardware mixing))
  createSound();

  // Create random number generator; every console seeds it again

#ifdef CHEATCODE_SUPPORT
  myCheatManager = make_unique<CheatManager>(*this);
  myCheatManager->loadCheatDatabase();
#endif

#ifdef GUI_SUPPORT
  // Create various subsystems (menu and launcher GUI objects, etc)
  myOptionsMenu = make_unique<OptionsMenu>(*this);
  myCommandMenu = make_unique<CommandMenu>(*this);
  myHighScoresManager = make_unique<HighScoresManager>(*this);
  myHighScoresMenu = make_unique<HighScoresMenu>(*this);
  myMessageMenu = make_unique<MessageMenu>(*this);
  myPlusRomMenu = make_unique<PlusRomsMenu>(*this);
  myTimeMachine = make_unique<TimeMachine>(*this);
  myLauncher = make_unique<Launcher>(*this);

#endif

#ifdef IMAGE_SUPPORT
  // Create PNG handler
  myPNGLib = make_unique<PNGLibrary>(*this);
  // Create JPG handler
  myJPGLib = make_unique<JPGLibrary>(*this);
#endif

  // Detect serial port for AtariVox-USB
  // If a previously set port is defined, use it;
  // otherwise use the first one found (if any)
  const string_view avoxport = mySettings->getString("avoxport");
  if(avoxport.empty())
  {
    char ports[SERIAL_PORT_MAX_NAMES][SERIAL_PORT_NAME_SIZE];

    if(serial_port_list(ports) > 0)
      mySettings->setValue("avoxport", ports[0]);
  }

  return true;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void OSystem::loadConfig(const std::vector<settings_option_t>& options)
{
  // Get base directory and config file from derived class
  // It will decide whether it can override its default location
  string baseDir, homeDir;
  getBaseDirectories(baseDir, homeDir,
                     ourOverrideBaseDirWithApp, ourOverrideBaseDir);

  // Get fully-qualified pathnames, and make directories when needed
  myBaseDir = FSNode(baseDir);
  if(!myBaseDir.isDirectory())
    myBaseDir.makeDir();

  myHomeDir = FSNode(homeDir);
  if(!myHomeDir.isDirectory())
    myHomeDir.makeDir();

  myStore.reset(openStore(myBaseDir));
  myPropSet->setStore(store());
  settings_load(mySettings->core(), store(), options.data(), options.size());

  // userDir is NOT affected by '-baseDir'and '-basedirinapp' params
  string userDir{mySettings->getString("userdir")};
  if(userDir.empty())
    userDir = homeDir;
  myUserDir = FSNode(userDir);
  if(!myUserDir.isDirectory())
    myUserDir.makeDir();

  logger_set_parameters(mySettings->getInt("loglevel"),
                                      mySettings->getBool("logtoconsole"));
  logger_debug("Loading config options ...");

  // Get updated paths for all configuration files
  setConfigPaths();
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void OSystem::saveConfig()
{
  // Ask all subsystems to save their settings
  if(myFrameBuffer && mySettings)
    display_save(myFrameBuffer->core());

  if(mySettings)
  {
    logger_debug("Saving config options ...");
    settings_save(mySettings->core());
  }
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void OSystem::setConfigPaths()
{
  // Make sure all required directories actually exist
  const auto buildDirIfRequired = [](FSNode& path,
                                     const FSNode& initialPath,
                                     string_view pathToAppend = EmptyString)
  {
    path = initialPath;
    if(pathToAppend != EmptyString)
      path /= pathToAppend;
    if(!path.isDirectory())
      path.makeDir();
  };

  buildDirIfRequired(myStateDir, myBaseDir, "state");
  buildDirIfRequired(myNVRamDir, myBaseDir, "nvram");
#ifdef DEBUGGER_SUPPORT
  buildDirIfRequired(myCfgDir, myBaseDir, "cfg");
#endif

  myCheatFile = myBaseDir;  myCheatFile /= "stella.cht";
  myPaletteFile = myBaseDir;  myPaletteFile /= "stella.pal";

#if 0
  // Debug code
  auto dbgPath = [](string_view desc, const FSNode& location)
  {
    cerr << desc << ": " << location << '\n';
  };
  dbgPath("base dir  ", myBaseDir);
  dbgPath("state dir ", myStateDir);
  dbgPath("nvram dir ", myNVRamDir);
  dbgPath("cfg dir   ", myCfgDir);
  dbgPath("ssave dir ", mySnapshotSaveDir);
  dbgPath("sload dir ", mySnapshotLoadDir);
  dbgPath("bezel dir ", myBezelDir);
  dbgPath("cheat file", myCheatFile);
  dbgPath("pal file  ", myPaletteFile);
#endif
}

#ifdef IMAGE_SUPPORT
// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
const FSNode& OSystem::snapshotSaveDir()
{
  const string_view ssSaveDir = mySettings->getString("snapsavedir");
  if(ssSaveDir == EmptyString)
    mySnapshotSaveDir = userDir();
  else
    mySnapshotSaveDir = FSNode(ssSaveDir);
  if(!mySnapshotSaveDir.isDirectory())
    mySnapshotSaveDir.makeDir();

  return mySnapshotSaveDir;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
const FSNode& OSystem::snapshotLoadDir()
{
  const string_view ssLoadDir = mySettings->getString("snaploaddir");
  if(ssLoadDir == EmptyString)
    mySnapshotLoadDir = userDir();
  else
    mySnapshotLoadDir = FSNode(ssLoadDir);
  if(!mySnapshotLoadDir.isDirectory())
    mySnapshotLoadDir.makeDir();

  return mySnapshotLoadDir;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
const FSNode& OSystem::bezelDir()
{
  const string_view bezelDir = mySettings->getString("bezel.dir");
  if(bezelDir == EmptyString)
    myBezelDir = userDir();
  else
    myBezelDir = FSNode(bezelDir);
  if(!myBezelDir.isDirectory())
    myBezelDir.makeDir();

  return myBezelDir;
}
#endif

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void OSystem::setUserDir(string_view path)
{
  mySettings->setValue("userdir", path);

  myUserDir = FSNode(path);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
bool OSystem::checkUserPalette(bool outputError) const
{
  try
  {
    ByteBuffer palette;
    const size_t size = paletteFile().read(palette);

    // Make sure the contains enough data for the NTSC, PAL and SECAM palettes
    // This means 128 colours each for NTSC and PAL, at 3 bytes per pixel
    // and 8 colours for SECAM at 3 bytes per pixel
    if(size != PALETTE_FILE_SIZE)
    {
      if(outputError)
        cerr << "ERROR: invalid palette file " << paletteFile() << '\n';

      return false;
    }
  }
  catch(...)
  {
    return false;
  }
  return true;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
FBInitStatus OSystem::createFrameBuffer()
{
  // Re-initialize the framebuffer to current settings
  FBInitStatus fbstatus = FBInitStatus::FailComplete;
  switch(myEventHandler->state())
  {
    case EventHandlerState::EMULATION:
    case EventHandlerState::PAUSE:
  #ifdef GUI_SUPPORT
    case EventHandlerState::OPTIONSMENU:
    case EventHandlerState::CMDMENU:
    case EventHandlerState::TIMEMACHINE:
  #endif
    case EventHandlerState::PLAYBACK:
      if((fbstatus = myConsole->initializeVideo()) != FBInitStatus::Success)
        return fbstatus;
      break;

  #ifdef GUI_SUPPORT
    case EventHandlerState::LAUNCHER:
      if((fbstatus = myLauncher->initializeVideo()) != FBInitStatus::Success)
        return fbstatus;
      break;
  #endif

  #ifdef DEBUGGER_SUPPORT
    case EventHandlerState::DEBUGGER:
      if((fbstatus = myDebugger->initializeVideo()) != FBInitStatus::Success)
        return fbstatus;
      break;
  #endif

    case EventHandlerState::NONE:  // Should never happen
    default:
      logger_error("ERROR: Unknown emulation state in createFrameBuffer()");
      break;
  }
  return fbstatus;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void OSystem::createSound()
{
  if(!mySound)
  {
    sound_host_t host;

    host.data = this;
    host.message = [] (void* data, const char* text) {
      static_cast<OSystem*>(data)->frameBuffer().showTextMessage(text);
    };
    host.gauge = [] (void* data, const char* what, const char* text, int value, int min, int max) {
      static_cast<OSystem*>(data)->frameBuffer().showGaugeMessage(what, text,
          static_cast<float>(value), static_cast<float>(min), static_cast<float>(max));
    };
    host.enabled = [] (void* data) {
      if(console_t* const console = static_cast<OSystem*>(data)->consoleCore())
        console_open_audio(console);
    };
    mySound.reset(sound_new(&myAudioSettings, &host));
    if(!mySound)
      throw std::bad_alloc();
  }
#ifndef SOUND_SUPPORT
  audio_settings_set(&myAudioSettings, SETTING_AUDIO_ENABLED, false);
#endif
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
string OSystem::createConsole(const FSNode& rom, string_view md5sum, bool newrom)
{
  bool showmessage = false;

  // If same ROM has been given, we reload the current one (assuming one exists)
  if(!newrom && rom == myRomFile)
  {
    showmessage = true;  // we show a message if a ROM is being reloaded
  }
  else
  {
    myRomFile = rom;
    myRomMD5  = md5sum;

    // Each time a new console is loaded, we simulate a cart removal
    // Some carts need knowledge of this, as they behave differently
    // based on how many power-cycles they've been through since plugged in
    mySettings->setValue("romloadcount", -1); // we move to the next game initially
  }

  // Create an instance of the 2600 game console
  ostringstream buf;

  event_handler_send_startup(myEventHandler->core());

  try
  {
    closeConsole();
    myConsole = openConsole(myRomFile, myRomMD5);
  }
  catch(const runtime_error& e)
  {
    buf << "ERROR: " << e.what();
    logger_error(buf.str().c_str());
    return buf.str();
  }

  if(myConsole)
  {
  #ifdef DEBUGGER_SUPPORT
    myDebugger = make_unique<Debugger>(*this, *myConsole);
    myDebugger->initialize();
  #endif
  #ifdef CHEATCODE_SUPPORT
    myCheatManager->loadCheats(myRomMD5);
  #endif
    myEventHandler->reset(EventHandlerState::EMULATION);
    event_handler_use_mouse(myEventHandler->core(), settings_get(mySettings->core(), "usemouse"));
    if(createFrameBuffer() != FBInitStatus::Success)  // Takes care of initializeVideo()
    {
      logger_error("ERROR: Couldn't create framebuffer for console");
      myEventHandler->reset(EventHandlerState::LAUNCHER);
      return "ERROR: Couldn't create framebuffer for console";
    }
    console_open_audio(myConsole->core());

    const string saveOnExit{settings().getString("saveonexit")};
    const bool devSettings = settings().getBool("dev.settings");
    const bool activeTM = settings().getBool(
      devSettings ? "dev.timemachine" : "plr.timemachine");

    if (saveOnExit == "all" && activeTM)
      myEventHandler->handleEvent(Event::LoadAllStates);

    if(showmessage)
    {
      const cartridge_t* const cart = myConsole->cartridge().core();
      if(!cart->game[0])
        myFrameBuffer->showTextMessage("New console created");
      else
        myFrameBuffer->showTextMessage(string{"Multicart "} +
          bankswitch_list[cart->image_type].name + ", loading ROM" + cart->game);
    }
    buf << "Game console created:\n"
        << "  ROM file: " << myRomFile.getShortPath() << '\n';
    const FSNode propsFile(myRomFile.getPathWithExt(".pro"));
    if(propsFile.exists())
      buf << "  PRO file: " << propsFile.getShortPath() << '\n';
    buf << '\n' << getROMInfo(*myConsole);
    logger_info(buf.str().c_str());

    display_update_cursor(myFrameBuffer->core());

    event_handler_send_startup(myEventHandler->core());
    m6532_update(myConsole->riot());

  #ifdef DEBUGGER_SUPPORT
    if(mySettings->getBool("debug"))
      myEventHandler->enterDebugMode();
  #endif

    if(!showmessage)
    {
      if(settings().getBool(devSettings ? "dev.detectedinfo" : "plr.detectedinfo"))
      {
        ostringstream msg;

        msg << myConsole->leftController().name() << "/" << myConsole->rightController().name()
          << " - " << bankswitch_list[myConsole->cartridge().core()->image_type].name
          << (myConsole->cartridge().isPlusROM() ? " PlusROM " : "")
          << " - " << display_format_name(myConsole->core()->format);
        myFrameBuffer->showTextMessage(msg.str());
      }
      else if(!myLauncherUsed)
      {
        ostringstream msg;

        msg << "Stella " << STELLA_VERSION;
        myFrameBuffer->showTextMessage(msg.str());
      }
    }

    // Check for first PlusROM start
    if(myConsole->cartridge().isPlusROM())
    {
      if(settings().getString("plusroms.fixedid") == EmptyString)
      {
        // Make sure there always is an id
        constexpr int ID_LEN = 32;
        constexpr string_view HEX_DIGITS{ "0123456789ABCDEF" };
        char id_chr[ID_LEN] = { 0 };
        rng_t rnd = { static_cast<uInt32>(TimerManager::getTicks()) };

        for(char& c : id_chr)
          c = HEX_DIGITS[rng_next(&rnd) % 16];

        settings().setValue("plusroms.fixedid", string(id_chr, ID_LEN));

        myEventHandler->changeStateByEvent(Event::PlusRomsSetupMode);
      }

      string id{settings().getString("plusroms.id")};

      if(id == EmptyString)
        id = settings().getString("plusroms.fixedid");

      logger_info(("PlusROM Nick: " + string{settings().getString("plusroms.nick")} + ", ID: " + id).c_str());
    }
  }

  return EmptyString;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
bool OSystem::reloadConsole(bool nextrom)
{
  mySettings->setValue("romloadprev", !nextrom);

  return createConsole(myRomFile, myRomMD5, false) == EmptyString;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
console_t* OSystem::consoleCore() const
{
  return myConsole ? myConsole->core() : nullptr;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
bool OSystem::hasConsole() const
{
  return myConsole != nullptr &&
         myEventHandler->state() != EventHandlerState::LAUNCHER;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
bool OSystem::createLauncher(string_view startdir)
{
  closeConsole();

  if(mySound)
    sound_pause(mySound.get(), true);

  mySettings->setValue("tmpromdir", startdir);
  bool status = false;

#ifdef GUI_SUPPORT
  myEventHandler->reset(EventHandlerState::LAUNCHER);
  if(createFrameBuffer() == FBInitStatus::Success)
  {
    myLauncher->reStack();
    display_update_cursor(myFrameBuffer->core());

    status = true;
  }
  else
    logger_error("ERROR: Couldn't create launcher");
#endif

  myLauncherUsed = myLauncherUsed || status;
  myLauncherLostFocus = !status;
  return status;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
bool OSystem::launcherLostFocus()
{
  if(myLauncherLostFocus)
    return true;

  myLauncherLostFocus = true;
  return false;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
string OSystem::getROMInfo(const FSNode& romfile)
{
  unique_ptr<Console> console;
  try
  {
    string md5;
    console = openConsole(romfile, md5);
  }
  catch(const runtime_error& e)
  {
    ostringstream buf;
    buf << "ERROR: Couldn't get ROM info (" << e.what() << ")";
    return buf.str();
  }

  return getROMInfo(*console);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void OSystem::toggleTimeMachine()
{
  state_manager_toggle_recording(&myStates, consoleCore());
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void OSystem::resetFps()
{
  fps_meter_reset(&myFpsMeter, 0);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
unique_ptr<Console> OSystem::openConsole(const FSNode& romfile, string& md5)
{
  unique_ptr<Console> console;

  // Open the cartridge image and read it in
  ByteBuffer image;
  size_t size = 0;
  if((image = openROM(romfile, md5, size)) != nullptr)
  {
    // Get a valid set of properties, including any entered on the commandline
    // For initial creation of the Cart, we're only concerned with the BS type
    Properties props;

    // Now create the cartridge
    const string path = romfile.getPath();
    cart_source_t source{};
    source.image = image.get();
    source.size = size;
    source.path = path.c_str();
    source.settings = mySettings->core();
    source.message = [] (void* data, const char* text) {
      const OSystem& osystem = *static_cast<OSystem*>(data);

      if(settings_mode_get_bool(osystem.settings().core(), "extaccess"))
        osystem.frameBuffer().showTextMessage(text);
    };
    source.data = this;
    std::copy_n(md5.c_str(), std::min(md5.size() + 1, sizeof(source.md5) - 1), source.md5);

    cartridge_t* const cart = console_open_cart(&source, romfile.getNameWithExt("").c_str(),
                                                myPropSet->core(), props.core());
    if(!cart)
      throw runtime_error(source.error);

    // Finally, create the console with the correct properties
    console = make_unique<Console>(*this, cart, props, romfile.getName());
  }

  return console;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void OSystem::closeConsole()
{
  if(myConsole)
  {
  #ifdef CHEATCODE_SUPPORT
    // If a previous console existed, save cheats before creating a new one
    myCheatManager->saveCheats(myConsole->properties().get(PROP_CART_MD5));
  #endif
    myConsole.reset();
  }
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
ByteBuffer OSystem::openROM(const FSNode& rom, string& md5, size_t& size)
{
  // This method has a documented side-effect:
  // It not only loads a ROM and creates an array with its contents,
  // but also adds a properties entry if the one for the ROM doesn't
  // contain a valid name

  ByteBuffer image = openROM(rom, size, true);  // handle error message here
  if(image)
  {
    // If we get to this point, we know we have a valid file to open
    // Now we make sure that the file has a valid properties entry
    // To save time, only generate an MD5 if we really need one
    if(md5.empty())
    {
      char text[MD5_TEXT_SIZE];
      md5_text(image.get(), size, text);
      md5 = text;
    }

    // Make sure to load a per-ROM properties entry, if one exists
    myPropSet->loadPerROM(rom, md5);
  }

  return image;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
string OSystem::getROMMD5(const FSNode& rom)
{
  size_t size = 0;
  const ByteBuffer image = openROM(rom, size, false);  // ignore error message

  if(!image)
    return EmptyString;

  char text[MD5_TEXT_SIZE];
  md5_text(image.get(), size, text);
  return text;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
ByteBuffer OSystem::openROM(const FSNode& rom, size_t& size,
                            bool showErrorMessage)
{
  // First check if this is a valid ROM filename
  const bool isValidROM = rom.isFile() && bankswitch_rom_extension(rom.getPath().c_str());
  if(!isValidROM && showErrorMessage)
    throw runtime_error("Unrecognized ROM file type");

  // Next check for a proper file size
  // Streaming ROMs read only a portion of the file
  // Otherwise the size to read is 0 (meaning read the entire file)
  const size_t sizeToRead = rom_detect_streamed(rom.getPath().c_str());
  const bool isStreaming = sizeToRead > 0;

  // Make sure we only read up to the maximum supported cart size
  const bool isValidSize = isValidROM && (isStreaming ||
                           rom.getSize() <= Cartridge::maxSize());
  if(!isValidSize)
  {
    if(showErrorMessage)
      throw runtime_error("ROM file too large");
    else
      return nullptr;
  }

  // Now we can try to open the file
  ByteBuffer image;
  try
  {
    if((size = rom.read(image, sizeToRead)) == 0)
      return nullptr;
  }
  catch(const runtime_error&)
  {
    if(showErrorMessage)  // If caller wants error messages, pass it back
      throw;
  }

  return image;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
string OSystem::getROMInfo(const Console& console)
{
  const Properties& props = console.properties();
  const bool swappedPorts = props.get(PROP_CONSOLE_SWAP_PORTS) == "YES";
  ostringstream buf;

  buf << "  Cart Name:       " << props.get(PROP_CART_NAME) << '\n'
      << "  Cart MD5:        " << props.get(PROP_CART_MD5) << '\n'
      << "  Controller 0:    " << console.leftController().about(swappedPorts) << '\n'
      << "  Controller 1:    " << console.rightController().about(swappedPorts) << '\n'
      << "  Display Format:  " << console_format_text(console.core()) << '\n'
      << "  Bankswitch Type: " << console.cartridge().core()->about << '\n';

  return buf.str();
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
float OSystem::frameRate() const
{
  return myConsole ? console_frame_rate(myConsole->core()) : 0;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
double OSystem::dispatchEmulation()
{
  if (!myConsole) return 0.;

  tia_t* tia = myConsole->tia();
  const emulation_timing_t& timing = myConsole->core()->timing;
  const dispatch_result_t& dispatchResult = myWorker.result;

  // Check whether we have a frame pending for rendering...
  const bool framePending = tia_new_frame_pending(tia);
  // ... and copy it to the frame buffer. It is important to do this before
  // the worker is started to avoid racing.
  if (framePending) {
    fps_meter_add(&myFpsMeter, tia_frames_since_last_render(tia), cpu_features_get_time_usec());
    tia_render_to_frame_buffer(tia);
  }

  // Start emulation on a dedicated thread. It will do its own scheduling to
  // sync 6507 and real time and will run until we stop the worker.
  emulation_worker_start(&myWorker, &timing, myConsole->machine());

  // Render the frame. This may block, but emulation will continue to run on
  // the worker, so the audio pipeline is kept fed :)
  if (framePending) display_show_frame(myFrameBuffer->core(), myFpsMeter.fps);

  // Stop the worker and wait until it has finished
  const uInt64 totalCycles = emulation_worker_stop(&myWorker);

  // Handle the dispatch result
  switch (dispatchResult.status) {
    case DISPATCH_OK:
      break;

    case DISPATCH_DEBUGGER:
      #ifdef DEBUGGER_SUPPORT
       myDebugger->start(
          dispatchResult.message,
          dispatchResult.address,
          dispatchResult.was_read_trap,
          dispatchResult.tooltip
        );
      #endif

      break;

    case DISPATCH_FATAL:
      #ifdef DEBUGGER_SUPPORT
        myDebugger->startWithFatalError(dispatchResult.message);
      #else
        cerr << dispatchResult.message << '\n';
      #endif
        break;

    default:
      throw runtime_error("invalid emulation dispatch result");
  }

  // Handle frying
  if (dispatchResult.status == DISPATCH_OK &&
      myEventHandler->frying())
    console_fry(myConsole->core());

  // Return the 6507 time used in seconds
  return static_cast<double>(totalCycles) /
      static_cast<double>(timing.cycles_per_second);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void OSystem::mainLoop()
{
  // 6507 time in microseconds
  double virtualTime = static_cast<double>(cpu_features_get_time_usec());
  // Nobody signals this one, it is there to park on until a frame is due
  retro_eventcount_t frameDue;

  if(!retro_eventcount_init_lock_free(&frameDue) || !emulation_worker_init(&myWorker))
    throw runtime_error("failed to initialize main loop");

  fps_meter_reset(&myFpsMeter, TIA_INITIAL_GARBAGE_FRAMES);

  for(;;)
  {
    const bool wasEmulation = myEventHandler->state() == EventHandlerState::EMULATION;

    myEventHandler->poll(TimerManager::getTicks());
    if(myQuitLoop) break;  // Exit if the user wants to quit

    if (!wasEmulation && myEventHandler->state() == EventHandlerState::EMULATION) {
      fps_meter_reset(&myFpsMeter, 0);
      virtualTime = static_cast<double>(cpu_features_get_time_usec());
    }

    double timesliceSeconds;  // NOLINT

    if (myEventHandler->state() == EventHandlerState::EMULATION)
      // Dispatch emulation and render frame (if applicable)
      timesliceSeconds = dispatchEmulation();
    else if(myEventHandler->state() == EventHandlerState::PLAYBACK)
    {
      // Playback at emulation speed
      timesliceSeconds = static_cast<double>(tia_scanlines_last_frame(myConsole->tia()) * 76) /
        static_cast<double>(myConsole->core()->timing.cycles_per_second);
      myFrameBuffer->update();
    }
    else
    {
      // Render the GUI with 60 Hz in all other modes
      timesliceSeconds = 1. / 60.;
      myFrameBuffer->update();
    }

    virtualTime += timesliceSeconds * 1e6;
    const auto now = static_cast<double>(cpu_features_get_time_usec());

    // We allow 6507 time to lag behind by one frame max
    const double maxLag = myConsole
      ? (
        static_cast<double>(myConsole->core()->timing.cycles_per_frame) * 1e6 /
        static_cast<double>(myConsole->core()->timing.cycles_per_second)
      )
      : 0;

    if (now - virtualTime > maxLag)
      // If 6507 time is lagging behind more than one frame we reset it to real time
      virtualTime = now;
    else if (virtualTime > now) {
      // Wait until we have caught up with 6507 time
      const int key = retro_eventcount_prepare_wait(&frameDue);
      retro_eventcount_commit_wait_deadline(&frameDue, key,
          static_cast<int64_t>(virtualTime - now));
    }
  }

  // Cleanup time
  emulation_worker_free(&myWorker);
  retro_eventcount_free(&frameDue);
#ifdef CHEATCODE_SUPPORT
  if(myConsole)
    myCheatManager->saveCheats(myConsole->properties().get(PROP_CART_MD5));

  myCheatManager->saveCheatDatabase();
#endif
}


// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
string OSystem::ourOverrideBaseDir;
bool OSystem::ourOverrideBaseDirWithApp = false;
