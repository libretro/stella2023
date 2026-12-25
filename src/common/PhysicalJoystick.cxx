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

#include "bspf.hxx"
#include "PhysicalJoystick.hxx"
#include "jsonDefinitions.hxx"
#include "logger.h"

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void PhysicalJoystick::initialize(int index, string_view desc,
            int axes, int buttons, int hats, int /*balls*/)
{
  ID = index;
  name = desc;

  numAxes    = axes;
  numButtons = buttons;
  numHats    = hats;
  axisLastValue.resize(numAxes, 0);
  buttonLast.resize(numButtons, JOY_CTRL_NONE);

  // Erase the mappings
  eraseMap(EventMode::kMenuMode);
  eraseMap(EventMode::kJoystickMode);
  eraseMap(EventMode::kPaddlesMode);
  eraseMap(EventMode::kKeyboardMode);
  eraseMap(EventMode::kDrivingMode);
  eraseMap(EventMode::kCommonMode);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void PhysicalJoystick::getMap(json_writer& out) const
{
  json_write_open(&out, '{');

  // In alphabetical order
  for(const auto& mode: {
    EventMode::kCommonMode, EventMode::kDrivingMode, EventMode::kJoystickMode,
    EventMode::kKeyboardMode, EventMode::kMenuMode, EventMode::kPaddlesMode
  })
  {
    jsonName(out, jsonEnumName(mode));
    joyMap.saveMapping(out, mode);
  }
  jsonName(out, "name");  jsonWrite(out, name);
  jsonName(out, "port");  jsonWrite(out, getName(port));

  json_write_close(&out, '}');
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
bool PhysicalJoystick::setMap(const rjson_span& map)
{
  int i = 0;
  json_walk members;
  rjson_span_t key, value;

  json_walk_start(&members, &map);
  if(map.type == RJSON_OBJECT)
    while(json_walk_next(&members, &key, &value))
    {
      if(json_equal(&key, "name"))
        continue;
      if(json_equal(&key, "port"))
      {
        string portName;
        jsonGet(value, portName);
        port = getPort(portName);
        continue;
      }

      EventMode mode{};
      jsonGet(key, mode);
      joyMap.loadMapping(value, mode);
      i++;
    }

  if(i != 6)
  {
    string stickName;
    const bool named = json_find(&map, "name", &value) && jsonGet(value, stickName);
    logger_error(("invalid controller mappings found for " +
      (named ? "stick " + stickName : "unknown stick")).c_str());

    return false;
  }

  return true;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void PhysicalJoystick::convertLegacyMapping(json_writer& out,
                                            string_view mapping, string_view name)
{
  // In alphabetical order
  static constexpr std::array MODES = {
    EventMode::kCommonMode, EventMode::kCompuMateMode, EventMode::kDrivingMode,
    EventMode::kEditMode, EventMode::kEmulationMode, EventMode::kJoystickMode,
    EventMode::kKeyboardMode, EventMode::kMenuMode, EventMode::kPaddlesMode,
    EventMode::kPromptMode
  };
  istringstream buf(string{mapping});  // TODO: fixed in C++20
  string map;
  std::array<string, MODES.size()> lists;
  std::array<bool, MODES.size()> present{};

  // Skip joystick name
  getline(buf, map, MODE_DELIM);

  while (getline(buf, map, MODE_DELIM))
  {
    int mode{0};

    // Get event mode
    std::replace(map.begin(), map.end(), '|', ' ');
    istringstream modeBuf(map);
    modeBuf >> mode;

    // Remove leading "<mode>|" string
    map.erase(0, 2);

    for(size_t i = 0; i < MODES.size(); ++i)
      if(MODES[i] == static_cast<EventMode>(mode))
      {
        lists[i] = std::move(map);
        present[i] = true;
      }
  }

  json_write_open(&out, '{');
  for(size_t i = 0; i < MODES.size(); ++i)
    if(present[i])
    {
      jsonName(out, jsonEnumName(MODES[i]));
      JoyMap::convertLegacyMapping(out, std::move(lists[i]));
    }
  jsonName(out, "name");  jsonWrite(out, name);
  json_write_close(&out, '}');
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void PhysicalJoystick::eraseMap(EventMode mode)
{
  joyMap.eraseMode(mode);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void PhysicalJoystick::eraseEvent(Event::Type event, EventMode mode)
{
  joyMap.eraseEvent(event, mode);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
string PhysicalJoystick::about() const
{
  ostringstream buf;

  buf << "'" << name << "' in ";
  switch(port)
  {
    case Port::LEFT:
      buf << "left";
      break;
    case Port::RIGHT:
      buf << "right";
      break;
    default:
      buf << "auto";
      break;
  }
  buf << " port with: "
    << numAxes << " axes, " << numButtons << " buttons, "
    << numHats << " hats";

  return buf.str();
}
