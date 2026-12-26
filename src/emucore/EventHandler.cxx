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
#include "Console.hxx"
#include "PaletteHandler.hxx"
#include "FrameBuffer.hxx"
#include "OSystem.hxx"
#include "Settings.hxx"
#include "sound.h"
#ifdef GUI_SUPPORT
#include "HighScoresManager.hxx"
#endif
#include "PNGLibrary.hxx"
#include "TIASurface.hxx"
#include "event_source_sdl.h"

#include "EventHandler.hxx"

#ifdef CHEATCODE_SUPPORT
  #include "Cheat.hxx"
  #include "CheatManager.hxx"
#endif
#ifdef DEBUGGER_SUPPORT
  #include "Debugger.hxx"
  #include "DebuggerParser.hxx"
#endif
#ifdef GUI_SUPPORT
  #include "OptionsMenu.hxx"
  #include "CommandMenu.hxx"
  #include "HighScoresMenu.hxx"
  #include "MessageMenu.hxx"
  #include "PlusRomsMenu.hxx"
  #include "DialogContainer.hxx"
  #include "Launcher.hxx"
  #include "TimeMachine.hxx"
  #include "FileListWidget.hxx"
  #include "ScrollBarWidget.hxx"
#endif


#define SELF (*static_cast<EventHandler*>(static_cast<event_handler_t*>(data)->owner))

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
EventHandler::EventHandler(OSystem& osystem)
  : myOSystem{osystem}
{
  myCore.state = EVENT_STATE_NONE;
  event_source_init();
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
EventHandler::~EventHandler()
{
  event_source_free();
  event_handler_free(&myCore);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void EventHandler::initialize()
{
  const event_host_t host = makeHost();

  event_handler_init(&myCore, &host, this, myOSystem.settings().core(), myOSystem.states(),
                     event_source_is_qwertz());

  console_load_controller_settings(myOSystem.settings().core());

#ifdef GUI_SUPPORT
  // Set quick select delay when typing characters in listwidgets
  FileListWidget::setQuickSelectDelay(myOSystem.settings().getInt("listdelay"));

  // Set number of lines a mousewheel will scroll
  ScrollBarWidget::setWheelLines(myOSystem.settings().getInt("mwheel"));

  // Mouse double click
  DialogContainer::setDoubleClickDelay(myOSystem.settings().getInt("mdouble"));

  // Input delay
  DialogContainer::setControllerDelay(myOSystem.settings().getInt("inpDelay"));

  // Input rate
  DialogContainer::setControllerRate(myOSystem.settings().getInt("inpRate"));
#endif

  // Integer to string conversions (for HEX) use upper or lower-case
  Common::Base::setHexUppercase(myOSystem.settings().getBool("dbg.uhex"));

  // Default phosphor blend
  properties_set_default_blend(
      settings_get(myOSystem.settings().core(), PhosphorHandler::SETTING_BLEND));
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void EventHandler::poll(uInt64 time)
{
  event_source_poll(&myCore);
  event_handler_update(&myCore, time);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
event_host_t EventHandler::makeHost()
{
  event_host_t h{};

  h.input.console = [] (void* data) { return SELF.myOSystem.consoleCore(); };
  h.input.message = [] (void* data, const char* text) {
    SELF.myOSystem.frameBuffer().showTextMessage(text);
  };
  h.input.gauge = [] (void* data, const char* what, const char* text, int value, int min, int max) {
    SELF.myOSystem.frameBuffer().showGaugeMessage(what, text, value, min, max);
  };
  h.input.key_name = [] (int key) {
    return StellaKeyName::forKey(static_cast<StellaKey>(key)).data();
  };

#ifdef GUI_SUPPORT
  h.input.has_dialog = [] (void* data) { return SELF.hasOverlay(); };
  h.input.dialog_key = [] (void* data, int key, int mod, bool pressed, bool repeated) {
    SELF.overlay().handleKeyEvent(static_cast<StellaKey>(key), static_cast<StellaMod>(mod),
                                  pressed, repeated);
  };
  h.input.dialog_button = [] (void* data, int stick, int button, bool pressed) {
    SELF.overlay().handleJoyBtnEvent(stick, button, pressed);
  };
  h.input.dialog_axis = [] (void* data, int stick, int axis, int dir, int button) {
    SELF.overlay().handleJoyAxisEvent(stick, static_cast<JoyAxis>(axis),
                                      static_cast<JoyDir>(dir), button);
  };
  h.input.dialog_hat = [] (void* data, int stick, int hat, int dir, int button) {
    SELF.overlay().handleJoyHatEvent(stick, hat, static_cast<JoyHatDir>(dir), button);
  };
  h.dialog_text = [] (void* data, char text) { SELF.overlay().handleTextEvent(text); };
  h.dialog_mouse_move = [] (void* data, int x, int y) {
    SELF.overlay().handleMouseMotionEvent(x, y);
  };
  h.dialog_mouse_button = [] (void* data, enum mouse_button button, bool pressed, int x, int y) {
    SELF.overlay().handleMouseButtonEvent(static_cast<MouseButton>(button), pressed, x, y);
  };
  h.dialog_update = [] (void* data, uint64_t time) { SELF.overlay().updateTime(time); };
#else
  h.input.has_dialog = [] (void*) { return false; };
#endif

  h.frame = [] (void* data, uint64_t time) {
  #ifdef CHEATCODE_SUPPORT
    for(const auto& cheat: SELF.myOSystem.cheat().perFrame())
      cheat->evaluate();
  #endif
  #ifdef IMAGE_SUPPORT
    if(SELF.myOSystem.png().continuousSnapEnabled())
      SELF.myOSystem.png().updateTime(time);
  #endif
  };
  h.state_changed = stateChanged;
  h.enter_debugger = [] (void* data) { return SELF.enterDebugMode(); };
  h.adjust = adjust;
  h.ask = ask;
  h.request = request;
  return h;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void EventHandler::stateChanged(void* data, event_state state)
{
  EventHandler& self = SELF;
  OSystem& osystem = self.myOSystem;
  DialogContainer* overlay = nullptr;

  switch(state)
  {
    case EVENT_STATE_EMULATION:
    case EVENT_STATE_PLAYBACK:
      sound_pause(osystem.sound(), false);
      break;
    case EVENT_STATE_PAUSE:
      sound_pause(osystem.sound(), true);
      break;
  #ifdef GUI_SUPPORT
    case EVENT_STATE_OPTIONS_MENU:      overlay = &osystem.optionsMenu();     break;
    case EVENT_STATE_COMMAND_MENU:      overlay = &osystem.commandMenu();     break;
    case EVENT_STATE_HIGH_SCORES_MENU:  overlay = &osystem.highscoresMenu();  break;
    case EVENT_STATE_MESSAGE_MENU:      overlay = &osystem.messageMenu();     break;
    case EVENT_STATE_PLUS_ROMS_MENU:    overlay = &osystem.plusRomsMenu();    break;
    case EVENT_STATE_LAUNCHER:          overlay = &osystem.launcher();        break;
    case EVENT_STATE_TIME_MACHINE:
      osystem.timeMachine().requestResize();
      overlay = &osystem.timeMachine();
      break;
  #endif
  #ifdef DEBUGGER_SUPPORT
    case EVENT_STATE_DEBUGGER:          overlay = &osystem.debugger();        break;
  #endif
    default:
      break;
  }

  // In the emulation, the keyboard is just one large joystick
  self.myOverlay = overlay;
  if(state != EVENT_STATE_NONE)
    event_source_enable_text(overlay != nullptr);

  osystem.stateChanged(static_cast<EventHandlerState>(state));
  osystem.frameBuffer().stateChanged(static_cast<EventHandlerState>(state));
  osystem.frameBuffer().setCursorState();
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void EventHandler::adjust(void* data, enum adjustment what, int direction)
{
  FrameBuffer& frameBuffer = SELF.myOSystem.frameBuffer();
  TIASurface& surface = frameBuffer.tiaSurface();
  PaletteHandler& palette = surface.paletteHandler();
  const auto filter = [&](NTSCFilter::Adjustables which) {
    surface.changeNTSCAdjustable(static_cast<int>(which), direction);
  };

  switch(what)
  {
    case ADJUST_VOLUME:         sound_change_volume(SELF.myOSystem.sound(), direction);  break;
    case ADJUST_MUTE:           sound_toggle_mute(SELF.myOSystem.sound());             break;

    case ADJUST_ZOOM:
    case ADJUST_FS_ASPECT:      frameBuffer.switchVideoMode(direction);  break;
    case ADJUST_FULLSCREEN:     frameBuffer.toggleFullscreen(direction); break;
  #ifdef ADAPTABLE_REFRESH_SUPPORT
    case ADJUST_ADAPT_REFRESH:  frameBuffer.toggleAdaptRefresh(direction);  break;
  #endif
    case ADJUST_OVERSCAN:       frameBuffer.changeOverscan(direction);   break;
    case ADJUST_BEZEL:          frameBuffer.toggleBezel(direction);      break;
    case ADJUST_GRAB_MOUSE:     frameBuffer.toggleGrabMouse(direction);  break;
    case ADJUST_STATS:          frameBuffer.toggleFrameStats(direction); break;

    case ADJUST_PALETTE:              palette.cyclePalette(direction);  break;
    case ADJUST_PALETTE_PHASE:        palette.changeAdjustable(PaletteHandler::PHASE_SHIFT, direction); break;
    case ADJUST_PALETTE_RED_SCALE:    palette.changeAdjustable(PaletteHandler::RED_SCALE, direction);   break;
    case ADJUST_PALETTE_RED_SHIFT:    palette.changeAdjustable(PaletteHandler::RED_SHIFT, direction);   break;
    case ADJUST_PALETTE_GREEN_SCALE:  palette.changeAdjustable(PaletteHandler::GREEN_SCALE, direction); break;
    case ADJUST_PALETTE_GREEN_SHIFT:  palette.changeAdjustable(PaletteHandler::GREEN_SHIFT, direction); break;
    case ADJUST_PALETTE_BLUE_SCALE:   palette.changeAdjustable(PaletteHandler::BLUE_SCALE, direction);  break;
    case ADJUST_PALETTE_BLUE_SHIFT:   palette.changeAdjustable(PaletteHandler::BLUE_SHIFT, direction);  break;
    case ADJUST_PALETTE_HUE:          palette.changeAdjustable(PaletteHandler::HUE, direction);         break;
    case ADJUST_PALETTE_SATURATION:   palette.changeAdjustable(PaletteHandler::SATURATION, direction);  break;
    case ADJUST_PALETTE_CONTRAST:     palette.changeAdjustable(PaletteHandler::CONTRAST, direction);    break;
    case ADJUST_PALETTE_BRIGHTNESS:   palette.changeAdjustable(PaletteHandler::BRIGHTNESS, direction);  break;
    case ADJUST_PALETTE_GAMMA:        palette.changeAdjustable(PaletteHandler::GAMMA, direction);       break;
    case ADJUST_PALETTE_ATTRIBUTE:         palette.changeCurrentAdjustable(direction);  break;
    case ADJUST_PALETTE_ATTRIBUTE_SELECT:  palette.cycleAdjustable(direction);          break;

    case ADJUST_NTSC_PRESET:      surface.changeNTSC(direction);  break;
    case ADJUST_NTSC_SELECT:      surface.setNTSC(static_cast<NTSCFilter::Preset>(direction));  break;
    case ADJUST_NTSC_SHARPNESS:   filter(NTSCFilter::Adjustables::SHARPNESS);   break;
    case ADJUST_NTSC_RESOLUTION:  filter(NTSCFilter::Adjustables::RESOLUTION);  break;
    case ADJUST_NTSC_ARTIFACTS:   filter(NTSCFilter::Adjustables::ARTIFACTS);   break;
    case ADJUST_NTSC_FRINGING:    filter(NTSCFilter::Adjustables::FRINGING);    break;
    case ADJUST_NTSC_BLEEDING:    filter(NTSCFilter::Adjustables::BLEEDING);    break;
    case ADJUST_NTSC_ATTRIBUTE:         surface.changeCurrentNTSCAdjustable(direction);  break;
    case ADJUST_NTSC_ATTRIBUTE_SELECT:  surface.setNTSCAdjustable(direction);            break;

    case ADJUST_SCANLINES:      surface.changeScanlineIntensity(direction);  break;
    case ADJUST_SCANLINE_MASK:  surface.cycleScanlineMask(direction);        break;
    default:
      break;
  }
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
bool EventHandler::ask(void* data, event_question question)
{
  OSystem& osystem = SELF.myOSystem;

  switch(question)
  {
    case ASK_IS_FULLSCREEN:       return osystem.frameBuffer().fullScreen();
    case ASK_CAN_GRAB_MOUSE:      return osystem.frameBuffer().grabMouseAllowed();
    case ASK_IS_MESSAGE_SHOWN:    return osystem.frameBuffer().messageShown();
    case ASK_HAS_LAUNCHER:        return osystem.launcherUsed();
    case ASK_HAS_LOST_FOCUS:      return osystem.launcherLostFocus();
  #ifdef GUI_SUPPORT
    case ASK_HAS_HIGH_SCORES:     return osystem.highScores().enabled();
    case ASK_IS_CONFIRMED:        return osystem.messageMenu().confirmed();
  #endif
  #ifdef DEBUGGER_SUPPORT
    case ASK_CAN_LEAVE_DEBUGGER:  return osystem.debugger().canExit();
  #endif
    default:                      return false;
  }
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void EventHandler::request(void* data, event_request request, int value)
{
  EventHandler& self = SELF;
  OSystem& osystem = self.myOSystem;
  FrameBuffer& frameBuffer = osystem.frameBuffer();

  switch(request)
  {
    case REQUEST_PAUSE_SOUND:     sound_pause(osystem.sound(), value);  break;
    case REQUEST_UPDATE_PICTURE:  frameBuffer.update(FrameBuffer::UpdateMode::RERENDER);  break;
    case REQUEST_UPDATE_CURSOR:   frameBuffer.setCursorState();  break;
    case REQUEST_UPDATE_PALETTE:
      frameBuffer.setUIPalette();
      frameBuffer.update(FrameBuffer::UpdateMode::REDRAW);
      break;
    case REQUEST_SNAPSHOT:        frameBuffer.tiaSurface().saveSnapShot();  break;
    case REQUEST_LOAD_ROM:        osystem.reloadConsole(value);  break;
    case REQUEST_LEAVE_DEBUGGER:  self.leaveDebugMode();  break;
    case REQUEST_OPEN_LAUNCHER:   osystem.createLauncher();  break;
    case REQUEST_QUIT:            osystem.quit();  break;

  #ifdef IMAGE_SUPPORT
    case REQUEST_SNAPSHOTS:       osystem.png().toggleContinuousSnapshots(value);  break;
    case REQUEST_STOP_SNAPSHOTS:  osystem.png().setContinuousSnapInterval(0);  break;
  #endif
  #ifdef DEBUGGER_SUPPORT
    case REQUEST_SAVE_DEBUGGER:   osystem.debugger().quit();  break;
  #endif

  #ifdef GUI_SUPPORT
    case REQUEST_SHOW_DIALOG:     self.myOverlay->reStack();  break;
    case REQUEST_CLOSE_DIALOG:    self.myOverlay->removeDialog();  break;
    case REQUEST_RELOAD_DIALOG:
      if(self.myOverlay)
        self.myOverlay->handleEvent(Event::UIReload);
      break;
    case REQUEST_CLOSE_LAUNCHER:  osystem.launcher().quit();  break;
    case REQUEST_TIME_MACHINE:    osystem.timeMachine().setEnterWinds(value);  break;
    case REQUEST_ASK_EXIT:
    {
      StringList msg;

      msg.emplace_back("Do you really want to exit emulation?");
      if(value)
      {
        msg.emplace_back("");
        msg.emplace_back("You will lose all your progress.");
      }
      MessageMenu::setMessage("Exit Emulation", msg, true);
      break;
    }
  #endif
    default:
      break;
  }
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
bool EventHandler::enterDebugMode()
{
#ifdef DEBUGGER_SUPPORT
  if(myCore.state == EVENT_STATE_DEBUGGER || !myOSystem.hasConsole())
    return false;

  // Make sure debugger starts in a consistent state
  // This absolutely *has* to come before we actually change to debugger
  // mode, since it takes care of locking the debugger state, which will
  // probably be modified below
  myOSystem.debugger().setStartState();
  event_handler_set_state(&myCore, EVENT_STATE_DEBUGGER);

  const FBInitStatus fbstatus = myOSystem.createFrameBuffer();
  if(fbstatus != FBInitStatus::Success)
  {
    myOSystem.debugger().setQuitState();
    event_handler_set_state(&myCore, EVENT_STATE_EMULATION);
    if(fbstatus == FBInitStatus::FailTooLarge)
      myOSystem.frameBuffer().showTextMessage("Debugger window too large for screen",
                                              MessagePosition::BottomCenter, true);
    return false;
  }
  myOverlay->reStack();
  sound_mute(myOSystem.sound(), true);

#else
  myOSystem.frameBuffer().showTextMessage("Debugger support not included",
                                          MessagePosition::BottomCenter, true);
#endif

  return true;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void EventHandler::leaveDebugMode()
{
#ifdef DEBUGGER_SUPPORT
  // paranoia: this should never happen:
  if(myCore.state != EVENT_STATE_DEBUGGER)
    return;

  // Make sure debugger quits in a consistent state
  myOSystem.debugger().setQuitState();

  event_handler_set_state(&myCore, EVENT_STATE_EMULATION);
  myOSystem.createFrameBuffer();
  sound_mute(myOSystem.sound(), false);
#endif
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void EventHandler::enableTextEvents(bool enable)
{
  event_source_enable_text(enable);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void EventHandler::copyText(const string& text) const
{
  event_source_copy_text(text.c_str());
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
string EventHandler::pasteText(string& text) const
{
  char* const clipboard = event_source_paste_text();

  text = clipboard ? clipboard : "";
  event_source_free_text(clipboard);
  return text;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
string EventHandler::getMappingDesc(Event::Type event, EventMode mode) const
{
  char text[512];

  keyboard_describe(&myCore.keyboard, event, static_cast<int>(mode), text, sizeof(text));
  return text;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
StringList EventHandler::getActionList(Event::Group group)
{
  StringList l;

  for(int i = 0; const event_action_t* action = event_action_get(static_cast<event_group>(group), i); ++i)
    l.emplace_back(action->text);
  return l;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
Event::Type EventHandler::eventAtIndex(int idx, Event::Group group)
{
  const event_action_t* const action = event_action_get(static_cast<event_group>(group), idx);

  return action ? static_cast<Event::Type>(action->event) : Event::NoType;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
string EventHandler::actionAtIndex(int idx, Event::Group group)
{
  const event_action_t* const action = event_action_get(static_cast<event_group>(group), idx);

  return action ? action->text : EmptyString;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
string EventHandler::keyAtIndex(int idx, Event::Group group) const
{
  const event_action_t* const action = event_action_get(static_cast<event_group>(group), idx);
  char text[1024];

  if(!action)
    return EmptyString;
  event_handler_describe(&myCore, action->event, group == Event::Group::Menu ?
    EVENT_MODE_MENU : EVENT_MODE_EMULATION, text, sizeof(text));
  return text;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
VariantList EventHandler::getComboList()
{
  VariantList l;

  VarList::push_back(l, "None", "-1");
  for(int i = 0; const event_action_t* action = event_action_get(EVENT_GROUP_EMULATION, i); ++i)
    if(action->group != EVENT_GROUP_COMBO)
      VarList::push_back(l, action->text, std::to_string(i));
  return l;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
StringList EventHandler::getComboListForEvent(Event::Type event) const
{
  StringList l;

  if(event >= Event::Combo1 && event <= Event::Combo16)
    for(const int e: myCore.combos.events[event - Event::Combo1])
    {
      int index = 0;
      const event_action_t* action = nullptr;

      while((action = event_action_get(EVENT_GROUP_EMULATION, index)) && action->event != e)
        ++index;
      l.push_back(std::to_string(action ? index : -1));
    }
  return l;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void EventHandler::setComboListForEvent(Event::Type event, const StringList& events)
{
  if(event >= Event::Combo1 && event <= Event::Combo16)
  {
    assert(events.size() == COMBO_MAX_EVENTS);
    for(int i = 0; i < COMBO_MAX_EVENTS; ++i)
      myCore.combos.events[event - Event::Combo1][i] =
        eventAtIndex(BSPF::stoi(events[i]), Event::Group::Emulation);
    combo_map_save(&myCore.combos, myOSystem.settings().core());
  }
}
