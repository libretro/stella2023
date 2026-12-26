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

#include "EventHandler.hxx"
#include "FrameBuffer.hxx"
#include "OSystem.hxx"
#include "RewindManager.hxx"
#include "Settings.hxx"
#include "Sound.hxx"
#include "StateManager.hxx"
#include "TIASurface.hxx"
#ifndef __LIB_RETRO__
  #include "TimerManager.hxx"
#endif
#include "Version.hxx"

#include "Console.hxx"

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
Console::Console(OSystem& osystem, cartridge_t* cart, const Properties& props,
                 string_view romName)
  : myOSystem{osystem},
    myProperties{props},
    myCart{make_unique<Cartridge>(cart)},
    myRomName{romName}
{
  // Nothing is seen or heard while the format of the picture is detected
  myOSystem.sound().stopWav();
  myOSystem.sound().pause(true);
  myOSystem.frameBuffer().clear();

  console_config_t config{};

  config.host = host(*this);
  config.settings = myOSystem.settings().core();
  config.audio_settings = &myOSystem.audioSettings();
  config.properties = myProperties.core();
  config.cart = cart;
  config.events = &myOSystem.eventHandler().event();
  config.rng = myOSystem.random();
#ifdef __LIB_RETRO__
  // The same content and input always have to play out the same way
  config.seed = 0x2600;
#else
  config.seed = static_cast<uInt32>(TimerManager::getTicks());
#endif
  config.rom_name = myRomName.c_str();

  myCore = console_new(&config);
  if(!myCore)
    throw std::bad_alloc();
  updateControllers();

  myOSystem.eventHandler().allowAllDirections(
      myOSystem.settings().getBool("joyallow4"));

  // Some carts have an associated nvram file
  if(cart->ops->set_nvram_file)
    cart->ops->set_nvram_file(cart, (myOSystem.nvramDir().getPath() +
        string{myProperties.get(PROP_CART_NAME)}).c_str());
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
Console::~Console()
{
#ifndef __LIB_RETRO__
  // It must not run again before another console has opened the sound device
  myOSystem.sound().pause(true);
#endif
  console_delete(myCore);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void Console::updateControllers()
{
  myLeftControl  = make_unique<Controller>(myCore->controllers[0]);
  myRightControl = make_unique<Controller>(myCore->controllers[1]);

  // now that we know the controllers, enable the event mappings
  EventHandler& eventHandler = myOSystem.eventHandler();
  eventHandler.enableEmulationKeyMappings();
  eventHandler.enableEmulationJoyMappings();
  eventHandler.setMouseControllerMode(myOSystem.settings().getString("usemouse"));
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
FBInitStatus Console::initializeVideo()
{
  const Settings& settings = myOSystem.settings();
  const auto size = settings.getBool("tia.correct_aspect") ?
    Common::Size(TIA_VIEWABLE_WIDTH, TIA_VIEWABLE_HEIGHT) :
    Common::Size(2 * tia_width(tia()), tia_height(tia()));
  const string title = string{"Stella "} + STELLA_VERSION +
                 ": \"" + string{myProperties.get(PROP_CART_NAME)} + "\"";
  const FBInitStatus status = myOSystem.frameBuffer().createDisplay(title,
      BufferType::Emulator, size, false);

  if(status == FBInitStatus::Success)
    myOSystem.frameBuffer().showFrameStats(
        settings_mode_get_bool(settings.core(), "stats"));
  return status;
}

namespace {
  Console& self(void* data) { return *static_cast<Console*>(data); }
} // namespace

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
console_host_t Console::host(Console& console)
{
  console_host_t h{};

  h.data = &console;
  h.controllers = Controller::host(console.myOSystem);

  h.message = [] (void* data, const char* text) {
    self(data).myOSystem.frameBuffer().showTextMessage(text);
  };
  h.gauge = [] (void* data, const char* what, const char* text, int value, int min, int max) {
    self(data).myOSystem.frameBuffer().showGaugeMessage(what, text,
        static_cast<float>(value), static_cast<float>(min), static_cast<float>(max));
  };

  h.open_video = [] (void* data) { self(data).initializeVideo(); };
  h.format_changed = [] (void* data) {
    if(!self(data).myOSystem.eventHandler().inTIAMode())
      return false;
    self(data).initializeVideo();
    self(data).myOSystem.resetFps();
    return true;
  };
  h.filter_changed = [] (void* data) {
    self(data).myOSystem.frameBuffer().tiaSurface().updateSurfaceSettings();
  };
  h.set_phosphor = [] (void* data, bool enable, int blend) {
    self(data).myOSystem.frameBuffer().tiaSurface().enablePhosphor(enable, blend);
  };
  h.has_phosphor = [] (void* data) {
    return self(data).myOSystem.frameBuffer().tiaSurface().phosphorEnabled();
  };
  h.phosphor_detected = [] (void* data, bool enable) {
    self(data).myOSystem.frameBuffer().tiaSurface().enablePhosphor(enable);
  };

  h.open_audio = [] (void* data, audio_queue_t* queue, const emulation_timing_t* timing) {
    self(data).myOSystem.sound().open(queue, timing);
  };

  h.map_controller = [] (void* data, controller_type type, controller_jack jack,
                         controller_type first, controller_type second) {
    EventHandler& eventHandler = self(data).myOSystem.eventHandler();
    const Properties& properties = self(data).myProperties;

    eventHandler.defineKeyControllerMappings(type, jack, properties, first, second);
    eventHandler.defineJoyControllerMappings(type, jack, properties, first, second);
  };
  h.controllers_changed = [] (void* data) {
    // The first ones are still about to be handed over
    if(self(data).myCore)
      self(data).updateControllers();
  };

  h.mode_changed = [] (void* data) {
    OSystem& osystem = self(data).myOSystem;
    const settings_t* settings = osystem.settings().core();

    osystem.frameBuffer().showFrameStats(settings_mode_get_bool(settings, "stats"));
    osystem.state().rewindManager().setup();
    osystem.state().setRewindMode(settings_mode_get_bool(settings, "timemachine") ?
        StateManager::Mode::TimeMachine : StateManager::Mode::Off);
  };
  h.is_recording = [] (void* data) {
    return self(data).myOSystem.state().mode() != StateManager::Mode::Off;
  };

  return h;
}
