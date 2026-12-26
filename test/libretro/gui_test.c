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
/*
  Checks the dialogs and their widgets: the order of the focus, tabs, what is sent
  when something is clicked or held, tips and help, typing and what can be undone,
  menus and lists. The video, the settings, the clipboard and the mappings are
  replaced by functions of this file.

  Build and run, from the top of the tree:

    cc -std=c89 -D_GNU_SOURCE -DGUI_SUPPORT \
       -Isrc/gui -Isrc/emucore -Isrc/emucore/tia -Isrc/common \
       -Isrc/common/tv_filters -Isrc/lib/sqlite -Ilibretro-common/include \
       test/libretro/gui_test.c src/gui/gui_widget.c src/gui/widgets.c \
       src/gui/gui_dialog.c src/gui/dialogs.c src/gui/tip.c src/gui/fonts.c \
       src/gui/icons.c src/gui/menu.c src/gui/edit.c src/gui/lists.c \
       src/common/surface.c libretro-common/string/stdstring.c \
       libretro-common/encodings/encoding_utf.c \
       libretro-common/compat/compat_strl.c \
       libretro-common/compat/compat_strcasestr.c \
       -o gui_test && ./gui_test
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <compat/strl.h>

#include "event_source_sdl.h"
#include "gui_dialog.h"
#include "lists.h"
#include "platform_sdl.h"

static int failures;
static int num_shown;         /* surfaces that were rendered */
static const char *first_keys  = "";
static const char *second_keys = "";
static char opened_url[256];

