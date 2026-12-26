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

#include <stdlib.h>
#include <string.h>

#include "gui_dialog.h"

/* All in milliseconds */
#define NO_REPEAT        ((uint64_t)1 << 24)    /* a very long time */
#define LONG_PRESS_DELAY 1000

static uint64_t repeat_delay(const app_dialogs_t *stack)
{
   return settings_get_int(&stack->app->settings, "ctrldelay");
}

/* Once it is repeated */
static uint64_t repeat_interval(const app_dialogs_t *stack)
{
   int rate = settings_get_int(&stack->app->settings, "ctrlrate");

   return rate > 0 ? 1000 / rate : 50;
}

static uint64_t first_repeat(const app_dialogs_t *stack, dialog_t *dialog)
{
   bool is_repeated = !dialog->ops->joy_repeats || dialog->ops->joy_repeats(dialog);

   return stack->time + (is_repeated ? repeat_delay(stack) : NO_REPEAT);
}

/* Nothing is held any more. */
static void reset(app_dialogs_t *stack)
{
   stack->button     = MOUSE_BUTTON_NONE;
   stack->joy_stick  = -1;
   stack->joy_button = -1;
   stack->axis_stick = -1;
   stack->axis       = JOY_NONE;
   stack->axis_dir   = JOY_DIR_NONE;
   stack->hat_stick  = -1;
   stack->hat        = JOY_NONE;
   stack->hat_dir    = JOY_HAT_CENTER;
   stack->clicks     = 0;
   stack->click_x    = 0;
   stack->click_y    = 0;
   stack->click_time = 0;
}

void dialogs_init(app_dialogs_t *stack, app_t *app, dialog_t *(*base)(app_dialogs_t *stack),
      void *owner)
{
   memset(stack, 0, sizeof(*stack));
   stack->app   = app;
   stack->base  = base;
   stack->owner = owner;
   reset(stack);
}

int dialogs_push(app_dialogs_t *stack, dialog_t *dialog)
{
   display_t *display        = &stack->app->display;
   const video_rect_t *image = &display->mode.image;
   int scale                 = display_get_scale(display);

   if (dialog->object.w * scale > image->w || dialog->object.h * scale > image->h ||
         stack->count == DIALOGS_MAX)
      display_say_at(display, "Unable to show dialog box; FIX THE CODE",
            MESSAGE_BOTTOM_CENTER, true);
   else
   {
      if (stack->count)
         tip_hide(&dialogs_top(stack)->tip);
      gui_set_dirty(&dialog->object);
      stack->dialogs[stack->count++] = dialog;
   }
   return stack->count;
}

void dialogs_replace(app_dialogs_t *stack, const dialog_t *old, dialog_t *dialog)
{
   int i;

   for (i = 0; i < stack->count; i++)
      if (stack->dialogs[i] == old)
         stack->dialogs[i] = dialog;
}

/* Only the one that is above all others */
void app_dialogs_close(app_dialogs_t *stack)
{
   if (!stack->count)
      return;
   stack->count--;
   stack->app->display.is_pending = true;
}

void app_dialogs_show(app_dialogs_t *stack)
{
   while (stack->count)
      dialog_close(dialogs_top(stack));
   video_clear(&stack->app->display.video);
   dialog_open(stack->base(stack));
   reset(stack);
}

bool app_dialogs_can_resize(app_dialogs_t *stack)
{
   return stack->count == 1;
}

/* -- Drawing ----------------------------------------------------------------- */

bool app_dialogs_update(app_dialogs_t *stack)
{
   if (stack->count)
      dialog_tick(dialogs_top(stack));
   /* That may have closed it. */
   return stack->count && gui_needs_redraw(&dialogs_top(stack)->object);
}

void app_dialogs_draw(app_dialogs_t *stack, bool all)
{
   int i;

   if (!stack->count)
      return;
   for (i = 0; i < stack->count; i++)
      if (all || gui_needs_redraw(&stack->dialogs[i]->object))
         dialog_redraw(stack->dialogs[i], all);
   app_dialogs_render(stack);
}

void app_dialogs_render(app_dialogs_t *stack)
{
   int i;

   if (!stack->count)
      return;
   /* Those of the emulation are above its picture. */
   if (!event_handler_has_picture(&stack->app->events))
      video_clear(&stack->app->display.video);
   for (i = 0; i < stack->count; i++)
      dialog_render(stack->dialogs[i]);
}

/* -- What happens to the one above all others ---------------------------------- */

static void send_mouse_down(dialog_t *dialog, int x, int y, enum mouse_button button, int clicks)
{
   if (dialog->ops->mouse_down)
      dialog->ops->mouse_down(dialog, x, y, button, clicks);
   else
      dialog_default_mouse_down(dialog, x, y, button, clicks);
}

static void send_joy_down(dialog_t *dialog, int stick, int button, bool is_long)
{
   if (dialog->ops->joy_down)
      dialog->ops->joy_down(dialog, stick, button, is_long);
   else
      dialog_default_joy_down(dialog, stick, button, is_long);
}

