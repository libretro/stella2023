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

#include "TIA.hxx"
#include "m6502.h"
#include "Control.hxx"
#ifndef __LIB_RETRO__
  #include "AudioQueue.hxx"
#endif
#include "DispatchResult.hxx"
#include "PhosphorHandler.hxx"
#include "Base.hxx"

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
TIA::TIA(ConsoleIO& console, const ConsoleTimingProvider& timingProvider,
         Settings& settings, const onPhosphorCallback callback)
  : myConsole{console},
    myTimingProvider{timingProvider},
    mySettings{settings},
    myPhosphorCallback{callback}
{
  tia_host_t host;

  host.data = this;

  host.trigger = [] (void* data, unsigned port) -> bool {
    const TIA* self = static_cast<TIA*>(data);
    controller_t* controller = (port == 0 ? self->myConsole.leftController()
        : self->myConsole.rightController()).core();
    return controller_read(controller, CONTROLLER_PIN_SIX);
  };
  host.analog = [] (void* data, unsigned index) -> analog_connection_t {
    const TIA* self = static_cast<TIA*>(data);
    return (index < 2 ? self->myConsole.leftController() : self->myConsole.rightController())
        .core()->analog[(index & 1) ? CONTROLLER_PIN_FIVE : CONTROLLER_PIN_NINE];
  };
  host.timing = [] (void* data) -> unsigned {
    return static_cast<unsigned>(static_cast<TIA*>(data)->myTimingProvider());
  };
  host.config = [] (void* data, tia_config_t* config) {
    static_cast<TIA*>(data)->readConfig(*config);
  };
  host.phosphor = [] (void* data, bool enable) {
    static_cast<TIA*>(data)->myPhosphorCallback(enable);
  };
  tia_init(this, &host);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
TIA::~TIA()
{
  tia_free(this);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void TIA::readConfig(tia_config_t& config) const
{
  const bool devSettings = mySettings.getBool("dev.settings");

  if(devSettings)
  {
    const string& type = mySettings.getString("dev.tia.type");
    const bool custom = BSPF::equalsIgnoreCase("custom", type);

    config.pl_inverted_phase_clock = custom
      ? mySettings.getBool("dev.tia.plinvphase")
      : BSPF::equalsIgnoreCase("koolaidman", type);
    config.ms_inverted_phase_clock = custom
      ? mySettings.getBool("dev.tia.msinvphase")
      : BSPF::equalsIgnoreCase("cosmicark", type);
    config.bl_inverted_phase_clock = custom
      ? mySettings.getBool("dev.tia.blinvphase") : false;
    config.pf_bits_delay = custom
      ? mySettings.getBool("dev.tia.delaypfbits")
      : BSPF::equalsIgnoreCase("pesco", type);
    config.pf_color_delay = custom
      ? mySettings.getBool("dev.tia.delaypfcolor")
      : BSPF::equalsIgnoreCase("quickstep", type);
    config.pf_score_glitch = custom
      ? mySettings.getBool("dev.tia.pfscoreglitch")
      : BSPF::equalsIgnoreCase("matchie", type);
    config.bk_color_delay = custom
      ? mySettings.getBool("dev.tia.delaybkcolor")
      : BSPF::equalsIgnoreCase("indy500", type);
    config.pl_swap_delay = custom
      ? mySettings.getBool("dev.tia.delayplswap")
      : BSPF::equalsIgnoreCase("heman", type);
    config.bl_swap_delay = custom
      ? mySettings.getBool("dev.tia.delayblswap") : false;
  }

  config.randomize = mySettings.getBool(devSettings ? "dev.tiarandom" : "plr.tiarandom");
  config.pins_driven = devSettings ? mySettings.getBool("dev.tiadriven") : false;

  config.jitter = mySettings.getBool(devSettings ? "dev.tv.jitter" : "plr.tv.jitter");
  config.jitter_sensitivity =
    mySettings.getInt(devSettings ? "dev.tv.jitter_sense" : "plr.tv.jitter_sense");
  config.jitter_recovery =
    mySettings.getInt(devSettings ? "dev.tv.jitter_recovery" : "plr.tv.jitter_recovery");
  config.color_loss = mySettings.getBool(devSettings ? "dev.colorloss" : "plr.colorloss");

  const string& colors = mySettings.getString("tia.dbgcolors");
  const size_t length = std::min(colors.size(), sizeof(config.fixed_color_letters) - 1);
  memcpy(config.fixed_color_letters, colors.data(), length);
  config.fixed_color_letters[length] = '\0';
  config.fixed_colors =
    mySettings.getBool(devSettings ? "dev.debugcolors" : "plr.debugcolors");

  const string& mode = mySettings.getString(PhosphorHandler::SETTING_MODE);
  config.auto_phosphor_auto_on = mode == PhosphorHandler::VALUE_AUTO_ON;
  config.auto_phosphor =
    config.auto_phosphor_auto_on || mode == PhosphorHandler::VALUE_AUTO;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void TIA::installDelegate(System& system, Device& device)
{
  tia_install(this, &system);
  system_install_tia(&system, device.device());
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void TIA::bindToControllers()
{
  const auto bind = [this] (const Controller& controller, void (*changed)(void*, unsigned)) {
    controller.core()->analog_data = this;
    controller.core()->analog_changed = changed;
  };

  bind(myConsole.leftController(), [] (void* data, unsigned pin) {
    TIA* self = static_cast<TIA*>(data);
    tia_update_emulation(self);
    tia_update_analog_readout(self, pin == CONTROLLER_PIN_FIVE ? 1 : 0);
  });
  bind(myConsole.rightController(), [] (void* data, unsigned pin) {
    TIA* self = static_cast<TIA*>(data);
    tia_update_emulation(self);
    tia_update_analog_readout(self, pin == CONTROLLER_PIN_FIVE ? 3 : 2);
  });

  for (uInt8 i = 0; i < 4; ++i)
    tia_update_analog_readout(this, i);
}

#ifndef __LIB_RETRO__
// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void TIA::setAudioQueue(const shared_ptr<AudioQueue>& queue)
{
  tia_audio_set_queue(&audio,
    [] (void* q, Int16* fragment) { return static_cast<AudioQueue*>(q)->enqueue(fragment); },
    queue.get(), queue->enqueue(), queue->fragmentSize(), queue->isStereo());
}
#endif

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void TIA::update(DispatchResult& result, uInt64 maxCycles)
{
  m6502_execute(system->cpu, maxCycles, &result);

  tia_update_emulation(this);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void TIA::update(uInt64 maxCycles)
{
  DispatchResult dispatchResult;

  update(dispatchResult, maxCycles);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void TIA::updateScanline()
{
  // Update frame by one scanline at a time
  const uInt32 line = tia_scanlines(this);
  while (line == tia_scanlines(this) && m6502_execute(system->cpu, 1, nullptr));
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void TIA::updateScanlineByStep()
{
  // Update frame by one CPU instruction/color clock
  m6502_execute(system->cpu, 1, nullptr);
}

#ifdef DEBUGGER_SUPPORT
// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
string TIA::getAccessCounters() const
{
  ostringstream out;

  out << "TIA reads:\n";
  for(uInt16 addr = 0x00; addr < TIA_READ_SIZE; ++addr)
    out << Common::Base::HEX4 << addr << ","
    << Common::Base::toString(access_counter[TIA_SIZE + addr], Common::Base::Fmt::_10_8) << ", ";
  out << "\n";
  out << "TIA writes:\n";
  for(uInt16 addr = 0x00; addr < TIA_SIZE; ++addr)
    out << Common::Base::HEX4 << addr << ","
    << Common::Base::toString(access_counter[addr], Common::Base::Fmt::_10_8) << ", ";
  out << "\n";

  return out.str();
}
#endif // DEBUGGER_SUPPORT
