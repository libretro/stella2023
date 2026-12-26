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

#include <fstream>

#include "FSNode.hxx"

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
bool FSNode::list(FSList& fslist, unsigned flags, const NameFilter& filter,
                  const CancelCheck& isCancelled) const
{
  struct Functions {
    const NameFilter& filter;
    const CancelCheck& isCancelled;
  } functions{filter, isCancelled};
  const fs_filter_t how = {
    &functions,
    [] (void* data, const fs_node_t* node) {
      return static_cast<Functions*>(data)->filter(*reinterpret_cast<const FSNode*>(node));
    },
    [] (void* data) { return static_cast<Functions*>(data)->isCancelled(); }
  };
  fs_list_t nodes{};
  const bool isDone = fs_node_list(&myCore, &nodes, flags, &how);

  fslist.reserve(fslist.size() + nodes.count);
  for(size_t i = 0; i < nodes.count; ++i)
  {
    fslist.emplace_back();
    std::swap(fslist.back().myCore, nodes.nodes[i]);
  }
  fs_list_free(&nodes);
  return isDone;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
size_t FSNode::read(stringstream& buffer) const
{
  fs_data_t data;

  if(const char* const error = fs_node_open(&myCore, &data, 0))
    throw runtime_error(error);
  buffer.write(reinterpret_cast<const char*>(data.data), data.size);

  const size_t size = data.size;
  fs_data_close(&data);
  return size;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
size_t FSNode::write(const uInt8* buffer, size_t size) const
{
  std::ofstream out(fs_node_path(&myCore), std::ios::binary);

  if(!out || !out.write(reinterpret_cast<const char*>(buffer), size))
    throw runtime_error("File open/write error");
  return size;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
size_t FSNode::write(const stringstream& buffer) const
{
  std::ofstream out(fs_node_path(&myCore));

  if(!out)
    throw runtime_error("File open/write error");
  out << buffer.rdbuf();
  out.seekp(0, std::ios::end);
  return static_cast<size_t>(out.tellp());
}
