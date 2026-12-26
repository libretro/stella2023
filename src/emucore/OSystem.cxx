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

#include "Base.hxx"
#include "BrowserDialog.hxx"
#include "CommandMenu.hxx"
#include "Console.hxx"
#include "FileListWidget.hxx"
#include "HighScoresMenu.hxx"
#include "Launcher.hxx"
#include "MessageMenu.hxx"
#include "OptionsMenu.hxx"
#include "PlusRomsMenu.hxx"
#include "ScrollBarWidget.hxx"
#include "TimeMachine.hxx"
#ifdef DEBUGGER_SUPPORT
  #include "Debugger.hxx"
#endif

#include "app_gui.h"
#include "logger.h"
#include "rom_file.h"

#include "OSystem.hxx"

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
OSystem::OSystem(app_t* app)
  : myApp{app},
    myEventHandler{app},
    myFrameBuffer{&app->display}
{
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
OSystem::~OSystem()
{
  // BrowserDialog is a special dialog that is statically allocated
  // So we need to make sure that it is destroyed in the normal d'tor chain;
  // not at the very end of program exit, when some objects it requires
  // have already been destroyed
  BrowserDialog::hide();
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void OSystem::createDialogs()
{
  const Settings& set = settings();

  // Set quick select delay when typing characters in listwidgets
  FileListWidget::setQuickSelectDelay(set.getInt("listdelay"));
  // Set number of lines a mousewheel will scroll
  ScrollBarWidget::setWheelLines(set.getInt("mwheel"));
  // Mouse double click, and delay and rate of the controllers
  DialogContainer::setDoubleClickDelay(set.getInt("mdouble"));
  DialogContainer::setControllerDelay(set.getInt("inpDelay"));
  DialogContainer::setControllerRate(set.getInt("inpRate"));
  // Integer to string conversions (for HEX) use upper or lower-case
  Common::Base::setHexUppercase(set.getBool("dbg.uhex"));

  myOptionsMenu = make_unique<OptionsMenu>(*this);
  myCommandMenu = make_unique<CommandMenu>(*this);
  myHighScoresMenu = make_unique<HighScoresMenu>(*this);
  myMessageMenu = make_unique<MessageMenu>(*this);
  myPlusRomMenu = make_unique<PlusRomsMenu>(*this);
  myTimeMachine = make_unique<TimeMachine>(*this);
  myLauncher = make_unique<Launcher>(*this);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void OSystem::consoleOpened()
{
  myConsole = make_unique<Console>(myApp);
#ifdef DEBUGGER_SUPPORT
  myDebugger = make_unique<Debugger>(*this, *myConsole);
  myDebugger->initialize();
#endif
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void OSystem::consoleClosing()
{
  myConsole.reset();
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void OSystem::controllersChanged()
{
  if(myConsole)
    myConsole->updateControllers();
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
DialogContainer* OSystem::dialogs(event_state state) const
{
  switch(state)
  {
    case EVENT_STATE_OPTIONS_MENU:      return myOptionsMenu.get();
    case EVENT_STATE_COMMAND_MENU:      return myCommandMenu.get();
    case EVENT_STATE_HIGH_SCORES_MENU:  return myHighScoresMenu.get();
    case EVENT_STATE_MESSAGE_MENU:      return myMessageMenu.get();
    case EVENT_STATE_PLUS_ROMS_MENU:    return myPlusRomMenu.get();
    case EVENT_STATE_LAUNCHER:          return myLauncher.get();
    case EVENT_STATE_TIME_MACHINE:      return myTimeMachine.get();
  #ifdef DEBUGGER_SUPPORT
    case EVENT_STATE_DEBUGGER:          return myDebugger.get();
  #endif
    default:                            return nullptr;
  }
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
RomImage OSystem::openROM(const FSNode& rom, string& md5, size_t& size,
                          const char** error)
{
  fs_data_t data;
  const char* const reason = rom_file_open(rom.core(), &data);

  if(error)
    *error = reason;
  if(reason)
    return {};

  // To save time, only generate an MD5 if we really need one
  if(md5.empty())
  {
    char text[MD5_TEXT_SIZE];
    md5_text(data.data, data.size, text);
    md5 = text;
  }
  rom_file_load_properties(rom.core(), md5.c_str(), &myApp->known_roms);
  size = data.size;
  return RomImage(data);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
string OSystem::getROMMD5(const FSNode& rom)
{
  char text[MD5_TEXT_SIZE];
  rom_file_md5(rom.core(), text);
  return text;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
// What the C code uses of all this, see app_gui.h

namespace {
  OSystem& of(app_gui_t* gui) { return *reinterpret_cast<OSystem*>(gui); }
  DialogContainer& of(app_dialogs_t* dialogs) {
    return *reinterpret_cast<DialogContainer*>(dialogs);
  }
} // namespace

app_gui_t* app_gui_new(app_t* app)
{
  return reinterpret_cast<app_gui_t*>(new OSystem(app));
}

void app_gui_create_dialogs(app_gui_t* gui)      { of(gui).createDialogs(); }
void app_gui_free(app_gui_t* gui)                { delete &of(gui); }
void app_gui_console_opened(app_gui_t* gui)      { of(gui).consoleOpened(); }
void app_gui_console_closing(app_gui_t* gui)     { of(gui).consoleClosing(); }
void app_gui_controllers_changed(app_gui_t* gui) { of(gui).controllersChanged(); }

app_dialogs_t* app_gui_dialogs(app_gui_t* gui, event_state state)
{
  if(state == EVENT_STATE_TIME_MACHINE)
    of(gui).timeMachine().requestResize();
  return reinterpret_cast<app_dialogs_t*>(of(gui).dialogs(state));
}

display_status app_gui_open_launcher(app_gui_t* gui) { return of(gui).launcher().initializeVideo(); }
void app_gui_close_launcher(app_gui_t* gui)          { of(gui).launcher().quit(); }
const char* app_gui_selected_md5(app_gui_t* gui)
{
  return of(gui).launcher().selectedRomMD5().c_str();
}

void app_gui_ask_exit(app_gui_t*, bool loses_progress)
{
  StringList msg;

  msg.emplace_back("Do you really want to exit emulation?");
  if(loses_progress)
  {
    msg.emplace_back("");
    msg.emplace_back("You will lose all your progress.");
  }
  MessageMenu::setMessage("Exit Emulation", msg, true);
}

bool app_gui_is_confirmed(app_gui_t* gui)          { return of(gui).messageMenu().confirmed(); }
void app_gui_set_winds(app_gui_t* gui, int winds)  { of(gui).timeMachine().setEnterWinds(winds); }

void app_dialogs_show(app_dialogs_t* dialogs)      { of(dialogs).reStack(); }
void app_dialogs_close(app_dialogs_t* dialogs)     { of(dialogs).removeDialog(); }
void app_dialogs_reload(app_dialogs_t* dialogs)    { of(dialogs).handleEvent(Event::UIReload); }
bool app_dialogs_update(app_dialogs_t* dialogs)
{
  of(dialogs).tick();
  return of(dialogs).needsRedraw();
}
void app_dialogs_draw(app_dialogs_t* dialogs, bool all)  { of(dialogs).draw(all); }
void app_dialogs_render(app_dialogs_t* dialogs)          { of(dialogs).render(); }
bool app_dialogs_can_resize(app_dialogs_t* dialogs) { return of(dialogs).baseDialogIsActive(); }

void app_dialogs_time(app_dialogs_t* dialogs, uint64_t time) { of(dialogs).updateTime(time); }
void app_dialogs_text(app_dialogs_t* dialogs, char text)     { of(dialogs).handleTextEvent(text); }
void app_dialogs_key(app_dialogs_t* dialogs, int key, int mod, bool pressed, bool repeated)
{
  of(dialogs).handleKeyEvent(static_cast<StellaKey>(key), static_cast<StellaMod>(mod),
                             pressed, repeated);
}
void app_dialogs_button(app_dialogs_t* dialogs, int stick, int button, bool pressed)
{
  of(dialogs).handleJoyBtnEvent(stick, button, pressed);
}
void app_dialogs_axis(app_dialogs_t* dialogs, int stick, int axis, int dir, int button)
{
  of(dialogs).handleJoyAxisEvent(stick, static_cast<JoyAxis>(axis), static_cast<JoyDir>(dir), button);
}
void app_dialogs_hat(app_dialogs_t* dialogs, int stick, int hat, int dir, int button)
{
  of(dialogs).handleJoyHatEvent(stick, hat, static_cast<JoyHatDir>(dir), button);
}
void app_dialogs_mouse_move(app_dialogs_t* dialogs, int x, int y)
{
  of(dialogs).handleMouseMotionEvent(x, y);
}
void app_dialogs_mouse_button(app_dialogs_t* dialogs, mouse_button button, bool pressed, int x, int y)
{
  of(dialogs).handleMouseButtonEvent(static_cast<MouseButton>(button), pressed, x, y);
}

#ifdef DEBUGGER_SUPPORT
display_status app_gui_open_debugger(app_gui_t* gui) { return of(gui).debugger().initializeVideo(); }
void app_debugger_begin(app_gui_t* gui)              { of(gui).debugger().setStartState(); }
void app_debugger_end(app_gui_t* gui)                { of(gui).debugger().setQuitState(); }
bool app_debugger_can_leave(app_gui_t* gui)          { return of(gui).debugger().canExit(); }
void app_debugger_save(app_gui_t* gui)               { of(gui).debugger().quit(); }

void app_debugger_stopped(app_gui_t* gui, const dispatch_result_t* result)
{
  if(result->status == DISPATCH_DEBUGGER)
    of(gui).debugger().start(result->message, result->address, result->was_read_trap,
                             result->tooltip);
  else
    of(gui).debugger().startWithFatalError(result->message);
}

void app_debugger_break_at(app_gui_t* gui, const char* address)
{
  Debugger& dbg = of(gui).debugger();
  dbg.setBreakPoint(static_cast<uInt16>(dbg.stringToValue(address)));
}
#endif
