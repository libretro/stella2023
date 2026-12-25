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

#include <cmath>

#include "FSNode.hxx"
#include "Settings.hxx"
#include "logger.h"
#include "System.hxx"
#ifdef DEBUGGER_SUPPORT
  #include "Debugger.hxx"
  #include "Base.hxx"
  #include "Cart4A50Widget.hxx"
  #include "CartARWidget.hxx"
  #include "CartBUSInfoWidget.hxx"
  #include "CartBUSWidget.hxx"
  #include "CartCDFInfoWidget.hxx"
  #include "CartCDFWidget.hxx"
  #include "CartCMWidget.hxx"
  #include "CartCTYWidget.hxx"
  #include "CartDPCPlusWidget.hxx"
  #include "CartE7Widget.hxx"
  #include "CartEnhancedWidget.hxx"
#endif

#include "cart_mvc.h"
#include "Cart.hxx"

namespace {
  cartridge_t* newCore(bankswitch_type type)
  {
    cartridge_t* const core = cartridge_new(type);
    if(!core)
      throw std::bad_alloc();
    return core;
  }
} // namespace

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
Cartridge::Cartridge(const ByteBuffer& image, size_t size, string_view md5,
                     const Settings& settings, bankswitch_type type,
                     string_view path)
  : mySettings{settings},
    myCore{newCore(type)}
{
  const uInt32 seed =
    BSPF::stoi<16>(md5.substr(0, 8))  ^ BSPF::stoi<16>(md5.substr(8, 8)) ^
    BSPF::stoi<16>(md5.substr(16, 8)) ^ BSPF::stoi<16>(md5.substr(24, 8));

  cartridge_host_t config;

  config.data = this;
  config.config = [] (void* self, cartridge_config which) {
    const Cartridge* cart = static_cast<Cartridge*>(self);
    const Settings& s = cart->mySettings;
    const bool dev = s.getBool("dev.settings");

    switch(which)
    {
      case CARTRIDGE_RANDOM_RAM:
        return s.getBool(dev ? "dev.ramrandom" : "plr.ramrandom") ? 1 : 0;
      case CARTRIDGE_RANDOM_BANK:
        return s.getBool(dev ? "dev.bankrandom" : "plr.bankrandom") ? 1 : 0;
      case CARTRIDGE_START_BANK:
        return cart->myStartBankFromPropsFunc();
      case CARTRIDGE_DPC_PITCH:
        return s.getInt("audio.dpc_pitch");
      case CARTRIDGE_FAST_SC_BIOS:
        return s.getBool("fastscbios") ? 1 : 0;
      case CARTRIDGE_DEV_SETTINGS:
        return dev ? 1 : 0;
      case CARTRIDGE_ARM_TRAP_FATAL:
        return s.getBool("dev.thumb.trapfatal") ? 1 : 0;
      case CARTRIDGE_ARM_CYCLE_FACTOR:
        return static_cast<int>(std::lround(s.getFloat("dev.thumb.cyclefactor") * 1000000.));
      case CARTRIDGE_ARM_INC_CYCLES:
        return s.getBool("dev.thumb.inccycles") ? 1 : 0;
      case CARTRIDGE_ARM_CHIP:
        return s.getInt("dev.thumb.chiptype");
      case CARTRIDGE_ARM_MAM_MODE:
        return s.getInt("dev.thumb.mammode");
    }
    return 0;
  };

  plus_rom_host_t host;

  host.data = this;
  host.hotspots_locked = [] (void* self) {
    return static_cast<Cartridge*>(self)->hotspotsLocked();
  };
  host.identity = [] (void* self, char* id, char* nick, size_t size) {
    const Settings& s = static_cast<Cartridge*>(self)->mySettings;
    string value = s.getString("plusroms.id");

    if(value == EmptyString)
      value = s.getString("plusroms.fixedid");
    snprintf(id, size, "%s", value.c_str());
    snprintf(nick, size, "%s", s.getString("plusroms.nick").c_str());
  };
  host.message = [] (void* self, const char* text) {
    const Cartridge* cart = static_cast<Cartridge*>(self);

    if(cart->myMsgCallback)
      cart->myMsgCallback(text);
  };
  host.error = [] (void*, const char* text) {
    logger_error(text);
  };
  cartridge_init(myCore, seed, device(), &config, &host);
  myCore->random_hotspots = mySettings.getBool("dev.settings") && mySettings.getBool("dev.randomhs");

  if(!ops().setup(myCore, image.get(), size) ||
     (type == BS_MVC &&
      !cart_mvc_set_path(reinterpret_cast<cart_mvc_t*>(myCore), string{path}.c_str())))
  {
    cartridge_delete(myCore);
    throw std::bad_alloc();
  }
  cartridge_device(myCore, device());
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
Cartridge::~Cartridge()
{
  cartridge_delete(myCore);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void Cartridge::setAbout(string_view about, string_view type, string_view id)
{
  myAbout = about;
  myDetectedType = type;
  myMultiCartID = id;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
bool Cartridge::saveROM(const FSNode& out) const
{
  try
  {
    size_t size = 0;
    const uInt8* const image = getImage(size);
    if(size == 0)
    {
      cerr << "save not supported\n";
      return false;
    }
    out.write(image, size);
  }
  catch(...)
  {
    return false;
  }

  return true;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
bool Cartridge::bankChanged()
{
  const bool changed = myCore->bank_changed;
  myCore->bank_changed = false;
  return changed;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
uInt16 Cartridge::bankSize(uInt16 bank) const
{
  size_t size{0};
  getImage(size);

  return static_cast<uInt16>(
     std::min(size / romBankCount(), 4_KB)); // assuming that each bank has the same size
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
uInt32 Cartridge::internalRamSize() const
{
  size_t size = 0;
  if(ops().ram)
    ops().ram(myCore, &size);
  return static_cast<uInt32>(size);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
uInt8 Cartridge::internalRamGetValue(uInt16 addr) const
{
  size_t size = 0;
  const uInt8* const ram = ops().ram ? ops().ram(myCore, &size) : nullptr;
  return addr < size ? ram[addr] : 0;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void Cartridge::install(System& system)
{
  mySystem = &system;
  device()->install(myCore, &system);
}

#ifdef DEBUGGER_SUPPORT
// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
string Cartridge::getAccessCounters() const
{
  ostringstream out;
  uInt32 offset = 0;

  for(uInt16 bank = 0; bank < romBankCount(); ++bank)
  {
    const uInt16 origin = bankOrigin(bank);
    const uInt16 bankSize = this->bankSize(bank);

    out << "Bank " << Common::Base::toString(bank, Common::Base::Fmt::_10_8) << " / 0.."
      << Common::Base::toString(romBankCount() - 1, Common::Base::Fmt::_10_8) << " reads:\n";
    for(uInt16 addr = 0; addr < bankSize; ++addr)
    {
      out << Common::Base::HEX4 << (addr | origin) << ","
        << Common::Base::toString(myCore->rom_access_counter[offset + addr], Common::Base::Fmt::_10_8) << ", ";
    }
    out << "\n";
    out << "Bank " << Common::Base::toString(bank, Common::Base::Fmt::_10_8) << " / 0.."
      << Common::Base::toString(romBankCount() - 1, Common::Base::Fmt::_10_8) << " writes:\n";
    for(uInt16 addr = 0; addr < bankSize; ++addr)
    {
      out << Common::Base::HEX4 << (addr | origin) << ","
        << Common::Base::toString(myCore->rom_access_counter[offset + addr + myCore->access_size], Common::Base::Fmt::_10_8) << ", ";
    }
    out << "\n";

    offset += bankSize;
  }

  return out.str();
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
uInt16 Cartridge::bankOrigin(uInt16 bank, uInt16 PC) const
{
  // Isolate the high 3 address bits, count them, include the PC if provided
  // and select the most frequent to define the bank origin
  // TODO: origin for banks smaller than 4K
  constexpr int intervals = 0x8000 / 0x100;
  const uInt32 offset = bank * bankSize();
  //uInt16 addrMask = (4_KB - 1) & ~(bankSize(bank) - 1);
  //int addrShift = 0;
  std::array<uInt16, intervals> count; // up to 128 256 byte interval origins

  //if(addrMask)
  //  addrShift = log(addrMask) / log(2);
  //addrMask;

  count.fill(0);
  if(PC)
    count[PC >> 13]++;
  for(uInt16 addr = 0x0000; addr < bankSize(bank); ++addr)
  {
    const Device::AccessFlags flags = myCore->rom_access_base[offset + addr];
    // only count really accessed addresses
    if(flags & ~Device::ROW)
    {
      //uInt16 addrBit = addr >> addrShift;
      count[(flags & Device::HADDR) >> 13]++;
    }
  }
  uInt16 max = 0, maxIdx = 0;
  for(int idx = 0; idx < intervals; ++idx)
  {
    if(count[idx] > max)
    {
      max = count[idx];
      maxIdx = idx;
    }
  }
  return maxIdx << 13 | 0x1000; //| (offset & 0xfff);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
CartDebugWidget* Cartridge::debugWidget(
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
  return CartridgeEnhancedWidget::create(boss, lfont, nfont, x, y, w, h, *this);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
CartDebugWidget* Cartridge::infoWidget(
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
