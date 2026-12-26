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

#include "EventHandler.hxx"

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
    combo_map_save(&myCore.combos, &myApp->settings);
  }
}
