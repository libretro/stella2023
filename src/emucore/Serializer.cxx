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

#include <cstring>
#include <new>
#include <tuple>

#include "FSNode.hxx"
#include "Serializer.hxx"

using std::ios;
using std::ios_base;

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
Serializer::Serializer(string_view filename, Mode m)
  : myKind{Kind::Closed}
{
  if(m == Mode::ReadOnly)
  {
    const FSNode node(filename);
    if(node.isFile() && node.isReadable())
    {
      unique_ptr<fstream> str = make_unique<fstream>(
          string{filename}, ios::in | ios::binary);
      if(str && str->is_open())
      {
        myStream = std::move(str);
        myKind = Kind::File;
        rewind();
        myStream->exceptions( ios_base::failbit | ios_base::badbit |
                              ios_base::eofbit );
      }
    }
  }
  else
  {
    // When using fstreams, we need to manually create the file first
    // if we want to use it in read/write mode, since it won't be created
    // if it doesn't already exist
    // However, if it *does* exist, we don't want to overwrite it
    // So we open in write and append mode - the write creates the file
    // when necessary, and the append doesn't delete any data if it
    // already exists
    const string f{filename};
    fstream temp(f, ios::out | ios::app);
    temp.close();

    ios_base::openmode stream_mode = ios::in | ios::out | ios::binary;
    if(m == Mode::ReadWriteTrunc)
      stream_mode |= ios::trunc;
    unique_ptr<fstream> str = make_unique<fstream>(f, stream_mode);
    if(str && str->is_open())
    {
      myStream = std::move(str);
      myKind = Kind::File;
      rewind();
      myStream->exceptions( ios_base::failbit | ios_base::badbit |
                            ios_base::eofbit );
    }
  }
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
Serializer::Serializer(const uInt8* data, size_t size)
  : myReadData{data},
    mySize{size},
    myKind{Kind::Lent}
{
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
Serializer::Serializer(uInt8* data, size_t size)
  : myReadData{data},
    myWriteData{data},
    myCapacity{size},
    myKind{Kind::Lent}
{
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void Serializer::setPosition(size_t pos)
{
  if(myKind == Kind::File)
  {
    myStream->clear();
    myStream->seekg(pos);
    myStream->seekp(pos);
  }
  else
    myReadPos = myWritePos = std::min(pos, mySize);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void Serializer::rewind()
{
  if(myKind == Kind::File)
  {
    myStream->clear();
    myStream->seekg(ios_base::beg);
    myStream->seekp(ios_base::beg);
  }
  else
    myReadPos = myWritePos = 0;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
size_t Serializer::size()
{
  if(myKind != Kind::File)
    return mySize;

  const std::streampos oldPos = myStream->tellp();

  myStream->seekp(0, std::ios::end);
  const size_t s = myStream->tellp();
  myStream->seekp(oldPos);

  return s;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void Serializer::read(void* data, size_t size) const
{
  if(myKind == Kind::File)
    myStream->read(static_cast<char*>(data), size);
  else if(available(size))
  {
    std::memcpy(data, myReadData + myReadPos, size);
    myReadPos += size;
  }
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
uInt8* Serializer::reserve(size_t size)
{
  if(myWritePos + size > myCapacity)
  {
    if(myKind != Kind::Owned)
      throw runtime_error("Serializer: writing past the end");

    // Grow by half, to not have to do it for every value
    constexpr size_t MIN_CAPACITY = 2_KB;
    const size_t capacity = std::max({
        MIN_CAPACITY, myWritePos + size, myCapacity + myCapacity / 2});
    auto* const data = static_cast<uInt8*>(std::realloc(myBuffer.get(), capacity));
    if(!data)
      throw std::bad_alloc();

    std::ignore = myBuffer.release();  // realloc took care of it
    myBuffer.reset(data);
    myReadData = myWriteData = data;
    myCapacity = capacity;
  }

  uInt8* const data = myWriteData + myWritePos;
  myWritePos += size;
  mySize = std::max(mySize, myWritePos);
  return data;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void Serializer::write(const void* data, size_t size)
{
  if(myKind == Kind::File)
    myStream->write(static_cast<const char*>(data), size);
  else if(myKind == Kind::Lent && !myReadData)
    mySize = std::max(mySize, myWritePos += size);  // only counting
  else if(size)
    std::memcpy(reserve(size), data, size);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
size_t Serializer::available(size_t size) const
{
  // A damaged length must not make us allocate gigabytes; files find out
  // about it when reading
  if(myKind != Kind::File && (size > mySize - myReadPos || (size && !myReadData)))
    throw runtime_error("Serializer: reading past the end");
  return size;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
uInt8 Serializer::peekByte() const
{
  if(myKind == Kind::File)
    return static_cast<uInt8>(myStream->peek());

  const uInt8 val = getByte();
  --myReadPos;
  return val;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
uInt8 Serializer::getByte() const
{
  uInt8 val{0};
  read(&val, 1);

  return val;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void Serializer::getByteArray(uInt8* array, size_t size) const
{
  read(array, size);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
uInt16 Serializer::getShort() const
{
  uInt16 val{0};
  read(&val, sizeof(uInt16));

  return val;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void Serializer::getShortArray(uInt16* array, size_t size) const
{
  read(array, sizeof(uInt16)*size);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
uInt32 Serializer::getInt() const
{
  uInt32 val{0};
  read(&val, sizeof(uInt32));

  return val;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void Serializer::getIntArray(uInt32* array, size_t size) const
{
  read(array, sizeof(uInt32)*size);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
uInt64 Serializer::getLong() const
{
  uInt64 val{0};
  read(&val, sizeof(uInt64));

  return val;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
double Serializer::getDouble() const
{
  double val{0.0};
  read(&val, sizeof(double));

  return val;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
string Serializer::getString() const
{
  const size_t len = available(getInt());
  string str;
  str.resize(len);
  read(str.data(), len);

  return str;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
bool Serializer::getBool() const
{
  return getByte() == TruePattern;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void Serializer::putByte(uInt8 value)
{
  write(&value, 1);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void Serializer::putByteArray(const uInt8* array, size_t size)
{
  write(array, size);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void Serializer::putShort(uInt16 value)
{
  write(&value, sizeof(uInt16));
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void Serializer::putShortArray(const uInt16* array, size_t size)
{
  write(array, sizeof(uInt16)*size);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void Serializer::putInt(uInt32 value)
{
  write(&value, sizeof(uInt32));
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void Serializer::putIntArray(const uInt32* array, size_t size)
{
  write(array, sizeof(uInt32)*size);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void Serializer::putLong(uInt64 value)
{
  write(&value, sizeof(uInt64));
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void Serializer::putDouble(double value)
{
  write(&value, sizeof(double));
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void Serializer::putString(string_view str)
{
  putInt(static_cast<uInt32>(str.size()));
  write(str.data(), str.size());
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void Serializer::putBool(bool b)
{
  putByte(b ? TruePattern: FalsePattern);
}
