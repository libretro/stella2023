/*============================================================================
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
//==========================================================================*/

#include <ctype.h>
#include <string.h>

#include <compat/strl.h>

#include "event_handler.h"
#include "m6532.h"
#include "switches.h"

#ifdef RETRON77
#define LEFT_DIFFICULTY  "P1 skill"
#define RIGHT_DIFFICULTY "P2 skill"
#else
#define LEFT_DIFFICULTY  "Left difficulty"
#define RIGHT_DIFFICULTY "Right difficulty"
#endif

#define say(handler, text)              (handler)->host.input.message(handler, text)
#define ask(handler, question)          (handler)->host.ask(handler, question)
#define request(handler, what, value)   (handler)->host.request(handler, what, value)
#define get_console(handler)            (handler)->host.input.console(handler)

/* ---------------------------------------------------------------------- */
/* For the keyboard and the joysticks                                     */
/* ---------------------------------------------------------------------- */

static enum event_state on_state(void *data)
{
   return ((event_handler_t*)data)->state;
}

static bool on_change_state(void *data, int event)
{
   return event_handler_change_state((event_handler_t*)data, event);
}

static void on_event(void *data, int event, int value, bool is_repeated)
{
   event_handler_send((event_handler_t*)data, event, value, is_repeated);
}

void event_handler_init(event_handler_t *handler, const event_host_t *host, void *owner,
      settings_t *settings, state_manager_t *states, bool is_qwertz)
{
   memset(handler, 0, sizeof(*handler));
   handler->host                    = *host;
   handler->host.input.data         = handler;
   handler->host.input.state        = on_state;
   handler->host.input.change_state = on_change_state;
   handler->host.input.event        = on_event;
   handler->owner                   = owner;
   handler->settings                = settings;
   handler->states                  = states;
   handler->state                   = EVENT_STATE_NONE;
   handler->skip_mouse_motion       = true;
   event_handler_init_hotkeys(handler);

   keyboard_init(&handler->keyboard, &handler->host.input, settings, is_qwertz);
   joysticks_init(&handler->joysticks, &handler->host.input, settings, &handler->events);
   combo_map_load(&handler->combos, settings);
}

void event_handler_free(event_handler_t *handler)
{
   joysticks_free(&handler->joysticks);
   keyboard_free(&handler->keyboard);
}

void event_handler_save(event_handler_t *handler)
{
   keyboard_save(&handler->keyboard);
   joysticks_save(&handler->joysticks);
}

/* ---------------------------------------------------------------------- */
/* States                                                                 */
/* ---------------------------------------------------------------------- */

static void clear_events(event_handler_t *handler)
{
   int i;

   for (i = 0; i < EVENT_LAST_TYPE; i++)
      events_set(&handler->events, i, 0);
}

void event_handler_set_state(event_handler_t *handler, enum event_state state)
{
   handler->state                  = state;
   handler->keyboard.use_modifiers = settings_get_bool(handler->settings, "modcombo");
   handler->host.state_changed(handler, state);

   handler->skip_mouse_motion = true;
   /* What was pressed before is for another state. */
   clear_events(handler);
}

void event_handler_check_7800(event_handler_t *handler)
{
   console_t *console = get_console(handler);

   handler->is_7800 = console && console_check_7800(console);
}

void event_handler_reset(event_handler_t *handler, enum event_state state)
{
   event_handler_set_state(handler, state);
   state_manager_reset(handler->states);
   request(handler, REQUEST_STOP_SNAPSHOTS, 0);
   handler->is_frying = false;
   /* The ROM needs some time to see what is held. */
   handler->frames_to_clear = state == EVENT_STATE_EMULATION ? 30 : 0;
   event_handler_check_7800(handler);
}

void event_handler_enter_menu(event_handler_t *handler, enum event_state state)
{
#ifdef GUI_SUPPORT
   event_handler_set_state(handler, state);
   request(handler, REQUEST_SHOW_DIALOG, 0);
   request(handler, REQUEST_PAUSE_SOUND, 1);
#else
   (void)handler;
   (void)state;
#endif
}

