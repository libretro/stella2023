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
#include "M6502.hxx"
#include "M6532.hxx"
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

  memset(&host, 0, sizeof(host));
  host.data = this;

  host.trigger = [] (void* data, unsigned port) -> bool {
    const TIA* self = static_cast<TIA*>(data);
    return port == 0
      ? self->myConsole.leftController().read(Controller::DigitalPin::Six)
      : self->myConsole.rightController().read(Controller::DigitalPin::Six);
  };
  host.analog = [] (void* data, unsigned index) -> analog_connection_t {
    const TIA* self = static_cast<TIA*>(data);
    Controller& controller = index < 2
      ? self->myConsole.leftController() : self->myConsole.rightController();
    return controller.read((index & 1)
      ? Controller::AnalogPin::Five : Controller::AnalogPin::Nine);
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
  host.halt = [] (void* data) {
    static_cast<TIA*>(data)->mySystem->m6502().requestHalt();
  };
  host.resume = [] (void* data) {
    static_cast<TIA*>(data)->mySystem->m6502().clearHaltRequest();
  };
  host.stop = [] (void* data) {
    static_cast<TIA*>(data)->mySystem->m6502().stop();
  };
#ifdef DEBUGGER_SUPPORT
  host.data_used = [] (void* data, unsigned kind) {
    System* system = static_cast<TIA*>(data)->mySystem;
    const uInt16 dataAddr = system->m6502().lastDataAddressForPoke();
    if(dataAddr)
      system->setAccessFlags(dataAddr,
          kind == TIA_DATA_GFX  ? Device::GFX  :
          kind == TIA_DATA_PGFX ? Device::PGFX :
          kind == TIA_DATA_COL  ? Device::COL  :
          kind == TIA_DATA_PCOL ? Device::PCOL :
          kind == TIA_DATA_BCOL ? Device::BCOL : Device::AUD);
  };
  host.frame_started = [] (void* data) {
    static_cast<TIA*>(data)->mySystem->m6532().resetTimReadCylces();
  };
#endif

  tia_init(&myCore, &host);
  createAccessArrays();
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
TIA::~TIA()
{
  tia_free(&myCore);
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
void TIA::reset()
{
  tia_reset(&myCore, !mySystem->autodetectMode());
  createAccessArrays();
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void TIA::install(System& system)
{
  installDelegate(system, *this);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void TIA::installDelegate(System& system, Device& device)
{
  // Remember which system I'm installed in
  mySystem = &system;

  myCore.host.cycles   = mySystem->cyclesPointer();
  myCore.host.data_bus = mySystem->dataBusPointer();
  myCore.host.rng      = mySystem->randGenerator();

  // All accesses are to the given device
  const System::PageAccess access(&device, System::PageAccessType::READWRITE);

  // Map all peek/poke to mirrors of TIA address space to this class
  // That is, all mirrors of ($00 - $3F) in the lower 4K of the 2600
  // address space are mapped here
  for(uInt16 addr = 0; addr < 0x1000; addr += System::PAGE_SIZE)
    if((addr & TIA_BIT) == 0x0000)
      mySystem->setPageAccess(addr, access);

  mySystem->m6502().setOnHaltCallback(
    [this] () {
      tia_on_halt(&myCore);
    }
  );
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void TIA::bindToControllers()
{
  myConsole.leftController().setOnAnalogPinUpdateCallback(
    [this] (Controller::AnalogPin pin) {
      tia_update_emulation(&myCore);
      tia_update_analog_readout(&myCore, pin == Controller::AnalogPin::Five ? 1 : 0);
    }
  );

  myConsole.rightController().setOnAnalogPinUpdateCallback(
    [this] (Controller::AnalogPin pin) {
      tia_update_emulation(&myCore);
      tia_update_analog_readout(&myCore, pin == Controller::AnalogPin::Five ? 3 : 2);
    }
  );

  for (uInt8 i = 0; i < 4; ++i)
    tia_update_analog_readout(&myCore, i);
}

#ifndef __LIB_RETRO__
// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void TIA::setAudioQueue(const shared_ptr<AudioQueue>& queue)
{
  tia_audio_set_queue(&myCore.audio,
    [] (void* q, Int16* fragment) { return static_cast<AudioQueue*>(q)->enqueue(fragment); },
    queue.get(), queue->enqueue(), queue->fragmentSize(), queue->isStereo());
}
#endif

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void TIA::update(DispatchResult& result, uInt64 maxCycles)
{
  mySystem->m6502().execute(maxCycles, result);

  tia_update_emulation(&myCore);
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
  const uInt32 line = tia_scanlines(&myCore);
  while (line == tia_scanlines(&myCore) && mySystem->m6502().execute(1));
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void TIA::updateScanlineByStep()
{
  // Update frame by one CPU instruction/color clock
  mySystem->m6502().execute(1);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void TIA::createAccessArrays()
{
#ifdef DEBUGGER_SUPPORT
  myAccessBase.fill(Device::NONE);
  myAccessCounter.fill(0);
  myAccessDelay.fill(TIA_DELAY);
#endif
}

#ifdef DEBUGGER_SUPPORT
Device::AccessFlags TIA::getAccessFlags(uInt16 address) const
{
  return myAccessBase[address & TIA_MASK];
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void TIA::setAccessFlags(uInt16 address, Device::AccessFlags flags)
{
  // ignore none flag
  if (flags != Device::NONE) {
    if (flags == Device::WRITE) {
      // the first two write accesses are assumed as initialization
      if (myAccessDelay[address & TIA_MASK])
        myAccessDelay[address & TIA_MASK]--;
      else
        myAccessBase[address & TIA_MASK] |= flags;
    } else
      myAccessBase[address & TIA_READ_MASK] |= flags;
  }
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void TIA::increaseAccessCounter(uInt16 address, bool isWrite)
{
  if(isWrite)
  {
    // the first two write accesses are assumed as initialization
    if(myAccessDelay[address & TIA_MASK])
      myAccessDelay[address & TIA_MASK]--;
    else
      myAccessCounter[address & TIA_MASK]++;
  }
  else
    myAccessCounter[TIA_SIZE + (address & TIA_READ_MASK)]++;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
string TIA::getAccessCounters() const
{
  ostringstream out;

  out << "TIA reads:\n";
  for(uInt16 addr = 0x00; addr < TIA_READ_SIZE; ++addr)
    out << Common::Base::HEX4 << addr << ","
    << Common::Base::toString(myAccessCounter[TIA_SIZE + addr], Common::Base::Fmt::_10_8) << ", ";
  out << "\n";
  out << "TIA writes:\n";
  for(uInt16 addr = 0x00; addr < TIA_SIZE; ++addr)
    out << Common::Base::HEX4 << addr << ","
    << Common::Base::toString(myAccessCounter[addr], Common::Base::Fmt::_10_8) << ", ";
  out << "\n";

  return out.str();
}
#endif // DEBUGGER_SUPPORT
