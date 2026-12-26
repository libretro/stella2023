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

#ifndef JSON_DEFINITIONS_HXX
#define JSON_DEFINITIONS_HXX

#include "json_text.h"

/**
  Read a string where a string is expected; false if it's anything else.
*/
inline bool jsonGet(const rjson_span_t& value, string& text)
{
  if(value.type != RJSON_STRING)
    return false;

  size_t len = 0;
  text.resize(value.length);
  const bool ok = json_get_string(&value, text.data(), &len) != 0;
  text.resize(ok ? len : 0);
  return ok;
}

/**
  Writes JSON directly into the string which is wanted in the end.
*/
class JsonText
{
  public:
    explicit JsonText(int indent = 2) {
      if(!json_write_start(&myWriter, append, &myText, indent))
        throw std::bad_alloc();
    }
    ~JsonText() { if(myWriter.out) json_write_finish(&myWriter); }

    json_writer& writer() { return myWriter; }

    // Finish writing, and hand over the text; may only be called once
    string take() {
      if(!json_write_finish(&myWriter))
        throw std::bad_alloc();
      return std::move(myText);
    }

  private:
    static int append(const void* buf, int len, void* user) {
      try
      {
        static_cast<string*>(user)->append(static_cast<const char*>(buf), len);
        return len;
      }
      catch(...) { return 0; }
    }

    string myText;
    json_writer myWriter{};

    // Following constructors and assignment operators not supported
    JsonText(const JsonText&) = delete;
    JsonText(JsonText&&) = delete;
    JsonText& operator=(const JsonText&) = delete;
    JsonText& operator=(JsonText&&) = delete;
};

inline void jsonWrite(json_writer& out, string_view text) {
  json_write_string(&out, text.data(), text.size());
}

inline void jsonName(json_writer& out, string_view name) {
  json_write_name(&out, name.data(), name.size());
}

#endif // JSON_DEFINITIONS_HXX