static void send_axis(dialog_t *dialog, int stick, int axis, int dir, int button)
{
   if (dialog->ops->joy_axis)
      dialog->ops->joy_axis(dialog, stick, axis, dir, button);
   else
      dialog_default_joy_axis(dialog, stick, axis, dir, button);
}

static void send_hat(dialog_t *dialog, int stick, int hat, int dir, int button)
{
   if (dialog->ops->joy_hat)
      dialog->ops->joy_hat(dialog, stick, hat, dir, button);
   else
      dialog_default_joy_hat(dialog, stick, hat, dir, button);
}

/* What is held is sent again, to the dialog that was there before. */
void app_dialogs_time(app_dialogs_t *stack, uint64_t time)
{
   dialog_t *dialog = dialogs_top(stack);
   uint64_t next;

   if (!dialog)
      return;
   stack->time = time / 1000;
   next        = stack->time + repeat_interval(stack);

   if (stack->button != MOUSE_BUTTON_NONE && stack->button_time < stack->time)
   {
      send_mouse_down(dialog, stack->button_x - dialog->object.x,
            stack->button_y - dialog->object.y, stack->button, 1);
      stack->button_time = next;
   }
   if (stack->joy_stick != -1 && stack->joy_time < stack->time)
   {
      send_joy_down(dialog, stack->joy_stick, stack->joy_button, false);
      stack->joy_time = next;
   }
   if (stack->joy_stick != -1 && stack->joy_long_time < stack->time)
   {
      stack->ignore_joy_up = true;
      send_joy_down(dialog, stack->joy_stick, stack->joy_button, true);
      stack->joy_time      = stack->time + NO_REPEAT;
      stack->joy_long_time = stack->time + NO_REPEAT;
   }
   if (stack->axis_stick != -1 && stack->axis_time < stack->time)
   {
      send_axis(dialog, stack->axis_stick, stack->axis, stack->axis_dir,
            stack->joy_stick == stack->axis_stick ? stack->joy_button : JOY_NONE);
      stack->axis_time = next;
   }
   if (stack->hat_stick != -1 && stack->hat_time < stack->time)
   {
      send_hat(dialog, stack->hat_stick, stack->hat, stack->hat_dir, JOY_NONE);
      stack->hat_time = next;
   }
}

void app_dialogs_reload(app_dialogs_t *stack)
{
   dialog_t *dialog = dialogs_top(stack);

   if (dialog && dialog->ops->event)
      dialog->ops->event(dialog, EVENT_UIReload);
}

void app_dialogs_text(app_dialogs_t *stack, char text)
{
   dialog_t *dialog = dialogs_top(stack);

   if (!dialog)
      return;
   if (dialog->ops->text)
      dialog->ops->text(dialog, text);
   else
      dialog_default_text(dialog, text);
}

void app_dialogs_key(app_dialogs_t *stack, int key, int modifiers, bool is_pressed,
      bool is_repeated)
{
   dialog_t *dialog = dialogs_top(stack);

   if (!dialog)
      return;
   if (is_pressed)
   {
      if (dialog->ops->key_down)
         dialog->ops->key_down(dialog, key, modifiers, is_repeated);
      else
         dialog_default_key_down(dialog, key, modifiers, is_repeated);
   }
   else if (dialog->ops->key_up)
      dialog->ops->key_up(dialog, key, modifiers);
   else
      dialog_default_key_up(dialog, key, modifiers);
}

/* From the window to the dialog */
static void translate(const dialog_t *dialog, int *x, int *y)
{
   const video_surface_t *surface = &dialog->surface;

   *x = (*x - surface->dst.x) / (surface->dst.w / surface->src.w);
   *y = (*y - surface->dst.y) / (surface->dst.h / surface->src.h);
}

void app_dialogs_mouse_move(app_dialogs_t *stack, int x, int y)
{
   dialog_t *dialog = dialogs_top(stack);

   if (!dialog)
      return;
   translate(dialog, &x, &y);
   x -= dialog->object.x;
   y -= dialog->object.y;
   if (dialog->ops->mouse_moved)
      dialog->ops->mouse_moved(dialog, x, y);
   else
      dialog_default_mouse_moved(dialog, x, y);
}

static void press_button(app_dialogs_t *stack, dialog_t *dialog, enum mouse_button button,
      int x, int y)
{
   int dialog_x = x - dialog->object.x;
   int dialog_y = y - dialog->object.y;

   if (stack->clicks == 2)
   {
      stack->clicks     = 0;
      stack->click_x    = 0;
      stack->click_y    = 0;
      stack->click_time = 0;
   }
   if (button == MOUSE_BUTTON_MIDDLE)
   {
      /* The same as a double click */
      stack->clicks = 2;
      button        = MOUSE_BUTTON_LEFT;
   }
   else if (stack->clicks && abs(stack->click_x - x) < 3 && abs(stack->click_y - y) < 3 &&
         stack->time < stack->click_time + settings_get_int(&stack->app->settings, "mdouble"))
      stack->clicks++;
   else
   {
      stack->clicks  = 1;
      stack->click_x = x;
      stack->click_y = y;
   }
   stack->click_time = stack->time;

   if (dialog->ops->mouse_repeats ?
         dialog->ops->mouse_repeats(dialog, dialog_x, dialog_y, button) :
         dialog_default_mouse_repeats(dialog, dialog_x, dialog_y, button))
   {
      stack->button      = button;
      stack->button_x    = x;
      stack->button_y    = y;
      stack->button_time = stack->time + repeat_delay(stack);
   }
   else
      stack->button = MOUSE_BUTTON_NONE;
   send_mouse_down(dialog, dialog_x, dialog_y, button, stack->clicks);
}