void event_handler_leave_menu(event_handler_t *handler)
{
#ifdef GUI_SUPPORT
   request(handler, REQUEST_CLOSE_DIALOG, 0);
   event_handler_set_state(handler, EVENT_STATE_EMULATION);
   request(handler, REQUEST_PAUSE_SOUND, 0);
#else
   (void)handler;
#endif
}

/* After winding that many states, which are those of the past if negative */
static void enter_time_machine(event_handler_t *handler, int winds)
{
#ifdef GUI_SUPPORT
   state_manager_add(handler->states, get_console(handler), "enter Time Machine dialog");
   if (winds)
      request(handler, REQUEST_TIME_MACHINE, winds);
   event_handler_enter_menu(handler, EVENT_STATE_TIME_MACHINE);
#else
   (void)handler;
   (void)winds;
#endif
}

bool event_handler_change_state(event_handler_t *handler, int event)
{
   const enum event_state state = handler->state;
   const bool is_playback       = state == EVENT_STATE_PLAYBACK;
   const bool is_time_machine   = state == EVENT_STATE_TIME_MACHINE;
   const bool is_game           = state == EVENT_STATE_EMULATION || state == EVENT_STATE_PAUSE;

   switch (event)
   {
      case EVENT_TogglePauseMode:
         if (state == EVENT_STATE_PAUSE)
            event_handler_set_state(handler, EVENT_STATE_EMULATION);
         else if (is_game || is_playback)
            event_handler_set_state(handler, EVENT_STATE_PAUSE);
         else
            return false;
         return true;

      case EVENT_OptionsMenuMode:
         if (!is_game && !is_time_machine && !is_playback)
            return false;
         event_handler_enter_menu(handler, EVENT_STATE_OPTIONS_MENU);
         return true;

      case EVENT_CmdMenuMode:
         if (is_game || is_time_machine || is_playback)
            event_handler_enter_menu(handler, EVENT_STATE_COMMAND_MENU);
         /* In the minimal one, a fire button may both open it and be used in it. */
         else if (state == EVENT_STATE_COMMAND_MENU &&
               !settings_get_bool(handler->settings, "minimal_ui"))
            event_handler_leave_menu(handler);
         else
            return false;
         return true;

#ifdef GUI_SUPPORT
      case EVENT_HighScoresMenuMode:
         if (is_game || is_time_machine)
         {
            if (ask(handler, ASK_HAS_HIGH_SCORES))
               event_handler_enter_menu(handler, EVENT_STATE_HIGH_SCORES_MENU);
            else
               say(handler, "No high scores data defined");
         }
         else if (state == EVENT_STATE_HIGH_SCORES_MENU)
            event_handler_leave_menu(handler);
         else
            return false;
         return true;

      case EVENT_PlusRomsSetupMode:
         if (is_game || is_time_machine || is_playback)
            event_handler_enter_menu(handler, EVENT_STATE_PLUS_ROMS_MENU);
         else if (state == EVENT_STATE_PLUS_ROMS_MENU)
            event_handler_leave_menu(handler);
         else
            return false;
         return true;
#endif

      case EVENT_TimeMachineMode:
         if (is_game || is_playback)
            enter_time_machine(handler, 0);
         else if (is_time_machine)
            event_handler_leave_menu(handler);
         else
            return false;
         return true;

      case EVENT_TogglePlayBackMode:
#ifdef GUI_SUPPORT
         if (is_game || is_time_machine)
            event_handler_set_state(handler, EVENT_STATE_PLAYBACK);
         else if (is_playback)
            event_handler_enter_menu(handler, EVENT_STATE_TIME_MACHINE);
         else
            return false;
#endif
         return true;

      case EVENT_DebuggerMode:
#ifdef DEBUGGER_SUPPORT
         if (is_game || is_time_machine || is_playback)
            handler->host.enter_debugger(handler);
         else if (state == EVENT_STATE_DEBUGGER && ask(handler, ASK_CAN_LEAVE_DEBUGGER))
            request(handler, REQUEST_LEAVE_DEBUGGER, 0);
         else
            return false;
#endif
         return true;
   }
   return false;
}

/* ---------------------------------------------------------------------- */
/* Leaving                                                                */
/* ---------------------------------------------------------------------- */

