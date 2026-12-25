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

#include "System.hxx"
#include "Settings.hxx"
#include "CartARM.hxx"
#include "m6502.h"

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
CartridgeARM::CartridgeARM(const Settings& settings, string_view md5)
  : Cartridge(settings, md5)
{
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
CartridgeARM::~CartridgeARM()
{
  thumbulator_free(myThumbEmulator);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void CartridgeARM::createThumbulator(const uInt16* rom, uInt16* ram, uInt32 romSize,
                                     uInt32 cBase, uInt32 cStart, uInt32 cStack,
                                     const Settings& settings,
                                     enum thumb_configure configureFor)
{
  const bool devSettings = settings.getBool("dev.settings");

  myThumbEmulator = thumbulator_new(rom, ram, romSize, cBase, cStart, cStack,
    devSettings ? settings.getBool("dev.thumb.trapfatal") : false,
    devSettings ? static_cast<double>(settings.getFloat("dev.thumb.cyclefactor")) : 1.0,
    configureFor,
    [] (void* self, uInt8 function, uInt32 value1, uInt32 value2) {
      return static_cast<CartridgeARM*>(self)->thumbCallback(function, value1, value2);
    }, this);

  if(!myThumbEmulator)
    throw runtime_error("out of memory");
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void CartridgeARM::runThumbulator(uInt32 cycles, bool irqDrivenAudio)
{
  if(thumbulator_run(myThumbEmulator, &cycles, irqDrivenAudio))
    updateCycles(cycles);
  else if(!mySystem->autodetectMode())
    m6502_raise_fatal(mySystem->cpu, thumbulator_message(myThumbEmulator));
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void CartridgeARM::reset()
{
  if(plus_rom_is_valid(&myCore->plus_rom))
    plus_rom_reset(&myCore->plus_rom);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void CartridgeARM::setInitialState()
{
  const bool devSettings = mySettings.getBool("dev.settings");

  if(devSettings)
  {
    myIncCycles = mySettings.getBool("dev.thumb.inccycles");
    thumbulator_set_chip_type(myThumbEmulator, mySettings.getInt("dev.thumb.chiptype"));
    thumbulator_set_mam_mode(myThumbEmulator, mySettings.getInt("dev.thumb.mammode"));
  }
  else
  {
    myIncCycles = false;
    thumbulator_set_chip_type(myThumbEmulator, THUMB_CHIP_AUTO);
  }
  enableCycleCount(devSettings);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void CartridgeARM::consoleChanged(ConsoleTiming timing)
{
  thumbulator_set_console_timing(myThumbEmulator, static_cast<unsigned>(timing));

  constexpr double NTSC  = 1193191.66666667;  // NTSC  6507 clock rate
  constexpr double PAL   = 1182298;           // PAL   6507 clock rate
  constexpr double SECAM = 1187500;           // SECAM 6507 clock rate

  switch(timing)
  {
    case ConsoleTiming::ntsc:   myClockRate = NTSC;   break;
    case ConsoleTiming::pal:    myClockRate = PAL;    break;
    case ConsoleTiming::secam:  myClockRate = SECAM;  break;
    default:  break;  // satisfy compiler
  }
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void CartridgeARM::updateCycles(int cycles)
{
  if(myIncCycles)
    mySystem->incrementCycles(cycles);
#ifdef DEBUGGER_SUPPORT
  myPrevStats = myStats;
  myStats = myThumbEmulator->stats;
  myPrevCycles = myCycles;
  myCycles = thumbulator_cycles(myThumbEmulator);
#endif
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void CartridgeARM::incCycles(bool enable)
{
  myIncCycles = enable;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void CartridgeARM::cycleFactor(double factor)
{
  thumbulator_set_cycle_factor(myThumbEmulator, factor);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
bool CartridgeARM::save(serializer_t* out) const
{
#ifdef DEBUGGER_SUPPORT
  try
  {
    serializer_put_int(out, myPrevCycles);
    serializer_put_int(out, myPrevStats.instructions);
    serializer_put_int(out, myCycles);
    serializer_put_int(out, myStats.instructions);

    if(plus_rom_is_valid(&myCore->plus_rom) && !plus_rom_save(&myCore->plus_rom, out))
      return false;
  }
  catch(...)
  {
    cerr << "ERROR: CartridgeARM::save\n";
    return false;
  }
#endif
  return true;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
bool CartridgeARM::load(serializer_t* in)
{
#ifdef DEBUGGER_SUPPORT
  try
  {
    myPrevCycles = serializer_get_int(in);
    myPrevStats.instructions = serializer_get_int(in);
    myCycles = serializer_get_int(in);
    myStats.instructions = serializer_get_int(in);

    if(plus_rom_is_valid(&myCore->plus_rom) && !plus_rom_load(&myCore->plus_rom, in))
      return false;
  }
  catch(...)
  {
    cerr << "ERROR: CartridgeARM::load\n";
    return false;
  }
#endif
  return true;
}
