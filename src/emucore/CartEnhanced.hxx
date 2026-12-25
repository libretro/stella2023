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

#ifndef CARTRIDGEENHANCED_HXX
#define CARTRIDGEENHANCED_HXX

#include "bspf.hxx"
#include "Cart.hxx"
#include "cart_enhanced.h"

/**
  A cartridge of one of the schemes in 'cart_enhanced.c', as the C++ part of
  the program sees it. The system calls the C functions directly.
*/
class CartridgeEnhanced : public Cartridge, public cart_enhanced_t
{
  public:
    CartridgeEnhanced(const ByteBuffer& image, size_t size, string_view md5,
                      const Settings& settings, bankswitch_type type);
    ~CartridgeEnhanced() override;

    bankswitch_type bankswitchType() const { return myType; }
    uInt16 hotspot() const { return type->hotspot; }

    void install(System& system) override;
    void reset() override { cart_enhanced_reset(this); }
    void consoleChanged(ConsoleTiming timing) override {
      cart_enhanced_console_changed(this, static_cast<unsigned>(timing));
    }

    bool bank(uInt16 bank, uInt16 segment = 0) override {
      return cart_enhanced_bank(this, bank, segment);
    }
    uInt16 getBank(uInt16 address = 0) const override {
      return cart_enhanced_get_bank(this, address);
    }
    uInt16 getSegmentBank(uInt16 segment = 0) const override {
      return cart_enhanced_segment_bank(this, segment);
    }
    uInt16 romBankCount() const override { return cart_enhanced_bank_count(this); }
    uInt16 ramBankCount() const override { return ram_bank_count; }
    uInt16 segmentCount() const override { return bank_segments; }
    bool canExecute(uInt16 PC) const override { return cart_enhanced_can_execute(this, PC); }

    bool patch(uInt16 address, uInt8 value) override {
      return cart_enhanced_patch(this, address, value);
    }
    const uInt8* getImage(size_t& imageSize) const override {
      imageSize = size;
      return image;
    }

    bool save(serializer_t* out) const override { return cart_enhanced_save(this, out); }
    bool load(serializer_t* in) override { return cart_enhanced_load(this, in); }
    void saveCarried(serializer_t* out) const override { cart_enhanced_save_carried(this, out); }
    void loadCarried(serializer_t* in) override { cart_enhanced_load_carried(this, in); }

    string name() const override { return type->name; }
    void setNVRamFile(string_view path) override {
      cart_fa2_set_flash_file(this, string{path}.c_str());
    }

    uInt8 peek(uInt16 address) override { return cart_enhanced_peek(this, address); }
    bool poke(uInt16 address, uInt8 value) override {
      return cart_enhanced_poke(this, address, value);
    }

  #ifdef DEBUGGER_SUPPORT
    CartDebugWidget* debugWidget(GuiObject* boss, const GUI::Font& lfont,
                                 const GUI::Font& nfont,
                                 int x, int y, int w, int h) override;
  #endif

  private:
    bankswitch_type myType{BS_AUTO};

  private:
    // Following constructors and assignment operators not supported
    CartridgeEnhanced() = delete;
    CartridgeEnhanced(const CartridgeEnhanced&) = delete;
    CartridgeEnhanced(CartridgeEnhanced&&) = delete;
    CartridgeEnhanced& operator=(const CartridgeEnhanced&) = delete;
    CartridgeEnhanced& operator=(CartridgeEnhanced&&) = delete;
};

#endif