static void send(event_handler_t *handler, int event)
{
   event_handler_send(handler, event, 1, false);
}

static bool saves_all_states(const event_handler_t *handler)
{
   return !strcmp(settings_get(handler->settings, "saveonexit"), "all") &&
      settings_mode_get_bool(handler->settings, "timemachine");
}

static void leave_game(event_handler_t *handler, bool for_launcher)
{
   if (saves_all_states(handler))
      send(handler, EVENT_SaveAllStates);
   else if (!strcmp(settings_get(handler->settings, "saveonexit"), "current"))
      send(handler, EVENT_SaveState);
   request(handler, REQUEST_SAVE_DEBUGGER, 0);

   if (for_launcher)
   {
      if (settings_get_bool(handler->settings, "exitlauncher") || ask(handler, ASK_HAS_LAUNCHER))
         request(handler, REQUEST_OPEN_LAUNCHER, 0);
      else
         send(handler, EVENT_Quit);
   }
}

/* Whatever it is that the player is in */
static void leave_state(event_handler_t *handler)
{
   switch (handler->state)
   {
      case EVENT_STATE_PAUSE:
         event_handler_change_state(handler, EVENT_TogglePauseMode);
         break;
      case EVENT_STATE_COMMAND_MENU:
         event_handler_change_state(handler, EVENT_CmdMenuMode);
         break;
      case EVENT_STATE_TIME_MACHINE:
         event_handler_change_state(handler, EVENT_TimeMachineMode);
         break;
      case EVENT_STATE_PLAYBACK:
         event_handler_change_state(handler, EVENT_TogglePlayBackMode);
         break;

      case EVENT_STATE_EMULATION:
#ifdef GUI_SUPPORT
         if (settings_get_bool(handler->settings, "confirmexit"))
         {
            request(handler, REQUEST_ASK_EXIT, !saves_all_states(handler));
            event_handler_enter_menu(handler, EVENT_STATE_MESSAGE_MENU);
            break;
         }
#endif
         leave_game(handler, true);
         break;

      case EVENT_STATE_MESSAGE_MENU:
         event_handler_leave_menu(handler);
         if (ask(handler, ASK_IS_CONFIRMED))
            leave_game(handler, true);
         break;

      default:
         break;
   }
}

/* ---------------------------------------------------------------------- */
/* Events                                                                 */
/* ---------------------------------------------------------------------- */

/* A switch that has a side for each of two events */
static void set_switch(event_handler_t *handler, int on, int off, const char *text)
{
   console_t *console = get_console(handler);

   events_set(&handler->events, on, 1);
   events_set(&handler->events, off, 0);
   say(handler, text);
   if (console)
      switches_update(&console->machine->switches);
}

static bool is_switch_set(event_handler_t *handler, int which)
{
   const console_t *console = get_console(handler);

   return console && switches_is_set(&console->machine->switches, which);
}

static void send_switch(event_handler_t *handler, int event)
{
   bool on;

   switch (event)
   {
      case EVENT_ConsoleColor:
      case EVENT_ConsoleBlackWhite:
      case EVENT_ConsoleColorToggle:
         on = event == EVENT_ConsoleColorToggle ? !is_switch_set(handler, SWITCH_COLOR) :
            event == EVENT_ConsoleColor;
         if (on)
            set_switch(handler, EVENT_ConsoleColor, EVENT_ConsoleBlackWhite,
                  handler->is_7800 ? "Pause released" : "Color Mode");
         else
            set_switch(handler, EVENT_ConsoleBlackWhite, EVENT_ConsoleColor,
                  handler->is_7800 ? "Pause pushed" : "B/W Mode");
         break;

      case EVENT_ConsoleLeftDiffA:
      case EVENT_ConsoleLeftDiffB:
      case EVENT_ConsoleLeftDiffToggle:
         on = event == EVENT_ConsoleLeftDiffToggle ? !is_switch_set(handler, SWITCH_LEFT_A) :
            event == EVENT_ConsoleLeftDiffA;
         if (on)
            set_switch(handler, EVENT_ConsoleLeftDiffA, EVENT_ConsoleLeftDiffB,
                  LEFT_DIFFICULTY " A");
         else
            set_switch(handler, EVENT_ConsoleLeftDiffB, EVENT_ConsoleLeftDiffA,
                  LEFT_DIFFICULTY " B");
         break;

      case EVENT_ConsoleRightDiffA:
      case EVENT_ConsoleRightDiffB:
      case EVENT_ConsoleRightDiffToggle:
         on = event == EVENT_ConsoleRightDiffToggle ? !is_switch_set(handler, SWITCH_RIGHT_A) :
            event == EVENT_ConsoleRightDiffA;
         if (on)
            set_switch(handler, EVENT_ConsoleRightDiffA, EVENT_ConsoleRightDiffB,
                  RIGHT_DIFFICULTY " A");
         else
            set_switch(handler, EVENT_ConsoleRightDiffB, EVENT_ConsoleRightDiffA,
                  RIGHT_DIFFICULTY " B");
         break;
   }
}

