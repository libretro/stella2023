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

#include <stdio.h>

#include <SDL.h>

#include <compat/strcasestr.h>

#include "event_source_sdl.h"
#include "logger.h"
#include "stella_keys.h"

void event_source_init(void)
{
   logger_debug(event_source_is_qwertz() ? "Keyboard: QWERTZ" : "Keyboard: QWERTY");

#ifdef JOYSTICK_SUPPORT
   if (SDL_InitSubSystem(SDL_INIT_JOYSTICK) < 0)
   {
      char text[300];

      sprintf(text, "ERROR: Couldn't initialize SDL joystick support: %.200s\n", SDL_GetError());
      logger_error(text);
   }
#endif
   SDL_SetHint(SDL_HINT_MOUSE_FOCUS_CLICKTHROUGH, "1");
}

void event_source_free(void)
{
   if (SDL_WasInit(SDL_INIT_JOYSTICK))
      SDL_QuitSubSystem(SDL_INIT_JOYSTICK);
}

bool event_source_is_qwertz(void)
{
   return SDL_GetKeyFromScancode((SDL_Scancode)KBDK_Z) == SDLK_y;
}

void event_source_enable_text(bool enable)
{
   if (enable)
      SDL_StartTextInput();
   else
      SDL_StopTextInput();
}

const char *event_source_key_name(int key)
{
   return SDL_GetScancodeName((SDL_Scancode)key);
}

void event_source_copy_text(const char *text)
{
   SDL_SetClipboardText(text);
}

char *event_source_paste_text(void)
{
   return SDL_HasClipboardText() ? SDL_GetClipboardText() : NULL;
}

void event_source_free_text(char *text)
{
   SDL_free(text);
}

/* ---------------------------------------------------------------------- */

#ifdef JOYSTICK_SUPPORT
static void close_joystick(void *handle)
{
   /* They are gone with the subsystem */
   if (SDL_WasInit(SDL_INIT_JOYSTICK))
      SDL_JoystickClose((SDL_Joystick*)handle);
}

static int get_count(int count)
{
   return count < 0 ? 0 : count;
}

/* 'index' is that of SDL, which isn't the id. */
static void open_joystick(event_handler_t *handler, int index)
{
   joystick_device_t device;
   const char *name;
   SDL_Joystick *stick = SDL_JoystickOpen(index);

   if (!stick)
      return;

   /* Windows appends a number to those of the XInput API which isn't always the
      same, so that they would not be recognized. */
   name = SDL_JoystickName(stick);
   if (!name)
      name = "Joystick";
   else if (compat_strcasestr(name, "XInput Controller") == name)
      name = "XInput Controller";

   device.id          = SDL_JoystickInstanceID(stick);
   device.num_axes    = get_count(SDL_JoystickNumAxes(stick));
   device.num_buttons = get_count(SDL_JoystickNumButtons(stick));
   device.num_hats    = get_count(SDL_JoystickNumHats(stick));
   device.handle      = stick;
   device.close       = close_joystick;
   event_handler_add_joystick(handler, name, &device);
}

static int get_hat_dirs(int value)
{
   int dirs = 0;

   if (value == SDL_HAT_CENTERED)
      return 1 << JOY_HAT_CENTER;
   if (value & SDL_HAT_UP)
      dirs |= 1 << JOY_HAT_UP;
   if (value & SDL_HAT_DOWN)
      dirs |= 1 << JOY_HAT_DOWN;
   if (value & SDL_HAT_LEFT)
      dirs |= 1 << JOY_HAT_LEFT;
   if (value & SDL_HAT_RIGHT)
      dirs |= 1 << JOY_HAT_RIGHT;
   return dirs;
}
#endif

static enum mouse_button get_mouse_button(int button)
{
   switch (button)
   {
      case SDL_BUTTON_LEFT:
         return MOUSE_BUTTON_LEFT;
      case SDL_BUTTON_RIGHT:
         return MOUSE_BUTTON_RIGHT;
      case SDL_BUTTON_MIDDLE:
         return MOUSE_BUTTON_MIDDLE;
   }
   return MOUSE_BUTTON_NONE;
}

static void handle_event(event_handler_t *handler, const SDL_Event *event)
{
   int x, y;

   switch (event->type)
   {
      case SDL_KEYUP:
      case SDL_KEYDOWN:
         keyboard_event(&handler->keyboard, event->key.keysym.scancode, event->key.keysym.mod,
               event->type == SDL_KEYDOWN, event->key.repeat != 0);
         break;
      case SDL_TEXTINPUT:
         event_handler_text(handler, event->text.text[0]);
         break;

      case SDL_MOUSEMOTION:
         event_handler_mouse_move(handler, event->motion.x, event->motion.y, event->motion.xrel,
               event->motion.yrel);
         break;
      case SDL_MOUSEBUTTONDOWN:
      case SDL_MOUSEBUTTONUP:
         event_handler_mouse_button(handler, get_mouse_button(event->button.button),
               event->type == SDL_MOUSEBUTTONDOWN, event->button.x, event->button.y);
         break;
      case SDL_MOUSEWHEEL:
         /* Where it is isn't told. */
         SDL_GetMouseState(&x, &y);
         if (event->wheel.y)
            event_handler_mouse_button(handler, event->wheel.y < 0 ? MOUSE_WHEEL_DOWN :
                  MOUSE_WHEEL_UP, true, x, y);
         break;

#ifdef JOYSTICK_SUPPORT
      case SDL_JOYBUTTONUP:
      case SDL_JOYBUTTONDOWN:
         joysticks_button_event(&handler->joysticks, event->jbutton.which, event->jbutton.button,
               event->jbutton.state == SDL_PRESSED);
         break;
      case SDL_JOYAXISMOTION:
         joysticks_axis_event(&handler->joysticks, event->jaxis.which, event->jaxis.axis,
               event->jaxis.value);
         break;
      case SDL_JOYHATMOTION:
         joysticks_hat_event(&handler->joysticks, event->jhat.which, event->jhat.hat,
               get_hat_dirs(event->jhat.value));
         break;
      case SDL_JOYDEVICEADDED:
         open_joystick(handler, event->jdevice.which);
         break;
      case SDL_JOYDEVICEREMOVED:
         event_handler_remove_joystick(handler, event->jdevice.which);
         break;
#endif

      case SDL_QUIT:
         event_handler_send(handler, EVENT_Quit, 1, false);
         break;

      case SDL_WINDOWEVENT:
         switch (event->window.event)
         {
            case SDL_WINDOWEVENT_EXPOSED:
            case SDL_WINDOWEVENT_RESIZED:
               handler->host.request(handler, REQUEST_UPDATE_PICTURE, 0);
               break;
            case SDL_WINDOWEVENT_FOCUS_GAINED:
            case SDL_WINDOWEVENT_FOCUS_LOST:
               event_handler_focus(handler, event->window.event == SDL_WINDOWEVENT_FOCUS_GAINED);
               break;
         }
         break;
   }
}

void event_source_poll(event_handler_t *handler)
{
   SDL_Event event;

   while (SDL_PollEvent(&event))
      handle_event(handler, &event);
}
