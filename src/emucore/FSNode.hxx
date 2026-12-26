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

#ifndef FS_NODE_HXX
#define FS_NODE_HXX

#include <functional>

#include "bspf.hxx"
#include "fs_node.h"

class FSNode;

/**
  The contents of a directory. This is a class instead of a type alias so that
  it can be declared before it is known.
*/
class FSList : public vector<FSNode> { };

/**
  A file or directory (see fs_node.h), for what is still in C++.

  @author  Stephen Anthony
*/
class FSNode
{
  public:
    static constexpr char PATH_SEPARATOR = FS_SEPARATOR;

    /** Which kind of files to list */
    enum class ListMode {
      FilesOnly = FS_LIST_FILES,
      DirectoriesOnly = FS_LIST_DIRECTORIES,
      All = FS_LIST_ALL
    };

    /** Returns true if the file should be in the list */
    using NameFilter = std::function<bool(const FSNode& node)>;
    using CancelCheck = std::function<bool()> const;

  public:
    /** Has no path, so nothing is there. */
    FSNode() = default;
    ~FSNode() { fs_node_free(&myCore); }

    /** An empty path is none; a '~' at its beginning is the home directory. */
    explicit FSNode(string_view path) : FSNode(string{path}.c_str()) { }
    explicit FSNode(const string& path) : FSNode(path.c_str()) { }
    explicit FSNode(const char* path) {
      if(*path)
        fs_node_init(&myCore, path);
    }

    FSNode(const FSNode& node) { fs_node_copy(&myCore, &node.myCore); }
    FSNode(FSNode&& node) noexcept : myCore{std::exchange(node.myCore, fs_node_t{})} { }
    FSNode& operator=(const FSNode& node) {
      if(this != &node)
        fs_node_copy(&myCore, &node.myCore);
      return *this;
    }
    FSNode& operator=(FSNode&& node) noexcept {
      std::swap(myCore, node.myCore);
      return *this;
    }

    /** One that belongs to somebody else */
    static const FSNode& of(const fs_node_t* core) {
      return *reinterpret_cast<const FSNode*>(core);
    }

    const fs_node_t* core() const { return &myCore; }

    /** Compares only the names. */
    bool operator==(const FSNode& node) const {
      return fs_compare_names(fs_node_name(&myCore), fs_node_name(&node.myCore)) == 0;
    }

    /** Go to something in this directory. */
    FSNode& operator/=(string_view path) {
      fs_node_append(&myCore, string{path}.c_str());
      return *this;
    }

    friend ostream& operator<<(ostream& os, const FSNode& node) {
      return os << fs_node_path(&node.myCore);
    }

    bool exists() const      { return fs_node_exists(&myCore); }
    bool isDirectory() const { return fs_node_is_directory(&myCore); }
    bool isFile() const      { return fs_node_is_file(&myCore); }
    bool isReadable() const  { return fs_node_is_readable(&myCore); }
    bool isWritable() const  { return fs_node_is_writable(&myCore); }

    /**
      Add what is in this directory, or with all that is in its directories, to
      the list.

      @return  False if this isn't a directory, or if it was cancelled
    */
    bool getAllChildren(FSList& fslist, ListMode mode = ListMode::DirectoriesOnly,
                        const NameFilter& filter = [](const FSNode&) { return true; },
                        bool includeParentDirectory = true,
                        const CancelCheck& isCancelled = []() { return false; }) const {
      return list(fslist, static_cast<unsigned>(mode) | FS_LIST_DEEP |
                  (includeParentDirectory ? FS_LIST_PARENT : 0), filter, isCancelled);
    }
    bool getChildren(FSList& fslist, ListMode mode = ListMode::DirectoriesOnly,
                     const NameFilter& filter = [](const FSNode&){ return true; },
                     bool includeParentDirectory = true,
                     const CancelCheck& isCancelled = []() { return false; }) const {
      return list(fslist, static_cast<unsigned>(mode) |
                  (includeParentDirectory ? FS_LIST_PARENT : 0), filter, isCancelled);
    }

    /** What is shown for it */
    string getName() const { return fs_node_name(&myCore); }
    void setName(string_view name) { fs_node_set_name(&myCore, string{name}.c_str()); }
    /** What it is opened with */
    string getPath() const { return fs_node_path(&myCore); }
    /** The same with a '~' for the home directory */
    string getShortPath() const { return take(fs_node_short_path(&myCore)); }

    /** With this extension instead of the one there is */
    string getNameWithExt(const char* ext = "") const {
      return take(fs_node_name_with(&myCore, ext));
    }
    string getPathWithExt(const char* ext = "") const {
      return take(fs_node_path_with(&myCore, ext));
    }

    bool hasParent() const { return fs_node_has_parent(&myCore); }
    /** The node itself if it has none */
    FSNode getParent() const {
      FSNode parent;
      fs_node_parent(&myCore, &parent.myCore);
      return parent;
    }

    size_t getSize() const { return static_cast<size_t>(fs_node_size(&myCore)); }

    bool makeDir() { return fs_node_make_directory(&myCore); }
    bool rename(string_view newfile) {
      return fs_node_rename(&myCore, string{newfile}.c_str());
    }

    /**
      Read or write all of a text or binary file. These throw a runtime_error if
      that isn't possible.

      @return  The number of bytes
    */
    size_t read(stringstream& buffer) const;
    size_t write(const uInt8* buffer, size_t size) const;
    size_t write(const stringstream& buffer) const;

  private:
    bool list(FSList& fslist, unsigned flags, const NameFilter& filter,
              const CancelCheck& isCancelled) const;

    static string take(char* text) {
      const string result{text ? text : ""};
      free(text);
      return result;
    }

    // This has to stay the only member, see of()
    fs_node_t myCore{};
};

static_assert(sizeof(FSNode) == sizeof(fs_node_t));

#endif