/* The opposite of a joystick direction, or EVENT_NoType */
static int get_opposite(int event)
{
   static const uint16_t first[4] = {
      EVENT_LeftJoystickUp, EVENT_RightJoystickUp, EVENT_QTJoystickThreeUp, EVENT_QTJoystickFourUp
   };
   int i;

   /* Up, down, left and right follow each other. */
   for (i = 0; i < 4; i++)
      if (event >= first[i] && event < first[i] + 4)
         return first[i] + ((event - first[i]) ^ 1);
   return EVENT_NoType;
}

static void pause_after_wind(event_handler_t *handler)
{
   if (handler->state == EVENT_STATE_EMULATION)
      event_handler_set_state(handler, EVENT_STATE_PAUSE);
}

void event_handler_send(event_handler_t *handler, int event, int value, bool is_repeated)
{
   const bool is_pressed = value != 0;
   const bool is_first   = is_pressed && !is_repeated;

   if (event_handler_hotkey(handler, event, is_pressed, is_repeated))
      return;

   switch (event)
   {
      case EVENT_NoType:
         return;

      case EVENT_RewindPause:
         if (is_pressed)
            state_manager_back(handler->states, get_console(handler), 1);
         pause_after_wind(handler);
         return;
      case EVENT_UnwindPause:
         if (is_pressed)
            state_manager_forward(handler->states, get_console(handler), 1);
         pause_after_wind(handler);
         return;
      case EVENT_Rewind1Menu:
      case EVENT_Rewind10Menu:
      case EVENT_RewindAllMenu:
      case EVENT_Unwind1Menu:
      case EVENT_Unwind10Menu:
      case EVENT_UnwindAllMenu:
         if (is_pressed)
            enter_time_machine(handler, event == EVENT_Rewind1Menu ? -1 :
                  event == EVENT_Rewind10Menu ? -10 : event == EVENT_RewindAllMenu ? -1000 :
                  event == EVENT_Unwind1Menu ? 1 : event == EVENT_Unwind10Menu ? 10 : 1000);
         return;
      case EVENT_ToggleTimeMachine:
         if (is_first)
            state_manager_toggle_recording(handler->states, get_console(handler));
         return;

      case EVENT_ToggleUIPalette:
         if (is_first)
         {
            const bool is_other = settings_get_bool(handler->settings, "altuipalette");

            settings_set(handler->settings, "altuipalette", is_other ? "0" : "1");
            request(handler, REQUEST_UPDATE_PALETTE, 0);
         }
         return;
      case EVENT_TakeSnapshot:
         if (is_first)
            request(handler, REQUEST_SNAPSHOT, 0);
         return;
      case EVENT_ToggleContSnapshots:
      case EVENT_ToggleContSnapshotsFrame:
         if (is_first)
            request(handler, REQUEST_SNAPSHOTS, event == EVENT_ToggleContSnapshotsFrame);
         return;

      case EVENT_Fry:
         if (!is_repeated)
            handler->is_frying = is_pressed;
         return;
      case EVENT_ReloadConsole:
      case EVENT_PreviousMultiCartRom:
         if (is_first)
            request(handler, REQUEST_LOAD_ROM, event == EVENT_ReloadConsole);
         return;
      case EVENT_StartPauseMode:
         if (is_first && handler->state == EVENT_STATE_EMULATION)
            event_handler_set_state(handler, EVENT_STATE_PAUSE);
         return;
      case EVENT_ExitMode:
         if (is_first)
            leave_state(handler);
         return;
      case EVENT_ExitGame:
         if (is_first)
            leave_game(handler, true);
         return;
      case EVENT_Quit:
         if (is_first)
         {
            event_handler_save(handler);
            if (handler->state == EVENT_STATE_LAUNCHER)
               request(handler, REQUEST_CLOSE_LAUNCHER, 0);
            else
               leave_game(handler, false);
            request(handler, REQUEST_QUIT, 0);
         }
         return;

      case EVENT_ConsoleColor:
      case EVENT_ConsoleBlackWhite:
      case EVENT_ConsoleColorToggle:
      case EVENT_ConsoleLeftDiffA:
      case EVENT_ConsoleLeftDiffB:
      case EVENT_ConsoleLeftDiffToggle:
      case EVENT_ConsoleRightDiffA:
      case EVENT_ConsoleRightDiffB:
      case EVENT_ConsoleRightDiffToggle:
         if (is_first)
            send_switch(handler, event);
         return;
      case EVENT_Console7800Pause:
         if (handler->is_7800 && !is_repeated)
         {
            console_t *console = get_console(handler);

            if (is_pressed)
               say(handler, "Pause pressed");
            events_set(&handler->events, event, is_pressed);
            if (console)
               switches_update(&console->machine->switches);
         }
         return;
   }

   if (event >= EVENT_Combo1 && event <= EVENT_Combo16)
   {
      int i;
      const uint16_t *combo = handler->combos.events[event - EVENT_Combo1];
      const uint16_t bit    = (uint16_t)(1 << (event - EVENT_Combo1));

      /* One that is a part of itself would never end. */
      if (handler->active_combos & bit)
         return;
      handler->active_combos |= bit;
      for (i = 0; i < COMBO_MAX_EVENTS; i++)
         event_handler_send(handler, combo[i], is_pressed, is_repeated);
      handler->active_combos &= ~bit;
      return;
   }

   /* Everything else is for the console. */
   if (is_pressed && !handler->allow_all_directions)
   {
      const int opposite = get_opposite(event);

      if (opposite != EVENT_NoType)
         events_set(&handler->events, opposite, 0);
   }
   if (!is_repeated)
      events_set(&handler->events, event, value);
}

