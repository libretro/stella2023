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

#include <chrono>

#include "ProfilingRunner.hxx"
#include "FSNode.hxx"
#include "OSystem.hxx"
#include "Cart.hxx"
#include "Console.hxx"
#include "cart_create.h"
#include "md5_text.h"
#include "Control.hxx"
#include "Event.hxx"
#include "emulation_timing.h"
#include "rng.h"

using namespace std::chrono;

namespace {
  constexpr uInt32 RUNTIME_DEFAULT = 60;

  void updateProgress(uInt32 from, uInt32 to) {
    while (from < to) {
      if (from % 10 == 0 && from > 0) cout << from << "%";
      else cout << ".";

      cout.flush();

      from++;
    }
  }
} // namespace

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
ProfilingRunner::ProfilingRunner(int argc, char* argv[])
  : profilingRuns{std::max<size_t>(argc - 2, 0)}
{
  for (int i = 2; i < argc; i++) {
    ProfilingRun& run(profilingRuns[i-2]);

    const string arg = argv[i];
    const size_t splitPoint = arg.find_first_of(':');

    run.romFile = splitPoint == string::npos ? arg : arg.substr(0, splitPoint);

    if (splitPoint == string::npos) run.runtime = RUNTIME_DEFAULT;
    else  {
      const int runtime = BSPF::stoi(arg.substr(splitPoint+1, string::npos));
      run.runtime = runtime > 0 ? runtime : RUNTIME_DEFAULT;
    }
  }

  mySettings.setValue("fastscbios", true);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
bool ProfilingRunner::run()
{
  cout << "Profiling Stella...\n";

  for (const ProfilingRun& run : profilingRuns) {
    cout << "\nrunning " << run.romFile << " for " << run.runtime
         << " seconds...\n";

    if (!runOne(run)) return false;
  }

  return true;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
// FIXME
// Warning	C6262	Function uses '301164' bytes of stack : exceeds / analyze :
//                stacksize '16384'.  Consider moving some data to heap.
bool ProfilingRunner::runOne(const ProfilingRun& run)
{
  const FSNode imageFile(run.romFile);

  if (!imageFile.isFile()) {
    cout << "ERROR: " << run.romFile << " is not a ROM image\n";
    return false;
  }

  fs_data_t data;
  if (const char* const error = fs_node_open(imageFile.core(), &data, 0)) {
    cout << "ERROR: unable to read " << run.romFile << ": " << error << '\n';
    return false;
  }
  const RomImage image(data);

  const string path = imageFile.getPath();
  cart_source_t source{};
  source.image = image.get();
  source.size = data.size;
  source.path = path.c_str();
  source.type = "";
  source.settings = mySettings.core();
  source.message = [] (void*, const char*) { };
  md5_text(data.data, data.size, source.md5);

  const Cartridge cartridge(cart_create(&source));
  if(!cartridge.core()) {
    cout << "ERROR: " << source.error << '\n';
    return false;
  }

  rng_t rng = { 0 };
  const events_t events{};
  system_host_t host{};

  host.settings = mySettings.core();

  machine_t* const machine = machine_new(&rng, &cartridge.core()->device, &host);
  if (!machine) {
    cout << "ERROR: no memory for the emulation\n";
    return false;
  }
  const unique_ptr<machine_t, void (*)(machine_t*)> owner(machine, machine_delete);
  tia_t* const tia = &machine->tia;

  controller_config_t joystick{};
  joystick.events = &events;
  joystick.system = &machine->system;
  joystick.type = CONTROLLER_JOYSTICK;
  joystick.jack = CONTROLLER_JACK_LEFT;
  const unique_ptr<controller_t, void (*)(controller_t*)>
    left(controller_new(&joystick), controller_delete);
  joystick.jack = CONTROLLER_JACK_RIGHT;
  const unique_ptr<controller_t, void (*)(controller_t*)>
    right(controller_new(&joystick), controller_delete);
  if (!left || !right) {
    cout << "ERROR: no memory for the controllers\n";
    return false;
  }
  switches_init(&machine->switches, &events, SWITCH_COLOR | SWITCH_LEFT_A | SWITCH_RIGHT_A, false);

  machine_plug(machine, left.get(), right.get());
  system_initialize(&machine->system);

  frame_manager_t frameLayoutDetector;
  frame_manager_init(&frameLayoutDetector, FRAME_MANAGER_DETECTOR);
  tia_set_frame_manager(tia, &frameLayoutDetector, false);
  system_reset(&machine->system, false);

  (cout << "detecting frame layout... ").flush();
  for(int i = 0; i < 60; ++i) machine_run(machine, nullptr, MACHINE_FRAME_CYCLES);

  const enum frame_layout frameLayout = frame_manager_detected_layout(&frameLayoutDetector, false, false);
  console_timing consoleTiming = CONSOLE_NTSC;

  switch (frameLayout) {
    case FRAME_LAYOUT_NTSC:
      cout << "NTSC";
      consoleTiming = CONSOLE_NTSC;
      break;

    case FRAME_LAYOUT_PAL:
      cout << "PAL";
      consoleTiming = CONSOLE_PAL;
      break;

    default:  // TODO: add other layouts here
      break;
  }

  (cout << '\n').flush();

  tia_set_frame_manager(tia, &machine->frame_manager, false);
  tia_set_layout(tia, frameLayout);

  system_reset(&machine->system, false);

  emulation_timing_t timing;
  emulation_timing_init(&timing);
  timing.is_50hz = frameLayout == FRAME_LAYOUT_PAL;
  timing.console = consoleTiming;
  emulation_timing_update(&timing);
  uInt64 cycles = 0;
  const uInt64 cyclesTarget = static_cast<uInt64>(run.runtime) * timing.cycles_per_second;

  dispatch_result_t dispatchResult;
  dispatch_result_init(&dispatchResult);
  dispatch_result_set_ok(&dispatchResult, 0);

  uInt32 percent = 0;
  (cout << "0%").flush();

  const time_point<high_resolution_clock> tp = high_resolution_clock::now();

  while (cycles < cyclesTarget && dispatchResult.status == DISPATCH_OK) {
    machine_run(machine, &dispatchResult, MACHINE_FRAME_CYCLES);
    cycles += dispatchResult.cycles;

    if (tia_new_frame_pending(tia)) tia_render_to_frame_buffer(tia);

    const uInt32 percentNow = static_cast<uInt32>(std::min((100 * cycles) /
      cyclesTarget, static_cast<uInt64>(100)));
    updateProgress(percent, percentNow);

    percent = percentNow;
  }

  const double realtimeUsed = duration_cast<duration<double>>(high_resolution_clock::now () - tp).count();

  if (dispatchResult.status != DISPATCH_OK) {
    cout << "\nERROR: emulation failed after " << cycles << " cycles";
    return false;
  }

  (cout << "100%" << '\n').flush();
  cout << "real time: " << realtimeUsed << " seconds\n";

  return true;
}
