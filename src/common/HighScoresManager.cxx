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

/*
 Formats (all optional):
   4,             ; score digits
   0,             ; trailing zeroes
   B,             ; score format (BCD, HEX)


   0,             ; invert score order

   B,             ; variation format (BCD, HEX)
   0,             ; zero-based variation
   "",            ; special label (5 chars)
   B,             ; special format (BCD, HEX)
   0,             ; zero-based special
 Addresses (in hex):
   n-times xx,    ; score info, high to low
   xx,            ; variation address (if more than 1 variation)
   xx             ; special address (if defined)

 TODO:
 - variation bits (Centipede)
 - score swaps (Asteroids)
 - special: one optional and named value extra per game (round, level...)
*/

#include <cmath>

#include "OSystem.hxx"
#include "PropsSet.hxx"
#include "system.h"
#include "Cart.hxx"
#include "Console.hxx"
#include "Launcher.hxx"
#include "Base.hxx"
#include "md5_text.h"

#include "jsonDefinitions.hxx"
#include "HighScoresManager.hxx"

using namespace BSPF;
using namespace std;
using namespace HSM;
using Common::Base;

namespace {
  // Keys of the highscore definition in the properties
  constexpr const char* VARIATIONS_COUNT = "variations_count";
  constexpr const char* VARIATIONS_ADDRESS = "variations_address";
  constexpr const char* VARIATIONS_BCD = "variations_bcd";
  constexpr const char* VARIATIONS_ZERO_BASED = "variations_zero_based";
  constexpr const char* SCORE_DIGITS = "score_digits";
  constexpr const char* SCORE_TRAILING_ZEROES = "score_trailing_zeroes";
  constexpr const char* SCORE_BCD = "score_bcd";
  constexpr const char* SCORE_INVERTED = "score_inverted";
  constexpr const char* SCORE_ADDRESSES = "score_addresses";
  constexpr const char* SPECIAL_LABEL = "special_label";
  constexpr const char* SPECIAL_ADDRESS = "special_address";
  constexpr const char* SPECIAL_BCD = "special_bcd";
  constexpr const char* SPECIAL_ZERO_BASED = "special_zero_based";
  constexpr const char* NOTES = "notes";

  // Keys of the saved high scores
  constexpr const char* DATA = "data";
  constexpr const char* VERSION = "version";
  constexpr const char* MD5_KEY = "md5";
  constexpr const char* VARIATION = "variation";
  constexpr const char* SCORES = "scores";
  constexpr const char* SCORE = "score";
  constexpr const char* SPECIAL = "special";
  constexpr const char* NAME = "name";
  constexpr const char* DATE = "date";
  constexpr const char* PROPCHECK = "propcheck";
  constexpr const char* CHECKSUM = "checksum";

  void writeAddress(json_writer& out, uInt16 addr)
  {
    jsonWrite(out, "0x" + Base::toString(addr, Base::Fmt::_16));
  }

  void writeBool(json_writer& out, const char* key, bool value, bool defVal)
  {
    if(value != defVal)
    {
      jsonName(out, key);
      json_write_bool(&out, value);
    }
  }

  void writeInt(json_writer& out, const char* key, Int32 value)
  {
    jsonName(out, key);
    json_write_int(&out, value);
  }