static void send_held(event_handler_t *handler, const char *setting, int up)
{
   int i;
   const int fire   = up == EVENT_LeftJoystickUp ? EVENT_LeftJoystickFire : EVENT_RightJoystickFire;
   const char *held = settings_get(handler->settings, setting);
   bool is_held[5]  = { false, false, false, false, false };

   for (; *held; held++)
      switch (toupper((unsigned char)*held))
      {
         case 'U': is_held[0] = true; break;
         case 'D': is_held[1] = true; break;
         case 'L': is_held[2] = true; break;
         case 'R': is_held[3] = true; break;
         case 'F': is_held[4] = true; break;
      }
   for (i = 0; i < 5; i++)
      if (is_held[i])
         send(handler, i < 4 ? up + i : fire);
}

void event_handler_send_startup(event_handler_t *handler)
{
   if (settings_get_bool(handler->settings, "holdreset"))
      send(handler, EVENT_ConsoleReset);
   if (settings_get_bool(handler->settings, "holdselect"))
      send(handler, EVENT_ConsoleSelect);
   send_held(handler, "holdjoy0", EVENT_LeftJoystickUp);
   send_held(handler, "holdjoy1", EVENT_RightJoystickUp);
}

/* ---------------------------------------------------------------------- */
/* What happens                                                           */
/* ---------------------------------------------------------------------- */

void event_handler_update(event_handler_t *handler, uint64_t time)
{
   console_t *console = get_console(handler);

   if (handler->state == EVENT_STATE_EMULATION && console)
   {
      if (handler->frames_to_clear && --handler->frames_to_clear == 0)
         clear_events(handler);
      m6532_update(&console->machine->riot);
      state_manager_update(handler->states, console);
      handler->host.frame(handler, time);
   }
   else if (handler->host.input.has_dialog(handler))
      handler->host.dialog_update(handler, time);

   /* A step is for this frame only. */
   events_set(&handler->events, EVENT_MouseAxisXMove, 0);
   events_set(&handler->events, EVENT_MouseAxisYMove, 0);
}

