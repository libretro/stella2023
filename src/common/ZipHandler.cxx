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

#include <limits>

#include <encodings/deflate.h>

#include "Bankswitch.hxx"
#include "ZipHandler.hxx"

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
ZipHandler::~ZipHandler()
{
  close();
  rinflate_free(myInflater);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void ZipHandler::close()
{
  rzip_archive_close(myZip);  // the directory first, since it borrows the file
  myZip = nullptr;
  file_lend_close(&myFile);

  myNext = myCurrent = 0;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void ZipHandler::open(const string& filename)
{
  // Always start from the file as it is now, since it may have been replaced
  close();

  if(!file_lend_open(&myFile, filename.c_str()))
    throw runtime_error(errorMessage(RZIP_ERROR_IO));

  const int err = rzip_archive_open_lazy(&myZip, myFile.data, myFile.size);
  if(err != RZIP_OK)
  {
    myZip = nullptr;
    close();
    throw runtime_error(errorMessage(err));
  }
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
uInt16 ZipHandler::romFiles() const
{
  uInt16 count = 0;
  const uInt32 entries = myZip ? rzip_archive_num_entries(myZip) : 0;
  for(uInt32 i = 0; i < entries; ++i)
  {
    const rzip_entry_t* const entry = rzip_archive_metadata(myZip, i);
    if(entry && entry->size > 0 && Bankswitch::isValidRomName(entry->name))
      ++count;
  }
  return count;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
bool ZipHandler::hasNext() const
{
  return myZip && myNext < rzip_archive_num_entries(myZip);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
std::tuple<string_view, size_t> ZipHandler::next()
{
  while(hasNext())
  {
    myCurrent = myNext++;

    const rzip_entry_t* const entry = rzip_archive_metadata(myZip, myCurrent);
    if(entry && entry->size > 0)  // skip directories and empty files
      return {entry->name, static_cast<size_t>(entry->size)};
  }
  return {string_view{}, 0};
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
uInt64 ZipHandler::decompress(ByteBuffer& image)
{
  static constexpr uInt32 ENCRYPTED = 0x0001;

  const rzip_entry_t* const entry = myZip
      ? rzip_archive_metadata(myZip, myCurrent) : nullptr;
  if(!entry || entry->size == 0)
    throw runtime_error("Invalid ZIP archive");
  if(entry->flags & ENCRYPTED)
    throw runtime_error(errorMessage(RZIP_ERROR_UNSUPPORTED));
  if(entry->size > std::numeric_limits<size_t>::max())
    throw runtime_error(errorMessage(RZIP_ERROR_MEM));

  // Every byte is about to be written, so there's no need to clear it first
  const auto length = static_cast<size_t>(entry->size);
  try        { image.reset(new uInt8[length]); }
  catch(...) { throw runtime_error(errorMessage(RZIP_ERROR_MEM)); }

  size_t written = 0;
  const int err = rzip_archive_extract_into_reuse(myZip, myCurrent, image.get(),
      length, &written, &myInflater);
  if(err != RZIP_OK)
  {
    image.reset();
    throw runtime_error(errorMessage(err));
  }
  return written;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
string ZipHandler::errorMessage(int err)
{
  switch(err)
  {
    case RZIP_ERROR_MEM:         return "ZIP OUT_OF_MEMORY";
    case RZIP_ERROR_IO:          return "ZIP FILE_ERROR";
    case RZIP_ERROR_UNSUPPORTED: return "ZIP UNSUPPORTED";
    case RZIP_ERROR_CRC:         return "ZIP DECOMPRESS_ERROR";
    default:                     return "ZIP FILE_CORRUPT";
  }
}

#endif  /* ZIP_SUPPORT */
