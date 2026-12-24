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

#include "repository/KeyValueRepositoryJsonFile.hxx"
#include "Logger.hxx"
#include "jsonDefinitions.hxx"

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
KeyValueRepositoryJsonFile::KeyValueRepositoryJsonFile(const FSNode& node)
  : KeyValueRepositoryFile<KeyValueRepositoryJsonFile>(node)
{
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
KVRMap KeyValueRepositoryJsonFile::load(istream& in)
{
  return fromJson(string{std::istreambuf_iterator<char>(in), {}});
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
KVRMap KeyValueRepositoryJsonFile::fromJson(string_view text)
{
  KVRMap map;
  rjson_span_t root;

  if(!json_read(text.data(), text.size(), &root))
  {
    Logger::error("KeyValueRepositoryJsonFile: error during deserialization");
    return map;
  }
  if(root.type != RJSON_OBJECT)
  {
    Logger::error("KeyValueRepositoryJsonFile: not an object");
    return map;
  }

  json_walk members;
  rjson_span_t name, value;
  json_walk_start(&members, &root);
  while(json_walk_next(&members, &name, &value))
  {
    string key, data;
    jsonGet(name, key);

    if(!jsonGet(value, data))
    {
      // Anything but a string is kept as compact JSON
      JsonText json(0);
      json_write_value(&json.writer(), &value);
      data = json.take();
    }
    map[key] = std::move(data);
  }
  return map;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
bool KeyValueRepositoryJsonFile::save(ostream& out, const KVRMap& values)
{
  out << toJson(values);
  return true;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
string KeyValueRepositoryJsonFile::toJson(const KVRMap& values)
{
  JsonText json;
  json_writer& out = json.writer();

  json_write_open(&out, '{');
  for(const auto& [key, value] : values)
  {
    const string& data = value.toString();
    rjson_span_t parsed;

    jsonName(out, key);
    if(json_read(data.data(), data.size(), &parsed))
      json_write_value(&out, &parsed);
    else
      jsonWrite(out, data);
  }
  json_write_close(&out, '}');

  return json.take();
}