void app_dialogs_mouse_button(app_dialogs_t *stack, enum mouse_button button, bool is_pressed,
      int x, int y)
{
   dialog_t *dialog = dialogs_top(stack);
   int dialog_x;
   int dialog_y;

   if (!dialog)
      return;
   translate(dialog, &x, &y);
   dialog_x = x - dialog->object.x;
   dialog_y = y - dialog->object.y;
   switch (button)
   {
      case MOUSE_BUTTON_LEFT:
      case MOUSE_BUTTON_RIGHT:
      case MOUSE_BUTTON_MIDDLE:
         if (is_pressed)
         {
            press_button(stack, dialog, button, x, y);
            break;
         }
         /* That may close the dialog. */
         if (dialog->ops->mouse_up)
            dialog->ops->mouse_up(dialog, dialog_x, dialog_y, button, stack->clicks);
         else
            dialog_default_mouse_up(dialog, dialog_x, dialog_y, button, stack->clicks);
         if (button == stack->button)
            stack->button = MOUSE_BUTTON_NONE;
         break;
      case MOUSE_WHEEL_UP:
      case MOUSE_WHEEL_DOWN:
         if (dialog->ops->mouse_wheel)
            dialog->ops->mouse_wheel(dialog, dialog_x, dialog_y,
                  button == MOUSE_WHEEL_UP ? -1 : 1);
         else
            dialog_default_mouse_wheel(dialog, dialog_x, dialog_y,
                  button == MOUSE_WHEEL_UP ? -1 : 1);
         break;
      default:
         break;
   }
}

void app_dialogs_button(app_dialogs_t *stack, int stick, int button, bool is_pressed)
{
   dialog_t *dialog = dialogs_top(stack);

   if (!dialog)
      return;
   if (is_pressed)
   {
      /* Not while it is held back for a very long time */
      if (stack->joy_time < stack->time || stack->joy_time + repeat_delay(stack) > stack->time)
      {
         stack->joy_stick     = stick;
         stack->joy_button    = button;
         stack->joy_time      = first_repeat(stack, dialog);
         stack->joy_long_time = stack->time + LONG_PRESS_DELAY;
         send_joy_down(dialog, stick, button, false);
      }
   }
   else
   {
      if (stick == stack->joy_stick)
      {
         stack->joy_stick     = -1;
         stack->joy_button    = -1;
         stack->joy_time      = 0;
         stack->joy_long_time = 0;
      }
      if (!stack->ignore_joy_up)
      {
         if (dialog->ops->joy_up)
            dialog->ops->joy_up(dialog, stick, button);
         else
            dialog_default_joy_up(dialog, stick, button);
      }
   }
   stack->ignore_joy_up = false;
}

/* With an axis or a hat, a button is something else than on its own. */
static void hold_back_button(app_dialogs_t *stack)
{
   stack->joy_time      = stack->time + NO_REPEAT;
   stack->joy_long_time = stack->time + NO_REPEAT;
}

void app_dialogs_axis(app_dialogs_t *stack, int stick, int axis, int dir, int button)
{
   dialog_t *dialog = dialogs_top(stack);

   if (!dialog)
      return;
   hold_back_button(stack);
   if (stack->axis_stick == stick && dir == JOY_DIR_NONE)
   {
      stack->axis_stick = -1;
      stack->axis       = JOY_NONE;
      stack->axis_time  = 0;
   }
   else if (dir != JOY_DIR_NONE && stack->axis_time < stack->time)
   {
      stack->axis_stick = stick;
      stack->axis       = axis;
      stack->axis_dir   = dir;
      stack->axis_time  = first_repeat(stack, dialog);
   }
   if (dir != JOY_DIR_NONE)
      stack->ignore_joy_up = true;
   send_axis(dialog, stick, axis, dir, button);
}

void app_dialogs_hat(app_dialogs_t *stack, int stick, int hat, int dir, int button)
{
   dialog_t *dialog = dialogs_top(stack);

   if (!dialog)
      return;
   hold_back_button(stack);
   if (stack->hat_stick == stick && dir == JOY_HAT_CENTER)
   {
      stack->hat_stick = -1;
      stack->hat       = JOY_NONE;
      stack->hat_time  = 0;
   }
   else if (dir != JOY_HAT_CENTER && stack->hat_time < stack->time)
   {
      stack->hat_stick = stick;
      stack->hat       = hat;
      stack->hat_dir   = dir;
      stack->hat_time  = first_repeat(stack, dialog);
   }
   send_hat(dialog, stick, hat, dir, button);
}
