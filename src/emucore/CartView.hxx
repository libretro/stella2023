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

#ifndef CARTRIDGE_VIEW_HXX
#define CARTRIDGE_VIEW_HXX

#include "bspf.hxx"
#include "Cart.hxx"
#include "cartridge.h"

/**
  A cartridge that is in C, as the C++ part of the program sees it. The system
  calls the C functions directly.
*/
class CartridgeView : public Cartridge
{
  public:
    /**
      @param ops   The kind of cartridge
      @param path  The file it comes from, for those that go on reading it
    */
    CartridgeView(const ByteBuffer& image, size_t size, string_view md5,
                  const Settings& settings, const cartridge_ops_t* ops,
                  string_view path);
    ~CartridgeView() override = default;

    cartridge_t* core() const { return myCore; }

    void install(System& system) override;
    void reset() override { ops().reset(myCore); }
    void consoleChanged(ConsoleTiming timing) override {
      device()->console_changed(myCore, static_cast<unsigned>(timing));
    }

    bool bank(uInt16 bank, uInt16 segment = 0) override {
      return ops().bank(myCore, bank, segment);
    }
    uInt16 getBank(uInt16 address = 0) const override {
      return ops().get_bank(myCore, address);
    }
    uInt16 romBankCount() const override { return ops().bank_count(myCore); }

    bool patch(uInt16 address, uInt8 value) override {
      return ops().patch(myCore, address, value);
    }
    const uInt8* getImage(size_t& size) const override {
      return ops().image(myCore, &size);
    }

    bool save(serializer_t* out) const override { return ops().save(myCore, out); }
    bool load(serializer_t* in) override { return ops().load(myCore, in); }
    void saveCarried(serializer_t* out) const override {
      if(ops().save_carried) ops().save_carried(myCore, out);
    }
    void loadCarried(serializer_t* in) override {
      if(ops().load_carried) ops().load_carried(myCore, in);
    }

    uInt32 internalRamSize() const override {
      size_t size = 0;
      if(ops().ram) ops().ram(myCore, &size);
      return static_cast<uInt32>(size);
    }
    uInt8 internalRamGetValue(uInt16 addr) const override {
      size_t size = 0;
      const uInt8* const ram = ops().ram ? ops().ram(myCore, &size) : nullptr;
      return addr < size ? ram[addr] : 0;
    }

    string name() const override { return myCore->name; }
    void setNVRamFile(string_view path) override {
      if(ops().set_nvram_file) ops().set_nvram_file(myCore, string{path}.c_str());
    }

    uInt8 peek(uInt16 address) override { return ops().peek(myCore, address); }
    bool poke(uInt16 address, uInt8 value) override {
      return ops().poke(myCore, address, value);
    }

  #ifdef DEBUGGER_SUPPORT
    CartDebugWidget* debugWidget(GuiObject* boss, const GUI::Font& lfont,
                                 const GUI::Font& nfont,
                                 int x, int y, int w, int h) override;
    CartDebugWidget* infoWidget(GuiObject* boss, const GUI::Font& lfont,
                                const GUI::Font& nfont,
                                int x, int y, int w, int h) override;
  #endif

  private:
    const cartridge_ops_t& ops() const { return *myCore->ops; }

  private:
    // Following constructors and assignment operators not supported
    CartridgeView() = delete;
    CartridgeView(const CartridgeView&) = delete;
    CartridgeView(CartridgeView&&) = delete;
    CartridgeView& operator=(const CartridgeView&) = delete;
    CartridgeView& operator=(CartridgeView&&) = delete;
};

#endif
