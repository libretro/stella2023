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

#ifndef PHOSPHOR_HANDLER_HXX
#define PHOSPHOR_HANDLER_HXX

#include "bspf.hxx"

/**
  The settings of the phosphor effect (see picture.h), and their values.
*/
namespace PhosphorHandler
{
  inline constexpr const char* SETTING_MODE = "tv.phosphor";
  inline constexpr const char* SETTING_BLEND = "tv.phosblend";

  inline constexpr string_view VALUE_BYROM = "byrom";
  inline constexpr string_view VALUE_ALWAYS = "always";
  inline constexpr string_view VALUE_AUTO_ON = "autoon";
  inline constexpr string_view VALUE_AUTO = "auto";
} // namespace PhosphorHandler

#endif // PHOSPHOR_HANDLER_HXX
