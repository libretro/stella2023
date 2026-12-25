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

#include "FSNode.hxx"
#include "Settings.hxx"
#include "jsonDefinitions.hxx"

#include "FavoritesManager.hxx"

namespace {
  // Calls 'add' with each entry of a JSON array, until it returns false
  template<typename Func>
  bool forEachEntry(string_view text, Func add)
  {
    rjson_span_t root, entry;
    json_walk list;

    if(!json_read(text.data(), text.size(), &root))
      return false;

    json_walk_start(&list, &root);
    while(json_walk_next(&list, nullptr, &entry))
      if(!add(entry))
        return false;
    return true;
  }

  template<typename List>
  string toJson(const List& paths)
  {
    JsonText text;

    json_write_open(&text.writer(), '[');
    for(const auto& path : paths)
      jsonWrite(text.writer(), path);
    json_write_close(&text.writer(), ']');

    return text.take();
  }
} // namespace

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
FavoritesManager::FavoritesManager(Settings& settings)
  : mySettings{settings}
{
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void FavoritesManager::load()
{
  myMaxRecent = mySettings.getInt("maxrecentroms");

  // User Favorites
  myUserSet.clear();
  const string_view serializedUser = mySettings.getString("_favoriteroms");
  if(!serializedUser.empty() &&
     !forEachEntry(serializedUser, [this](const rjson_span_t& entry) {
       string path;
       if(!jsonGet(entry, path))
         return false;
       if(FSNode(path).exists())
         addUser(path);
       return true;
     }))
    cerr << "ERROR: FavoritesManager::load() '_favoriteroms' exception\n";

  // Recently Played
  myRecentList.clear();
  if(myMaxRecent > 0)
  {
    const string_view serializedRecent = mySettings.getString("_recentroms");
    if(!serializedRecent.empty() &&
       !forEachEntry(serializedRecent, [this](const rjson_span_t& entry) {
         string path;
         if(!jsonGet(entry, path))
           return false;
         if(FSNode(path).exists())
           addRecent(path);
         return true;
       }))
      cerr << "ERROR: FavoritesManager::load() '_recentroms' exception\n";
  }

  // Most Popular
  myPopularMap.clear();
  const string_view serializedPopular = mySettings.getString("_popularroms");
  if(!serializedPopular.empty() &&
     !forEachEntry(serializedPopular, [this](const rjson_span_t& entry) {
       // Each entry is [path, count]
       json_walk pair;
       rjson_span_t value;
       string path;
       Int32 count = 0;

       json_walk_start(&pair, &entry);
       if(!json_walk_next(&pair, nullptr, &value) || !jsonGet(value, path) ||
          !json_walk_next(&pair, nullptr, &value) || !json_get_int(&value, &count))
         return false;
       if(FSNode(path).exists())
         myPopularMap.emplace(std::move(path), static_cast<uInt32>(count));
       return true;
     }))
    cerr << "ERROR: FavoritesManager::load() '_popularroms' exception\n";
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void FavoritesManager::save()
{
  // User Favorites
  mySettings.setValue("_favoriteroms", toJson(myUserSet));

  // Recently Played
  mySettings.setValue("_recentroms", toJson(myRecentList));

  // Most Popular
  JsonText text;
  json_writer& out = text.writer();

  json_write_open(&out, '[');
  for(const auto& [path, count] : myPopularMap)
  {
    json_write_open(&out, '[');
    jsonWrite(out, path);
    json_write_int(&out, static_cast<Int32>(count));
    json_write_close(&out, ']');
  }
  json_write_close(&out, ']');
  mySettings.setValue("_popularroms", text.take());
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void FavoritesManager::clear()
{
  myUserSet.clear();
  myRecentList.clear();
  myPopularMap.clear();
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void FavoritesManager::addUser(string_view path)
{
  myUserSet.emplace(path);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void FavoritesManager::removeUser(string_view path)
{
  myUserSet.erase(string{path});  // TODO: fixed in C++20
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void FavoritesManager::removeAllUser()
{
  myUserSet.clear();
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
bool FavoritesManager::toggleUser(string_view path)
{
  const bool favorize = !existsUser(path);

  if(favorize)
    addUser(path);
  else
    removeUser(path);

  return favorize;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
bool FavoritesManager::existsUser(string_view path) const
{
  return myUserSet.find(string{path}) != myUserSet.end();  // TODO: fixed in C++20
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
const FavoritesManager::UserList& FavoritesManager::userList() const
{
  // Return newest to oldest
  static UserList sortedList;

  sortedList.clear();
  sortedList.assign(myUserSet.begin(), myUserSet.end());

  if(!mySettings.getBool("altsorting"))
    std::sort(sortedList.begin(), sortedList.end(),
      [](string_view a, string_view b)
    {
      // Sort without path
      const FSNode aNode(a);
      const FSNode bNode(b);
      const bool realDir = aNode.isDirectory() &&
        !BSPF::endsWithIgnoreCase(aNode.getPath(), ".zip");

      if(realDir != (bNode.isDirectory() &&
          !BSPF::endsWithIgnoreCase(bNode.getPath(), ".zip")))
        return realDir;
      return BSPF::compareIgnoreCase(aNode.getName(), bNode.getName()) < 0;
    });
  return sortedList;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void FavoritesManager::update(string_view path)
{
  addRecent(path);
  incPopular(path);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void FavoritesManager::addRecent(string_view path)
{
  // Always remove existing before adding at the end again
  removeRecent(path);
  myRecentList.emplace_back(path);

  // Limit size
  while(myRecentList.size() > myMaxRecent)
    myRecentList.erase(myRecentList.begin());
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
bool FavoritesManager::removeRecent(string_view path)
{
  auto it = std::find(myRecentList.begin(), myRecentList.end(), path);

  if(it != myRecentList.end())
    myRecentList.erase(it);

  return it != myRecentList.end();
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void FavoritesManager::removeAllRecent()
{
  myRecentList.clear();
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
const FavoritesManager::RecentList& FavoritesManager::recentList() const
{
  static RecentList sortedList;
  const bool sortByName = mySettings.getBool("altsorting");

  sortedList.clear();
  if(sortByName)
  {
    sortedList.assign(myRecentList.begin(), myRecentList.end());

    std::sort(sortedList.begin(), sortedList.end(),
      [](string_view a, string_view b)
    {
      // Sort alphabetical, without path
      const FSNode aNode(a);
      const FSNode bNode(b);
      return BSPF::compareIgnoreCase(aNode.getName(), bNode.getName()) < 0;
    });

  }
  else
    // sort newest to oldest
    sortedList.assign(myRecentList.rbegin(), myRecentList.rend());

  return sortedList;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
bool FavoritesManager::removePopular(string_view path)
{
  return myPopularMap.erase(string{path});  // TODO: fixed in C++20
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void FavoritesManager::removeAllPopular()
{
  myPopularMap.clear();
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void FavoritesManager::incPopular(string_view path)
{
  static constexpr uInt32 scale = 100;
  static constexpr double factor = 0.7;
  static constexpr uInt32 max_popular = scale;

  const auto increased = myPopularMap.find(path);
  if(increased != myPopularMap.end())
    increased->second += scale;
  else
  {
    // Limit number of entries and age data
    if(myPopularMap.size() >= max_popular)
    {
      const PopularList& sortedList = sortedPopularList(); // sorted by frequency!
      for(const auto& item: sortedList)
      {
        const auto entry = myPopularMap.find(item.first);
        if(entry != myPopularMap.end())
        {
          if(entry->second >= scale * (1.0 - factor))
            entry->second *= factor; // age data
          else
            myPopularMap.erase(entry); // remove least popular
        }

      }
    }
    myPopularMap.emplace(path, scale);
  }
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
const FavoritesManager::PopularList& FavoritesManager::popularList() const
{
  return sortedPopularList(mySettings.getBool("altsorting"));
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
const FavoritesManager::PopularList&
FavoritesManager::sortedPopularList(bool sortByName) const
{
  // Return most to least popular or sorted by name
  static PopularList sortedList;

  sortedList.clear();
  sortedList.assign(myPopularMap.begin(), myPopularMap.end());

  std::sort(sortedList.begin(), sortedList.end(),
    [sortByName](const PopularType& a, const PopularType& b)
  {
    // 1. sort by most popular
    if(!sortByName && a.second != b.second)
      return a.second > b.second;

    // 2. Sort alphabetical, without path
    const FSNode aNode(a.first);
    const FSNode bNode(b.first);
    return BSPF::compareIgnoreCase(aNode.getName(), bNode.getName()) < 0;
  });
  return sortedList;
}