void event_handler_text(event_handler_t *handler, char text)
{
   if (handler->host.input.has_dialog(handler))
      handler->host.dialog_text(handler, text);
}

void event_handler_mouse_move(event_handler_t *handler, int x, int y, int x_step, int y_step)
{
   if (handler->state == EVENT_STATE_EMULATION)
   {
      if (!handler->skip_mouse_motion)
      {
         /* Where it is matters for a light gun. */
         events_set(&handler->events, EVENT_MouseAxisXValue, x);
         events_set(&handler->events, EVENT_MouseAxisYValue, y);
         events_set(&handler->events, EVENT_MouseAxisXMove, x_step);
         events_set(&handler->events, EVENT_MouseAxisYMove, y_step);
      }
      handler->skip_mouse_motion = false;
   }
   else if (handler->host.input.has_dialog(handler))
      handler->host.dialog_mouse_move(handler, x, y);
}

void event_handler_mouse_button(event_handler_t *handler, enum mouse_button button,
      bool is_pressed, int x, int y)
{
   if (handler->state == EVENT_STATE_EMULATION)
   {
      if (button == MOUSE_BUTTON_LEFT)
         events_set(&handler->events, EVENT_MouseButtonLeftValue, is_pressed);
      else if (button == MOUSE_BUTTON_RIGHT)
         events_set(&handler->events, EVENT_MouseButtonRightValue, is_pressed);
   }
   else if (handler->host.input.has_dialog(handler))
      handler->host.dialog_mouse_button(handler, button, is_pressed, x, y);
}

void event_handler_focus(event_handler_t *handler, bool has_focus)
{
   const bool pauses = settings_get_bool(handler->settings, "autopause");

   if (has_focus)
   {
      if (handler->keyboard.alt_tab_count > 0)
         handler->keyboard.alt_tab_count = 2;
      if (pauses && handler->state == EVENT_STATE_PAUSE)
         event_handler_set_state(handler, EVENT_STATE_EMULATION);
   }
   else if (pauses && handler->state == EVENT_STATE_EMULATION && ask(handler, ASK_HAS_LOST_FOCUS))
      event_handler_set_state(handler, EVENT_STATE_PAUSE);
}

void event_handler_use_mouse(event_handler_t *handler, const char *use_mouse)
{
   const console_t *console = get_console(handler);

   if (console)
      mouse_control_init(&handler->mouse, console->controllers[0], console->controllers[1],
            console->config.properties, use_mouse);
}

void event_handler_add_joystick(event_handler_t *handler, const char *name,
      const joystick_device_t *device)
{
   if (joysticks_add(&handler->joysticks, name, device))
      request(handler, REQUEST_RELOAD_DIALOG, 0);
}

void event_handler_remove_joystick(event_handler_t *handler, int id)
{
   joysticks_remove(&handler->joysticks, id);
   request(handler, REQUEST_RELOAD_DIALOG, 0);
}

/* ---------------------------------------------------------------------- */
/* Mappings                                                               */
/* ---------------------------------------------------------------------- */

void event_handler_erase(event_handler_t *handler, int event, int mode)
{
   keyboard_erase(&handler->keyboard, event, mode);
   joysticks_erase(&handler->joysticks, event, mode);
}

void event_handler_set_default(event_handler_t *handler, int event, int mode)
{
   keyboard_set_default(&handler->keyboard, event, mode);
   joysticks_set_default(&handler->joysticks, event, mode);
}

void event_handler_describe(const event_handler_t *handler, int event, int mode, char *text,
      size_t size)
{
   char controls[512];

   keyboard_describe(&handler->keyboard, event, mode, text, size);
   joysticks_describe(&handler->joysticks, event, mode, controls, sizeof(controls));
   if (text[0] && controls[0])
      strlcat(text, ", ", size);
   strlcat(text, controls, size);
   if (!text[0])
      strlcpy(text, "None", size);
}
