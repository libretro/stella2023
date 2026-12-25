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
#include "Cart.hxx"
#include "Cart4A50.hxx"
#include "CartEnhanced.hxx"
#include "CartAR.hxx"
#include "CartBUS.hxx"
#include "CartCDF.hxx"
#include "CartCM.hxx"
#include "CartCTY.hxx"
#include "CartDPCPlus.hxx"
#include "CartE7.hxx"
#include "CartMVC.hxx"
#include "md5_text.h"
#include "Settings.hxx"

#include "FSNode.hxx"
#include "rom_detect.h"
#include "CartCreator.hxx"

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
unique_ptr<Cartridge> CartCreator::create(const FSNode& file,
    const ByteBuffer& image, size_t size, string& md5,
    string_view dtype, Settings& settings)
{
  unique_ptr<Cartridge> cartridge;
  bankswitch_type type = bankswitch_from_name(string{dtype}.c_str()),
         detectedType = type;
  string id;

  // Collect some info about the ROM
  ostringstream buf;

  // First inspect the file extension itself
  // If a valid type is found, it will override the one passed into this method
  const bankswitch_type typeByName = bankswitch_from_extension(file.getPath().c_str());
  if(typeByName != BS_AUTO)
    type = detectedType = typeByName;

  // See if we should try to auto-detect the cartridge type
  // If we ask for extended info, always do an autodetect
  if(type == BS_AUTO || settings.getBool("rominfo"))
  {
    detectedType = rom_detect_bankswitch(image.get(), size);
    if(type != BS_AUTO && type != detectedType)
      cerr << "Auto-detection not consistent: "
           << bankswitch_list[type].name << ", "
           << bankswitch_list[detectedType].name << '\n';

    type = detectedType;
    buf << bankswitch_list[type].name << "*";
  }
  else
    buf << bankswitch_list[type].name;

  // Check for multicart first; if found, get the correct part of the image
  bool validMultiSize = true;
  int numMultiRoms = 0;
  switch(type)
  {
    case BS_2IN1:
      numMultiRoms = 2;
      // Make sure we have a valid sized image
      validMultiSize = (size == 2 * 2_KB || size == 2 * 4_KB || size == 2 * 8_KB || size == 2 * 16_KB || size == 2 * 32_KB);
      break;

    case BS_4IN1:
      numMultiRoms = 4;
      // Make sure we have a valid sized image
      validMultiSize = (size == 4 * 2_KB || size == 4 * 4_KB || size == 4 * 8_KB || size == 4 * 16_KB);
      break;

    case BS_8IN1:
      numMultiRoms = 8;
      // Make sure we have a valid sized image
      validMultiSize = (size == 8 * 2_KB || size == 8 * 4_KB || size == 8 * 8_KB);
      break;

    case BS_16IN1:
      numMultiRoms = 16;
      // Make sure we have a valid sized image
      validMultiSize = (size == 16 * 2_KB || size == 16 * 4_KB || size == 16 * 8_KB);
      break;

    case BS_32IN1:
      numMultiRoms = 32;
      // Make sure we have a valid sized image
      validMultiSize = (size == 32 * 2_KB || size == 32 * 4_KB);
      break;

    case BS_64IN1:
      numMultiRoms = 64;
      // Make sure we have a valid sized image
      validMultiSize = (size == 64 * 2_KB || size == 64 * 4_KB);
      break;

    case BS_128IN1:
      numMultiRoms = 128;
      // Make sure we have a valid sized image
      validMultiSize = (size == 128 * 2_KB || size == 128 * 4_KB);
      break;

    case BS_MVC:
      cartridge = make_unique<CartridgeMVC>(file.getPath(), size, md5, settings);
      break;

    default:
      cartridge = createFromImage(image, size, detectedType, md5, settings);
      break;
  }

  if(numMultiRoms)
  {
    if(validMultiSize)
      cartridge = createFromMultiCart(image, size, numMultiRoms, md5, detectedType, id, settings);
    else
      throw runtime_error(string{"Invalid cart size for type '"} + bankswitch_list[type].name + "'");

    //type = detectedType;
    buf << id;
  }

  if(size < 1_KB)
    buf << " (" << size << "B";
  else
    buf << " (" << (size/1_KB) << "K";
  if(numMultiRoms && detectedType != BS_2K && detectedType != BS_4K)
    buf << " " << bankswitch_list[detectedType].name;
  buf << ") ";

  cartridge->setAbout(buf.str(), bankswitch_list[type].name, id);

  return cartridge;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
unique_ptr<Cartridge>
CartCreator::createFromMultiCart(const ByteBuffer& image, size_t& size,
    uInt32 numRoms, string& md5, bankswitch_type& type, string& id, Settings& settings)
{
  // Get a piece of the larger image
  uInt32 i = settings.getInt("romloadcount");

  // Move to the next game
  if(!settings.getBool("romloadprev"))
    i = (i + 1) % numRoms;
  else
    i = (i - 1) % numRoms;
  settings.setValue("romloadcount", i);

  size /= numRoms;
  const ByteBuffer slice = make_unique<uInt8[]>(size);
  std::copy_n(image.get() + i * size, size, slice.get());

  // We need a new md5 and name
  char text[MD5_TEXT_SIZE];
  md5_text(slice.get(), size, text);
  md5 = text;
  ostringstream buf;
  buf << " [G" << (i+1) << "]";
  id = buf.str();

  // TODO: allow using ROM properties instead of autodetect only
  if(size <= 2_KB)
    type = BS_2K;
  else if(size == 4_KB)
    type = BS_4K;
  else if(size == 8_KB || size == 16_KB || size == 32_KB || size == 64_KB || size == 128_KB)
    type = rom_detect_bankswitch(slice.get(), size);
  else  /* default */
    type = BS_4K;

  return createFromImage(slice, size, type, md5, settings);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
unique_ptr<Cartridge>
CartCreator::createFromImage(const ByteBuffer& image, size_t size,
                             bankswitch_type type, string_view md5,
                             Settings& settings)
{
  // We should know the cart's type by now so let's create it
  switch(type)
  {
    case BS_4A50:
      return make_unique<Cartridge4A50>(image, size, md5, settings);
    case BS_AR:
      return make_unique<CartridgeAR>(image, size, md5, settings);
    case BS_BUS:
      return make_unique<CartridgeBUS>(image, size, md5, settings);
    case BS_CDF:
      return make_unique<CartridgeCDF>(image, size, md5, settings);
    case BS_CM:
      return make_unique<CartridgeCM>(image, size, md5, settings);
    case BS_CTY:
      return make_unique<CartridgeCTY>(image, size, md5, settings);
    case BS_DPCP:
      return make_unique<CartridgeDPCPlus>(image, size, md5, settings);
    case BS_E7:
      return make_unique<CartridgeE7>(image, size, md5, settings);
    default:
      if(cart_enhanced_type(type))
        return make_unique<CartridgeEnhanced>(image, size, md5, settings, type);
      return nullptr;  // The remaining types have already been handled
  }
}