  bool hasString(const rjson_span_t& object, const char* key, string_view text)
  {
    rjson_span_t value;
    string found;
    return json_find(&object, key, &value) && jsonGet(value, found) && found == text;
  }
} // namespace

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
HighScoresManager::HighScoresManager(OSystem& osystem)
  : myOSystem{osystem}
{
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void HighScoresManager::setRepository(
    shared_ptr<CompositeKeyValueRepositoryAtomic> repo)
{
  myHighscoreRepository = std::move(repo);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
Int16 HighScoresManager::peek(uInt16 addr) const
{
  if (myOSystem.hasConsole())
  {
    if(addr < 0x100U || myOSystem.console().cartridge().internalRamSize() == 0)
      return system_peek(myOSystem.console().system(), addr, SYSTEM_ACCESS_NONE);
    else
      return myOSystem.console().cartridge().internalRamGetValue(addr);
  }
  return NO_VALUE;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
bool HighScoresManager::parse(const Properties& props, uInt32& numVariations,
                              ScoresProps& info)
{
  numVariations = DEFAULT_VARIATION;

  info.numDigits = DEFAULT_DIGITS;
  info.trailingZeroes = DEFAULT_TRAILING;
  info.scoreBCD = DEFAULT_SCORE_BCD;
  info.scoreInvert = DEFAULT_SCORE_REVERSED;
  info.varsBCD = DEFAULT_VARS_BCD;
  info.varsZeroBased = DEFAULT_VARS_ZERO_BASED;
  info.special.clear();
  info.specialBCD = DEFAULT_SPECIAL_BCD;
  info.specialZeroBased = DEFAULT_SPECIAL_ZERO_BASED;
  info.notes.clear();
  info.scoreAddr.fill(0);
  info.varsAddr = info.specialAddr = DEFAULT_ADDRESS;

  const string& property = props.get(PropType::Cart_Highscore);
  rjson_span_t root, key, value;
  if(!json_read(property.data(), property.size(), &root) || root.type != RJSON_OBJECT)
    return false;

  const auto is = [&key](const char* name) {
    return json_equal(&key, name);
  };
  const auto getInt = [&value](uInt32& number, uInt32 maxVal) {
    Int32 n = 0;
    if(json_get_int(&value, &n))
      number = min(static_cast<uInt32>(n), maxVal);
  };
  const auto getAddr = [](const rjson_span_t& text) {
    string addr;
    return jsonGet(text, addr) && !addr.empty() ? fromHexStr(addr) : DEFAULT_ADDRESS;
  };

  bool defined = false;
  json_walk members;
  json_walk_start(&members, &root);
  while(json_walk_next(&members, &key, &value))
  {
    if(is(VARIATIONS_COUNT))           getInt(numVariations, MAX_VARIATIONS);
    else if(is(VARIATIONS_ADDRESS))    info.varsAddr = getAddr(value);
    else if(is(VARIATIONS_BCD))        json_get_bool(&value, &info.varsBCD);
    else if(is(VARIATIONS_ZERO_BASED)) json_get_bool(&value, &info.varsZeroBased);
    else if(is(SCORE_DIGITS))          getInt(info.numDigits, MAX_SCORE_DIGITS);
    else if(is(SCORE_TRAILING_ZEROES)) getInt(info.trailingZeroes, MAX_TRAILING);
    else if(is(SCORE_BCD))             json_get_bool(&value, &info.scoreBCD);
    else if(is(SCORE_INVERTED))        json_get_bool(&value, &info.scoreInvert);
    else if(is(SPECIAL_LABEL))         jsonGet(value, info.special);
    else if(is(SPECIAL_ADDRESS))       info.specialAddr = getAddr(value);
    else if(is(SPECIAL_BCD))           json_get_bool(&value, &info.specialBCD);
    else if(is(SPECIAL_ZERO_BASED))    json_get_bool(&value, &info.specialZeroBased);
    else if(is(NOTES))                 jsonGet(value, info.notes);
    else if(is(SCORE_ADDRESSES))
    {
      defined = true;

      json_walk addresses;
      json_walk_start(&addresses, &value);
      for(size_t a = 0; a < info.scoreAddr.size() &&
          json_walk_next(&addresses, nullptr, &value); ++a)
        info.scoreAddr[a] = getAddr(value);
    }
  }
  return defined;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
bool HighScoresManager::properties(uInt32& numVariations, ScoresProps& info) const
{
  if(myOSystem.hasConsole())
    return parse(myOSystem.console().properties(), numVariations, info);

  Properties props;
  myOSystem.propSet().getMD5(myOSystem.launcher().selectedRomMD5(), props);

  return parse(props, numVariations, info);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
bool HighScoresManager::enabled() const
{
  uInt32 variations = 0;
  ScoresProps info;

  return properties(variations, info);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
bool HighScoresManager::get(const Properties& props, uInt32& numVariationsR,
                            ScoresProps& info) const
{
  parse(props, numVariationsR, info);

  return enabled();
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void HighScoresManager::set(Properties& props, uInt32 numVariations,
                            const ScoresProps& info)
{
  JsonText text(0);
  json_writer& out = text.writer();

  // The keys are kept in alphabetical order
  json_write_open(&out, '{');

  // handle notes
  if(!info.notes.empty())
  {
    jsonName(out, NOTES);
    jsonWrite(out, info.notes);
  }

  // handle score
  const uInt32 addrBytes = numAddrBytes(info);
  jsonName(out, SCORE_ADDRESSES);
  json_write_open(&out, '[');
  for(uInt32 a = 0; a < addrBytes; ++a)
    writeAddress(out, info.scoreAddr[a]);
  json_write_close(&out, ']');

  writeBool(out, SCORE_BCD, info.scoreBCD, DEFAULT_SCORE_BCD);
  if(info.numDigits != DEFAULT_DIGITS)
    writeInt(out, SCORE_DIGITS, info.numDigits);
  writeBool(out, SCORE_INVERTED, info.scoreInvert, DEFAULT_SCORE_REVERSED);
  if(info.trailingZeroes != DEFAULT_TRAILING)
    writeInt(out, SCORE_TRAILING_ZEROES, info.trailingZeroes);

  // handle special
  if(!info.special.empty())
  {
    jsonName(out, SPECIAL_ADDRESS);
    writeAddress(out, info.specialAddr);
  }
  writeBool(out, SPECIAL_BCD, info.specialBCD, DEFAULT_SPECIAL_BCD);
  if(!info.special.empty())
  {
    jsonName(out, SPECIAL_LABEL);
    jsonWrite(out, info.special);
  }
  writeBool(out, SPECIAL_ZERO_BASED, info.specialZeroBased, DEFAULT_SPECIAL_ZERO_BASED);

  // handle variations
  if(numVariations != DEFAULT_VARIATION)
  {
    jsonName(out, VARIATIONS_ADDRESS);
    writeAddress(out, info.varsAddr);
  }
  writeBool(out, VARIATIONS_BCD, info.varsBCD, DEFAULT_VARS_BCD);
  writeInt(out, VARIATIONS_COUNT, min(numVariations, MAX_VARIATIONS));
  writeBool(out, VARIATIONS_ZERO_BASED, info.varsZeroBased, DEFAULT_VARS_ZERO_BASED);

  json_write_close(&out, '}');

  props.set(PropType::Cart_Highscore, text.take());
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
uInt32 HighScoresManager::numAddrBytes(const ScoresProps& info)
{
  // More trailing zeroes than digits would give a negative number
  return info.trailingZeroes > info.numDigits ? 0
    : min(numAddrBytes(info.numDigits, info.trailingZeroes), MAX_SCORE_ADDR);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
Int32 HighScoresManager::numVariations() const
{
  uInt32 variations = 0;
  ScoresProps info;
  properties(variations, info);

  return variations;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
string HighScoresManager::specialLabel() const
{
  uInt32 variations = 0;
  ScoresProps info;
  properties(variations, info);

  return info.special;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
Int32 HighScoresManager::variation(uInt16 addr, bool varBCD, bool zeroBased,
                                   uInt32 numVariations) const
{
  if (!myOSystem.hasConsole())
    return DEFAULT_VARIATION;

  const Int32 var = peek(addr);

  return convert(var, numVariations, varBCD, zeroBased);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
Int32 HighScoresManager::variation() const
{
  uInt32 variations = 0;
  ScoresProps info;
  properties(variations, info);

  if(info.varsAddr == DEFAULT_ADDRESS) {
    if(variations == 1)
      return DEFAULT_VARIATION;
    else
      return NO_VALUE;
  }

  return variation(info.varsAddr, info.varsBCD, info.varsZeroBased, variations);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
Int32 HighScoresManager::score(uInt32 numAddrBytes, uInt32 trailingZeroes,
                               bool isBCD, const ScoreAddresses& scoreAddr) const
{
  if (!myOSystem.hasConsole())
    return NO_VALUE;

  Int32 totalScore = 0;

  for (uInt32 b = 0; b < numAddrBytes; ++b)
  {
    const uInt16 addr = scoreAddr[b];

    totalScore *= isBCD ? 100 : 256;
    Int32 score = peek(addr);
    if (isBCD)
    {
      score = fromBCD(score);
      // verify if score is legit
      if (score == NO_VALUE)
        return NO_VALUE;
    }
    totalScore += score;
  }

  if (totalScore != NO_VALUE)
    for (uInt32 i = 0; i < trailingZeroes; ++i)
      totalScore *= 10;

  return totalScore;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
Int32 HighScoresManager::score() const
{
  uInt32 variations = 0;
  ScoresProps info;
  properties(variations, info);

  return score(numAddrBytes(info), info.trailingZeroes, info.scoreBCD, info.scoreAddr);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
string HighScoresManager::formattedScore(Int32 score, Int32 width) const
{
  if(score <= 0)
    return "";

  ostringstream buf;
  uInt32 variations = 0;
  ScoresProps info;
  properties(variations, info);
  Int32 digits = info.numDigits;

  if(info.scoreBCD)
  {
    if(width > digits)
      digits = width;
    buf << std::setw(digits) << std::setfill(' ') << score;
  }
  else {
    if(width > digits)
      buf << std::setw(width - digits) << std::setfill(' ') << "";
    buf << std::hex << std::setw(digits) << std::setfill('0') << score;
  }

  return buf.str();
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
string HighScoresManager::md5Props() const
{
  uInt32 variations = 0;
  ScoresProps info;
  properties(variations, info);
  ostringstream buf;

  buf << info.varsAddr << variations << info.varsBCD << info.varsZeroBased;

  const uInt32 addrBytes = numAddrBytes(info);
  for(uInt32 a = 0; a < addrBytes; ++a)
    buf << info.scoreAddr[a];
  buf << info.numDigits << info.trailingZeroes << info.scoreBCD
    << info.scoreInvert << info.specialAddr << info.specialBCD
    << info.specialZeroBased;

  buf << info.specialAddr << info.specialBCD << info.specialZeroBased;

  const string str = buf.str();
  char text[MD5_TEXT_SIZE];
  md5_text(reinterpret_cast<const uint8_t*>(str.data()), str.size(), text);
  return text;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
bool HighScoresManager::scoreInvert() const
{
  uInt32 variations = 0;
  ScoresProps info;
  properties(variations, info);

  return info.scoreInvert;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
Int32 HighScoresManager::special() const
{
  if(!myOSystem.hasConsole())
    return NO_VALUE;

  uInt32 variations = 0;
  ScoresProps info;
  properties(variations, info);

  if (info.specialAddr == DEFAULT_ADDRESS)
    return NO_VALUE;

  Int32 var = peek(info.specialAddr);

  if(info.specialBCD)
    var = fromBCD(var);

  var += info.specialZeroBased ? 1 : 0;

  return var;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
string HighScoresManager::notes() const
{
  uInt32 variations = 0;
  ScoresProps info;
  properties(variations, info);

  return info.notes;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
Int32 HighScoresManager::convert(Int32 val, uInt32 maxVal, bool isBCD,
                                 bool zeroBased)
{
  //maxVal += zeroBased ? 0 : 1;
  maxVal -= zeroBased ? 1 : 0;
  const Int32 bits = isBCD
    ? ceil(log(maxVal) / log(10) * 4)
    : ceil(log(maxVal) / log(2));

  // limit to maxVal's bits
  val %= 1 << bits;

  if (isBCD)
    val = fromBCD(val);

  if(val == NO_VALUE)
    return 0;

  val += zeroBased ? 1 : 0;

  return val;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
uInt16 HighScoresManager::fromHexStr(string_view addr)
{
  if(const auto pos = addr.find("0x") != std::string::npos)
    addr = addr.substr(pos + 1);

  return static_cast<uInt16>(BSPF::stoi<16>(addr));
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
Int32 HighScoresManager::fromBCD(uInt8 bcd)
{
  // verify if score is legit
  if ((bcd & 0xF0) >= 0xA0 || (bcd & 0xF) >= 0xA)
    return NO_VALUE;

  return (bcd >> 4) * 10 + bcd % 16;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
string HighScoresManager::hash(const ScoresData& data) const
{
  ostringstream buf;

  buf << HIGHSCORE_HEADER << data.md5 << md5Props() << data.variation;

  for(uInt32 r = 0; r < NUM_RANKS && data.scores[r].score; ++r)
  {
    buf << data.scores[r].score
      << data.scores[r].special
      << data.scores[r].name
      << data.scores[r].date;
  }

  const string str = buf.str();
  char text[MD5_TEXT_SIZE];
  md5_text(reinterpret_cast<const uint8_t*>(str.data()), str.size(), text);
  return text;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void HighScoresManager::saveHighScores(ScoresData& data) const
{
  try
  {
    JsonText text;
    json_writer& out = text.writer();

    // The keys are kept in alphabetical order
    json_write_open(&out, '{');
    jsonName(out, CHECKSUM);   jsonWrite(out, hash(data));

    jsonName(out, DATA);
    json_write_open(&out, '{');
    jsonName(out, SCORES);
    json_write_open(&out, '[');
    for(uInt32 r = 0; r < NUM_RANKS && data.scores[r].score; ++r)
    {
      json_write_open(&out, '{');
      jsonName(out, DATE);     jsonWrite(out, data.scores[r].date);
      jsonName(out, NAME);     jsonWrite(out, data.scores[r].name);
      writeInt(out, SCORE, data.scores[r].score);
      writeInt(out, SPECIAL, data.scores[r].special);
      json_write_close(&out, '}');
    }
    json_write_close(&out, ']');
    writeInt(out, VARIATION, data.variation);
    json_write_close(&out, '}');

    jsonName(out, MD5_KEY);    jsonWrite(out, data.md5);
    jsonName(out, PROPCHECK);  jsonWrite(out, md5Props());
    // If the high score format changes in the future, we'll know right away,
    // without having to look at the rest of the data
    jsonName(out, VERSION);    jsonWrite(out, string_view{HIGHSCORE_HEADER});
    json_write_close(&out, '}');

    myHighscoreRepository->save(data.md5, to_string(data.variation), text.take());
  }
  catch(...)
  {
    cerr << "ERROR: HighScoresManager::save() exception\n";
  }
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void HighScoresManager::loadHighScores(ScoresData& data)
{
  bool invalid = false;
  ostringstream buf;

  clearHighScores(data);

  try {
    Variant serializedHighscore;

    if(myHighscoreRepository->get(data.md5, to_string(data.variation), serializedHighscore))
    {
      const string& text = serializedHighscore.toString();
      rjson_span_t hsObject, hsData;

      // First test if we have a valid header
      // If so, do a complete high score data load
      if(!json_read(text.data(), text.size(), &hsObject))
        invalid = true;
      else if(!hasString(hsObject, VERSION, HIGHSCORE_HEADER))
        buf << "Error: Incompatible high scores data for variation " << data.variation << ".";
      else if(json_find(&hsObject, DATA, &hsData))
      {
        if(!load(hsData, data)
          || !hasString(hsObject, MD5_KEY, data.md5)
          || !hasString(hsObject, PROPCHECK, md5Props())
          || !hasString(hsObject, CHECKSUM, hash(data)))
            invalid = true;
        else
          return; // scores loaded OK
      }
      else
        invalid = true;
    }
    else
      return; // no scores for variation found
  }
  catch(...) { invalid = true; }

  if(invalid)
  {
    clearHighScores(data);
    buf << "Error: Invalid high scores data for variation " << data.variation << ".";
  }
  myOSystem.frameBuffer().showTextMessage(buf.str());
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
bool HighScoresManager::load(const rjson_span& hsData, ScoresData& data)
{
  rjson_span_t value;
  Int32 variation = 0;

  if(!json_find(&hsData, VARIATION, &value) || !json_get_int(&value, &variation)
     || variation != data.variation || !json_find(&hsData, SCORES, &value))
    return false;

  json_walk scores;
  rjson_span_t jScore;
  uInt32 r = 0;

  json_walk_start(&scores, &value);
  while(r < NUM_RANKS && json_walk_next(&scores, nullptr, &jScore))
  {
    ScoreEntry& entry = data.scores[r++];

    if((json_find(&jScore, SCORE, &value) && !json_get_int(&value, &entry.score))
       || (json_find(&jScore, SPECIAL, &value) && !json_get_int(&value, &entry.special))
       || (json_find(&jScore, NAME, &value) && !jsonGet(value, entry.name))
       || (json_find(&jScore, DATE, &value) && !jsonGet(value, entry.date)))
      return false;
  }
  return true;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void HighScoresManager::clearHighScores(ScoresData& data)
{
  for(auto& s: data.scores)
  {
    s.score = 0;
    s.special = 0;
    s.name = "";
    s.date = "";
  }
}