#define CHECK(condition) \
   do { \
      if (!(condition)) \
      { \
         printf("FAILED line %d: %s\n", __LINE__, #condition); \
         failures++; \
      } \
   } while (0)

/* -- What isn't part of the test -------------------------------------------- */

bool video_surface_init(video_surface_t *surface, video_t *video, int width, int height,
      enum video_scaling scaling)
{
   memset(surface, 0, sizeof(*surface));
   surface->video   = video;
   surface->scaling = scaling;
   surface->src.w   = width;
   surface->src.h   = height;
   surface->dst     = surface->src;
   return surface_init(&surface->image, width, height);
}

void video_surface_free(video_surface_t *surface)
{
   surface_free(&surface->image);
}

bool video_surface_resize(video_surface_t *surface, int width, int height)
{
   surface_free(&surface->image);
   return surface_init(&surface->image, width, height);
}

bool video_surface_render(video_surface_t *surface)
{
   (void)surface;
   num_shown++;
   return true;
}

void video_clear(video_t *video)
{
   (void)video;
}

int display_get_scale(const display_t *display)
{
   (void)display;
   return 1;
}

void display_say_at(display_t *display, const char *text, enum message_position position,
      bool is_forced)
{
   (void)display;
   (void)position;
   (void)is_forced;
   printf("%s\n", text);
}

int settings_get_int(const settings_t *settings, const char *key)
{
   (void)settings;
   if (!strcmp(key, "ctrldelay"))
      return 400;
   if (!strcmp(key, "ctrlrate"))
      return 20;
   if (!strcmp(key, "mdouble"))
      return 500;
   return !strcmp(key, "mwheel") ? 4 : 0;
}

bool settings_get_bool(const settings_t *settings, const char *key)
{
   (void)settings;
   (void)key;
   return false;
}

/* The number of a key is that of its event here. */
int keyboard_find_event(const keyboard_input_t *keyboard, int mode, int key, int modifiers)
{
   (void)keyboard;
   (void)mode;
   (void)modifiers;
   return key;
}

void keyboard_describe(const keyboard_input_t *keyboard, int event, int mode, char *text,
      size_t size)
{
   (void)keyboard;
   (void)mode;
   strlcpy(text, event == 1000 ? first_keys : event == 1001 ? second_keys : "", size);
}

int joysticks_find_event(const joystick_input_t *joysticks, int mode, int stick, int button,
      int axis, int dir, int hat, int hat_dir)
{
   (void)joysticks;
   (void)mode;
   (void)stick;
   (void)button;
   (void)hat;
   (void)hat_dir;
   return axis != JOY_NONE && dir != JOY_DIR_NONE ? EVENT_UIDown : EVENT_NoType;
}

bool platform_can_open_url(void)
{
   return true;
}

bool platform_open_url(const char *url)
{
   strlcpy(opened_url, url, sizeof(opened_url));
   return true;
}

static char clipboard[256];

void event_source_copy_text(const char *text)
{
   strlcpy(clipboard, text, sizeof(clipboard));
}

char *event_source_paste_text(void)
{
   char *text = (char*)malloc(sizeof(clipboard));

   if (text)
      strcpy(text, clipboard);
   return text;
}

void event_source_free_text(char *text)
{
   free(text);
}

/* -- A dialog --------------------------------------------------------------- */

static app_t app;
static app_dialogs_t stack;
static dialog_t *base;
static int last_cmd;
static int last_data;
static int num_commands;

static dialog_t *get_base(app_dialogs_t *dialogs)
{
   (void)dialogs;
   return base;
}

static void on_command(dialog_t *dialog, int cmd, int data, int id)
{
   last_cmd  = cmd;
   last_data = data;
   num_commands++;
   dialog_default_command(dialog, cmd, data, id);
}

static const dialog_ops_t test_ops =
{
   NULL, NULL, NULL, NULL, NULL, NULL, on_command, NULL, NULL,
   NULL, NULL, NULL, NULL,
   NULL, NULL, NULL, NULL, NULL,
   NULL, NULL, NULL, NULL, NULL
};

static const font_desc_t *font;

static void begin(void)
{
   base         = (dialog_t*)dialog_new(&stack, sizeof(*base), &test_ops, font, "Test", 0, 0,
         400, 300);
   num_commands = 0;
   last_cmd     = 0;
}

static void end(void)
{
   if (base->is_visible)
      dialog_close(base);
   dialog_free(base);
   CHECK(!stack.count);
}

/* From the dialog to the window */
static void move_mouse(int x, int y)
{
   app_dialogs_mouse_move(&stack, x + base->surface.dst.x, y + base->surface.dst.y);
}

static void use_button(enum mouse_button button, bool is_pressed, int x, int y)
{
   app_dialogs_mouse_button(&stack, button, is_pressed, x + base->surface.dst.x,
         y + base->surface.dst.y);
}

/* 'x' and 'y' are within the widget. */
static void click(const widget_t *widget, int x, int y)
{
   x += gui_abs_x(&widget->object);
   y += gui_abs_y(&widget->object);
   move_mouse(x, y);
   use_button(MOUSE_BUTTON_LEFT, true, x, y);
   use_button(MOUSE_BUTTON_LEFT, false, x, y);
}

static void press(int event)
{
   app_dialogs_key(&stack, event, 0, true, false);
   app_dialogs_key(&stack, event, 0, false, false);
}

/* -- The tests -------------------------------------------------------------- */

static void test_texts(void)
{
   text_widget_t *text;

   begin();
   text = text_widget_new(&base->object, font, 10, 50, -1, 0, "See www.example.com/a (b)",
         TEXT_LEFT, 0);
   CHECK(text->widget.object.w == 25 * font->maxwidth);
   CHECK(text_widget_set_url(text, "", "", ""));
   CHECK(!strcmp(text->url, "www.example.com/a"));
   CHECK(text->link_start == 4 && text->link_length == 17);
   CHECK(text->command == TEXT_OPEN_URL);

   text_widget_set(text, "%% and %%, HERE");
   CHECK(text_widget_set_url(text, "http://x", "here", "%%"));
   CHECK(!strcmp(text->text, "here and here, HERE"));
   CHECK(text->link_start == 0 && !strcmp(text->url, "http://x"));

   text_widget_set(text, "nothing");
   CHECK(!text_widget_set_url(text, "", "", ""));
   CHECK(text->link_start == TEXT_NO_LINK && !text->command);
   end();
}

static void test_focus(void)
{
   widget_list_t list = { NULL, 0, 0 };
   checkbox_t *boxes[3];
   button_t *button;
   int i;

   begin();
   for (i = 0; i < 3; i++)
   {
      boxes[i] = checkbox_new(&base->object, font, 10, 40 + 30 * i, "Box", 100 + i);
      widget_list_add(&list, &boxes[i]->button.text.widget);
   }
   widget_enable(list.items[1], false);
   button = button_new(&base->object, font, 10, 200, 60, 20, "Go", 200, false);
   widget_list_add(&list, &button->text.widget);
   dialog_add_ok_cancel(base, &list, font, "OK", "Cancel", true, 0);
   dialog_add_focus_list(base, &list);

   app_dialogs_show(&stack);
   CHECK(base->is_visible && stack.count == 1);
   app_dialogs_draw(&stack, true);
   CHECK(base->focused == list.items[0]);
   /* That one is highlighted next. */
   app_dialogs_draw(&stack, false);
   CHECK(!gui_needs_redraw(&base->object));

   /* Those which are disabled are left out, and it goes around. */
   press(EVENT_UINavNext);
   CHECK(base->focused == list.items[2]);
   press(EVENT_UINavPrev);
   press(EVENT_UINavPrev);
   CHECK(base->focused == base->cancel_button);
   CHECK(gui_needs_redraw(&base->object));

   click(list.items[2], 5, 5);
   CHECK(boxes[2]->is_checked && last_cmd == 102 && last_data == 1);
   CHECK(base->focused == list.items[2]);
   press(EVENT_UISelect);
   CHECK(!boxes[2]->is_checked && last_data == 0);
   num_commands = 0;
   click(list.items[1], 5, 5);
   CHECK(!boxes[1]->is_checked && !num_commands);

   /* It only counts if the button is let go inside. */
   use_button(MOUSE_BUTTON_LEFT, true, 20, 205);
   use_button(MOUSE_BUTTON_LEFT, false, 200, 205);
   CHECK(!num_commands);
   click(&button->text.widget, 5, 5);
   CHECK(num_commands == 1 && last_cmd == 200);

   press(EVENT_UIOK);
   CHECK(last_cmd == GUI_COMMAND_OK && base->is_visible);
   press(EVENT_UICancel);
   CHECK(last_cmd == GUI_COMMAND_CLOSE && !base->is_visible && !stack.count);
   widget_list_free(&list);
   end();
}

static void test_radios(void)
{
   radio_group_t *group = radio_group_new();
   radio_t *radios[3];
   int i;

   begin();
   for (i = 0; i < 3; i++)
      radios[i] = radio_new(&base->object, font, 10, 40 + 30 * i, "One", group, 300 + i);
   app_dialogs_show(&stack);
   CHECK(radios[0]->checkbox.is_checked && !radios[1]->checkbox.is_checked);
   click(&radios[2]->checkbox.button.text.widget, 5, 5);
   CHECK(group->selected == 2 && radios[2]->checkbox.is_checked);
   CHECK(!radios[0]->checkbox.is_checked);
   CHECK(num_commands == 1 && last_cmd == 302);
   /* It can't be turned off. */
   click(&radios[2]->checkbox.button.text.widget, 5, 5);
   CHECK(radios[2]->checkbox.is_checked && num_commands == 1);
   radio_group_select(group, 1);
   CHECK(radios[1]->checkbox.is_checked && !radios[2]->checkbox.is_checked);
   end();
}

static void test_slider(void)
{
   slider_t *slider;
   widget_t *widget;

   begin();
   slider = slider_new(&base->object, font, 10, 50, 104, 20, "Size", 40, 400, 50, "%", 0, true);
   widget = &slider->button.text.widget;
   slider_set_step(slider, 5);
   dialog_add_focus(base, widget);
   app_dialogs_show(&stack);
   CHECK(slider_value(slider) == 0);

   /* One that was never set begins at the lowest value. */
   press(EVENT_UIUp);
   CHECK(slider->value == 5 && last_cmd == 400 && last_data == 5);
   CHECK(!strcmp(slider->value_text, "+5"));
   press(EVENT_UIEnd);
   press(EVENT_UIUp);
   CHECK(slider->value == 100);
   move_mouse(60, 55);
   use_button(MOUSE_WHEEL_UP, true, 60, 55);
   CHECK(slider->value == 100);
   use_button(MOUSE_WHEEL_DOWN, true, 60, 55);
   CHECK(slider->value == 95);

   use_button(MOUSE_BUTTON_LEFT, true, 10 + 40 + 52, 55);
   CHECK(slider->value == 50);
   move_mouse(10 + 40 + 27, 100);
   CHECK(slider->value == 25);
   use_button(MOUSE_BUTTON_LEFT, false, 10, 100);
   move_mouse(10 + 40 + 80, 55);
   CHECK(slider->value == 25);
   app_dialogs_draw(&stack, false);
   end();
}

static void test_scroll_bar(void)
{
   scroll_bar_t *bar;

   begin();
   bar           = scroll_bar_new(&base->object, font, 100, 50, 15, 136);
   bar->count    = 110;
   bar->per_page = 10;
   scroll_bar_update(bar);
   app_dialogs_show(&stack);
   CHECK(bar->slider_h == 18 && bar->slider_y == 18);

   app_dialogs_time(&stack, 1000000);
   move_mouse(105, 50 + 130);
   use_button(MOUSE_BUTTON_LEFT, true, 105, 50 + 130);
   CHECK(bar->pos == 1 && last_cmd == GUI_COMMAND_SET_POSITION && last_data == 1);
   /* It goes on after a while, as long as the button is held. */
   app_dialogs_time(&stack, 1300000);
   CHECK(bar->pos == 1);
   app_dialogs_time(&stack, 1401000);
   CHECK(bar->pos == 2);
   app_dialogs_time(&stack, 1440000);
   CHECK(bar->pos == 2);
   app_dialogs_time(&stack, 1452000);
   CHECK(bar->pos == 3);
   use_button(MOUSE_BUTTON_LEFT, false, 105, 50 + 130);
   app_dialogs_time(&stack, 3000000);
   CHECK(bar->pos == 3);

   /* A page less than what is below the slider */
   click(&bar->widget, 5, 100);
   CHECK(bar->pos == 12);
   use_button(MOUSE_WHEEL_DOWN, true, 105, 100);
   CHECK(bar->pos == 16);
   use_button(MOUSE_BUTTON_LEFT, true, 105, 50 + bar->slider_y + 2);
   move_mouse(105, 1000);
   CHECK(bar->pos == 100);
   move_mouse(105, 0);
   CHECK(bar->pos == 0);
   use_button(MOUSE_BUTTON_LEFT, false, 105, 0);
   app_dialogs_draw(&stack, false);
   end();
}

static void test_tabs(void)
{
   widget_list_t list = { NULL, 0, 0 };
   checkbox_t *boxes[3];
   tabs_t *tabs;
   int i;

   begin();
   tabs = tabs_new(&base->object, font, 0, 30, 400, 200);
   dialog_add_tabs(base, tabs);
   for (i = 0; i < 3; i++)
   {
      int tab = tabs_add(tabs, i == 1 ? "Second" : "Tab", TAB_AUTO_WIDTH);

      CHECK(tab == i);
      boxes[i] = checkbox_new(&tabs->widget.object, font, 10, 10, "In a tab", 500 + i);
      widget_list_clear(&list);
      widget_list_add(&list, &boxes[i]->button.text.widget);
      dialog_add_tab_focus_list(base, &list, tabs, tab);
   }
   gui_set_help(&tabs_get_parent(tabs, 1)->object, GUI_HELP_DOCS, "Second");
   gui_set_help(&base->object, GUI_HELP_URL, "http://all");
   tabs_activate(tabs, 0, false);
   tabs->tabs[2].is_disabled = true;
   app_dialogs_show(&stack);
   app_dialogs_draw(&stack, true);
   CHECK(base->focused == &boxes[0]->button.text.widget);
   CHECK(gui_abs_y(&boxes[0]->button.text.widget.object) == 30 + tabs->tab_height + 10);

   press(EVENT_UIHelp);
   CHECK(!strcmp(opened_url, "http://all"));
   press(EVENT_UITabNext);
   CHECK(tabs->active == 1 && base->focused == &boxes[1]->button.text.widget);
   CHECK(last_cmd == TABS_CHANGED && last_data == 1);
   press(EVENT_UIHelp);
   CHECK(!strcmp(opened_url, "https://stella-emu.github.io/docs/index.html#Second"));
   /* A widget of another tab isn't there. */
   click(&boxes[0]->button.text.widget, 5, 5);
   CHECK(!boxes[0]->is_checked && boxes[1]->is_checked);

   press(EVENT_UITabNext);
   CHECK(tabs->active == 0);
   click(&tabs->widget, tabs->tabs[0].width + 5, 5);
   CHECK(tabs->active == 1);
   click(&tabs->widget, tabs->tabs[0].width + tabs->tabs[1].width + 10, 5);
   CHECK(tabs->active == 1);
   tabs_cycle(tabs, -1);
   CHECK(tabs->active == 0);
   widget_list_free(&list);
   end();
}

static void test_tips(void)
{
   button_t *button;
   char text[TIP_SIZE];
   int i;

   begin();
   button      = button_new(&base->object, font, 10, 50, 60, 20, "Go", 600, false);
   first_keys  = "Ctrl-Shift-A";
   second_keys = "Ctrl-A";
   widget_set_tip(&button->text.widget, "What it does", 1000, 1001, 0);
   widget_get_tip(&button->text.widget, 0, 0, text, sizeof(text));
   CHECK(!strcmp(text, "What it does (Ctrl[-Shift]-A)"));
   second_keys = "B";
   widget_get_tip(&button->text.widget, 0, 0, text, sizeof(text));
   CHECK(!strcmp(text, "What it does (Ctrl-Shift-A, B)"));
   widget_set_tip(&button->text.widget, "", 1001, EVENT_NoType, 0);
   widget_get_tip(&button->text.widget, 0, 0, text, sizeof(text));
   CHECK(!strcmp(text, "(B)"));

   app_dialogs_show(&stack);
   move_mouse(20, 60);
   for (i = 0; i < 44; i++)
      app_dialogs_update(&stack);
   CHECK(!base->tip.is_shown);
   app_dialogs_update(&stack);
   CHECK(base->tip.is_shown);
   num_shown = 0;
   app_dialogs_render(&stack);
   CHECK(num_shown == 2);
   press(EVENT_NoType);
   CHECK(!base->tip.is_shown);
   end();
}

static void test_joystick(void)
{
   slider_t *slider;
   dialog_t *second;

   begin();
   slider = slider_new(&base->object, font, 10, 50, 104, 20, "", 0, 0, 0, "", 0, false);
   slider_set(slider, 100);
   dialog_add_focus(base, &slider->button.text.widget);
   app_dialogs_show(&stack);
   app_dialogs_time(&stack, 5000000);
   app_dialogs_axis(&stack, 0, 1, JOY_DIR_POS, JOY_NONE);
   CHECK(slider->value == 99);
   app_dialogs_time(&stack, 5401000);
   CHECK(slider->value == 98);
   app_dialogs_axis(&stack, 0, 1, JOY_DIR_NONE, JOY_NONE);
   app_dialogs_time(&stack, 7000000);
   CHECK(slider->value == 98);

   /* Only the one above all others is told, and the one below is darker. */
   second = (dialog_t*)dialog_new(&stack, sizeof(*second), &test_ops, font, "", 0, 0, 50, 50);
   dialog_open(second);
   press(EVENT_UIDown);
   CHECK(slider->value == 98);
   num_shown = 0;
   app_dialogs_render(&stack);
   CHECK(num_shown == 3);
   second->has_no_shade = true;
   num_shown = 0;
   app_dialogs_render(&stack);
   CHECK(num_shown == 2);
   dialog_close(second);
   dialog_free(second);
   press(EVENT_UIDown);
   CHECK(slider->value == 97);
   end();
}

static void type(const char *text)
{
   while (*text)
      app_dialogs_text(&stack, *text++);
}

static void test_edit(void)
{
   edit_line_t *line;
   edit_t *edit;

   begin();
   line = edit_line_new(&base->object, font, 10, 50, 100, 15, "");
   edit = &line->edit;
   dialog_add_focus(base, &edit->widget);
   app_dialogs_show(&stack);
   edit_line_set(line, "one two", false);
   CHECK(edit->caret == 7 && !edit_is_changed(edit));

   type(" thr\"ee");
   CHECK(!strcmp(edit->text, "one two three") && last_cmd == EDIT_CHANGED);
   CHECK(edit_is_changed(edit));
   /* All that was typed is one change. */
   press(EVENT_Undo);
   CHECK(!strcmp(edit->text, "one two") && edit->caret == 7);
   press(EVENT_Redo);
   CHECK(!strcmp(edit->text, "one two three") && edit->caret == 13);
   CHECK(edit->scroll == 13 * font->maxwidth - 94);
   app_dialogs_draw(&stack, true);

   press(EVENT_MoveLeftWord);
   CHECK(edit->caret == 8 && !edit->selection);
   press(EVENT_SelectLeftWord);
   CHECK(edit->caret == 4 && edit->selection == 4);
   app_dialogs_draw(&stack, true);
   press(EVENT_Cut);
   CHECK(!strcmp(edit->text, "one three") && !strcmp(clipboard, "two "));
   press(EVENT_MoveEnd);
   strcpy(clipboard, "\"\"a\"b");
   press(EVENT_Paste);
   CHECK(!strcmp(edit->text, "one three_a_b"));
   press(EVENT_DeleteHome);
   CHECK(!edit->length && !edit->caret && !edit->scroll);
   press(EVENT_Undo);
   press(EVENT_Undo);
   press(EVENT_Undo);
   CHECK(!strcmp(edit->text, "one two three"));
   press(EVENT_SelectAll);
   type("x");
   CHECK(!strcmp(edit->text, "x"));

   edit->max_length = 3;
   type("yz!");
   CHECK(!strcmp(edit->text, "xyz"));
   press(EVENT_MoveHome);
   press(EVENT_Delete);
   CHECK(!strcmp(edit->text, "yz"));
   strcpy(clipboard, "1234");
   press(EVENT_Paste);
   CHECK(!strcmp(edit->text, "1yz"));
   press(EVENT_AbortEdit);
   CHECK(!strcmp(edit->text, "one") && last_cmd == EDIT_CANCELED);

   /* The word at the mouse */
   edit->max_length = 0;
   edit_line_set(line, "left right", false);
   edit->scroll     = 0;
   click(&edit->widget, 60, 5);
   click(&edit->widget, 60, 5);
   CHECK(edit->caret == 5 && edit->selection == 5);

   /* The menu of the right button */
   use_button(MOUSE_BUTTON_RIGHT, true, 20, 55);
   CHECK(stack.count == 2 && edit->menu->count == 3);
   press(EVENT_UIDown);
   press(EVENT_UISelect);
   CHECK(stack.count == 1 && !strcmp(clipboard, "right"));
   end();
}

static void test_popup(void)
{
   popup_t *popup;
   char name[24];
   char tag[24];
   int i;

   begin();
   popup = popup_new(&base->object, font, 10, 50, 100, 15, "Which", 0, 700);
   for (i = 0; i < 30; i++)
   {
      sprintf(name, "Item %d", i);
      sprintf(tag, "T%d", i);
      menu_add(popup->menu, name, tag);
   }
   dialog_add_focus(base, &popup->edit.widget);
   menu_select_tag(popup->menu, "none", "t2");
   popup_update(popup);
   app_dialogs_show(&stack);
   app_dialogs_draw(&stack, true);
   CHECK(!strcmp(popup->edit.text, "Item 2"));

   press(EVENT_UIDown);
   CHECK(last_cmd == 700 && last_data == 3 && !strcmp(popup->edit.text, "Item 3"));
   press(EVENT_UIHome);
   num_commands = 0;
   press(EVENT_UIUp);
   CHECK(!num_commands && popup->menu->selected == 0);

   /* There are too many of them to show them all. */
   press(EVENT_UISelect);
   CHECK(stack.count == 2 && popup->menu->rows == 16 && popup->menu->marked == 1);
   app_dialogs_draw(&stack, true);
   press(EVENT_UIPgDown);
   CHECK(popup->menu->first == 14);
   press(EVENT_UIPgDown);
   CHECK(popup->menu->marked == 16);
   press(EVENT_UIUp);
   press(EVENT_UISelect);
   CHECK(stack.count == 1 && last_cmd == 700 && last_data == 28);
   CHECK(!strcmp(menu_tag(popup->menu), "T28"));

   /* A click elsewhere changes nothing. */
   click(&popup->edit.widget, 50, 5);
   CHECK(stack.count == 2 && popup->menu->selected == 28);
   app_dialogs_mouse_button(&stack, MOUSE_BUTTON_LEFT, true, 1, 1);
   CHECK(stack.count == 1 && popup->menu->selected == 28);
   end();
}

static void test_lists(void)
{
   list_t *list;
   check_list_t *checks;
   int i;

   begin();
   list = list_new(&base->object, font, 10, 40, 150, 10 * font_line_height(font), true, true);
   for (i = 0; i < 40; i++)
      texts_add(&list->texts, i == 20 ? "wanted" : "other");
   dialog_add_focus(base, &list->edit.widget);
   list_update(list);
   app_dialogs_show(&stack);
   CHECK(list->rows == 10 && list->selected == 0);
   list_select_text(list, "wanted");
   CHECK(list->selected == 20 && list->first == 15 && list->bar->pos == 15);
   app_dialogs_draw(&stack, true);
   press(EVENT_UIPgDown);
   CHECK(list->selected == 29 && list->first == 20);
   CHECK(last_cmd == LIST_SELECTED && last_data == 29);
   click(&list->edit.widget, 5, 5);
   CHECK(list->selected == 20);
   use_button(MOUSE_WHEEL_DOWN, true, 20, 60);
   CHECK(list->first == 24 && list->selected == 20 && last_cmd == LIST_SCROLLED);

   press(EVENT_UISelect);
   type("!");
   app_dialogs_draw(&stack, true);
   press(EVENT_EndEdit);
   CHECK(!strcmp(texts_get(&list->texts, 20), "wanted!") && !list->edit.is_editing);
   press(EVENT_UISelect);
   type("?");
   press(EVENT_AbortEdit);
   CHECK(!strcmp(texts_get(&list->texts, 20), "wanted!") && !list->edit.is_editing);
   edit_set_editable(&list->edit, false, false);
   press(EVENT_UISelect);
   CHECK(last_cmd == LIST_ACTIVATED && last_data == 20);

   texts_clear(&list->texts);
   list_update(list);
   CHECK(list->selected == 0 && list->first == 0);
   press(EVENT_UIEnd);
   press(EVENT_UISelect);
   app_dialogs_draw(&stack, true);
   end();

   begin();
   checks = check_list_new(&base->object, font, 10, 40, 150, 5 * font_line_height(font));
   for (i = 0; i < 8; i++)
      check_list_add(checks, "check", i == 1);
   dialog_add_focus(base, &checks->list.edit.widget);
   check_list_update(checks);
   app_dialogs_show(&stack);
   app_dialogs_draw(&stack, true);
   CHECK(checks->boxes[1]->is_checked && !checks->boxes[0]->is_checked);
   click(&checks->boxes[0]->button.text.widget, 5, 5);
   CHECK(checks->is_checked[0] && last_cmd == LIST_CHECKED && last_data == 0);
   /* The box of the row, not that of the text */
   list_select(&checks->list, 7);
   app_dialogs_draw(&stack, true);
   press(EVENT_UISelect);
   CHECK(checks->is_checked[7] && last_data == 7);
   end();
}

static void test_fonts(void)
{
   int i;

   CHECK(font_by_name("medium") == &gui_fonts[FONT_STELLA_MEDIUM]);
   CHECK(font_by_name("large10") == font_by_name("large"));
   CHECK(font_by_name("?") == &gui_fonts[FONT_STELLA_16X32]);
   CHECK(font_for_info(font_by_name("medium")) == &gui_fonts[FONT_CONSOLE]);
   CHECK(font_for_info(font_by_name("large16")) == &gui_fonts[FONT_STELLA_12X24]);
   for (i = 0; i < FONT_COUNT; i++)
   {
      CHECK(gui_fonts[i].bits_size == (long)gui_fonts[i].size * gui_fonts[i].height);
      CHECK(gui_fonts[i].firstchar + gui_fonts[i].size == 127);
   }
}

int main(void)
{
   static uint32_t palette[UI_NUM_COLORS];

   surface_set_palette(palette);
   app.display.mode.width   = 960;
   app.display.mode.height  = 720;
   app.display.mode.image.w = 960;
   app.display.mode.image.h = 720;
   font                     = &gui_fonts[FONT_CONSOLE];
   dialogs_init(&stack, &app, get_base, NULL);

   test_fonts();
   test_texts();
   test_focus();
   test_radios();
   test_slider();
   test_scroll_bar();
   test_tabs();
   test_tips();
   test_joystick();
   test_edit();
   test_popup();
   test_lists();
   printf("%d failures\n", failures);
   return failures != 0;
}
