/*============================================================================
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
//==========================================================================*/

#include "System.hxx"
#include "cart_mvc.h"
#include "CartView.hxx"
#ifdef DEBUGGER_SUPPORT
  #include "Cart4A50Widget.hxx"
  #include "CartARWidget.hxx"
  #include "CartBUSWidget.hxx"
  #include "CartBUSInfoWidget.hxx"
  #include "CartCDFWidget.hxx"
  #include "CartCDFInfoWidget.hxx"
  #include "CartCMWidget.hxx"
  #include "CartCTYWidget.hxx"
  #include "CartDPCPlusWidget.hxx"
  #include "CartE7Widget.hxx"
#endif

namespace {
  cartridge_t* newCore(const cartridge_ops_t* ops)
  {
    cartridge_t* const core = cartridge_new(ops);
    if(!core)
      throw std::bad_alloc();
    return core;
  }
} // namespace

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
CartridgeView::CartridgeView(const ByteBuffer& image, size_t size,
                             string_view md5, const Settings& settings,
                             const cartridge_ops_t* ops, string_view path)
  : Cartridge(settings, md5, newCore(ops), true)
{
  if(!ops->setup(myCore, image.get(), size) ||
     (ops == &cart_mvc_ops &&
      !cart_mvc_set_path(reinterpret_cast<cart_mvc_t*>(myCore), string{path}.c_str())))
    throw std::bad_alloc();

  cartridge_device(myCore, device());
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void CartridgeView::install(System& system)
{
  mySystem = &system;
  device()->install(myCore, &system);
}

#ifdef DEBUGGER_SUPPORT
// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
CartDebugWidget* CartridgeView::debugWidget(
  GuiObject* boss, const GUI::Font& lfont, const GUI::Font& nfont,
  int x, int y, int w, int h)
{
  const cartridge_ops_t* const ops = myCore->ops;

  if(ops == &cart_4a50_ops)
    return new Cartridge4A50Widget(boss, lfont, nfont, x, y, w, h, *this,
                                   *reinterpret_cast<cart_4a50_t*>(myCore));
  if(ops == &cart_ar_ops)
    return new CartridgeARWidget(boss, lfont, nfont, x, y, w, h, *this,
                                 *reinterpret_cast<cart_ar_t*>(myCore));
  if(ops == &cart_bus_ops)
    return new CartridgeBUSWidget(boss, lfont, nfont, x, y, w, h, *this,
                                  *reinterpret_cast<cart_bus_t*>(myCore));
  if(ops == &cart_cdf_ops)
    return new CartridgeCDFWidget(boss, lfont, nfont, x, y, w, h, *this,
                                  *reinterpret_cast<cart_cdf_t*>(myCore));
  if(ops == &cart_cm_ops)
    return new CartridgeCMWidget(boss, lfont, nfont, x, y, w, h, *this,
                                 *reinterpret_cast<cart_cm_t*>(myCore));
  if(ops == &cart_cty_ops)
    return new CartridgeCTYWidget(boss, lfont, nfont, x, y, w, h, *this,
                                  *reinterpret_cast<cart_cty_t*>(myCore));
  if(ops == &cart_dpcp_ops)
    return new CartridgeDPCPlusWidget(boss, lfont, nfont, x, y, w, h, *this,
                                      *reinterpret_cast<cart_dpcp_t*>(myCore));
  if(ops == &cart_e7_ops)
    return new CartridgeE7Widget(boss, lfont, nfont, x, y, w, h, *this,
                                 *reinterpret_cast<cart_e7_t*>(myCore));
  return nullptr;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
CartDebugWidget* CartridgeView::infoWidget(
  GuiObject* boss, const GUI::Font& lfont, const GUI::Font& nfont,
  int x, int y, int w, int h)
{
  if(myCore->ops == &cart_bus_ops)
    return new CartridgeBUSInfoWidget(boss, lfont, nfont, x, y, w, h, *this,
                                      *reinterpret_cast<cart_bus_t*>(myCore));
  if(myCore->ops == &cart_cdf_ops)
    return new CartridgeCDFInfoWidget(boss, lfont, nfont, x, y, w, h, *this,
                                      *reinterpret_cast<cart_cdf_t*>(myCore));
  return nullptr;
}
#endif
