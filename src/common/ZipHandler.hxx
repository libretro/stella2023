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

#if defined(ZIP_SUPPORT)

#ifndef ZIP_HANDLER_HXX
#define ZIP_HANDLER_HXX

#include <tuple>

#include <zip/rzip_archive.h>

#include "bspf.hxx"
#include "file_lend.h"

/**
  This class implements a thin wrapper around the libretro-common ZIP reader.
  The archive is lent to the reader as it lies in the file, and members are
  decompressed directly into the buffer the caller gets.

  @author  Original ZipHandler wrapper class by Stephen Anthony.
*/
class ZipHandler
{
  public:
    ZipHandler() = default;
    ~ZipHandler();

    // Open ZIP file for processing
    // An exception will be thrown on any errors
    void open(const string& filename);

    // The following form an iterator for processing the filenames in the ZIP file
    void reset() { myNext = 0; }  // Reset iterator to first file
    bool hasNext() const;         // Answer whether there are more files present

    // Get information on next file
    // The name belongs to the archive, and is valid until the next open()
    std::tuple<string_view, size_t> next();

    // Decompress the currently selected file and return its length
    // An exception will be thrown on any errors
    uInt64 decompress(ByteBuffer& image);

    // Answer the number of ROM files (with a valid extension) found
    uInt16 romFiles() const;

  private:
    // Close the current archive, if any
    void close();

    // Get message for given RZIP_ERROR_* code
    static string errorMessage(int err);

  private:
    file_lend myFile{};              // the archive's bytes
    rzip_archive_t* myZip{nullptr};  // its directory
    void* myInflater{nullptr};       // kept between files, to not allocate it for each

    uInt32 myNext{0};     // the entry next() looks at
    uInt32 myCurrent{0};  // the entry next() last returned

  private:
    // Following constructors and assignment operators not supported
    ZipHandler(const ZipHandler&) = delete;
    ZipHandler(ZipHandler&&) = delete;
    ZipHandler& operator=(const ZipHandler&) = delete;
    ZipHandler& operator=(ZipHandler&&) = delete;
};

#endif  /* ZIP_HANDLER_HXX */

#endif  /* ZIP_SUPPORT */
