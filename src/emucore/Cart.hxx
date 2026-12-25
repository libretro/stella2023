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

#ifndef CARTRIDGE_HXX
#define CARTRIDGE_HXX

class Properties;
class FSNode;
class CartDebugWidget;
class CartRamWidget;
class GuiObject;
class Settings;

#include <functional>

#include "bspf.hxx"
#include "Device.hxx"
#include "cartridge.h"
#ifdef DEBUGGER_SUPPORT
  namespace GUI {
    class Font;
  }
#endif

/**
  A cartridge is a device which contains the machine code for a
  game and handles any bankswitching performed by the cartridge.

  This is how the C++ part of the program sees one. The cartridge itself is
  the 'cartridge_t' in core(), whatever its kind, and the system calls that
  directly.
*/
class Cartridge : public Device
{
  public:
    using StartBankFromPropsFunc = std::function<int()>;

    /**
      Callback type for general cart messages
    */
    using messageCallback = std::function<void(const string&)>;

    // Maximum size of a ROM cart that Stella can support
    static constexpr size_t maxSize() { return 512_KB; }

  public:
    /**
      Create a new cartridge

      @param image     The ROM image, which is copied
      @param size      The size of the ROM image
      @param md5       The md5sum of the ROM image
      @param settings  A reference to the various settings (read-only)
      @param type      The bankswitch scheme
      @param path      The file it comes from, for those that go on reading it
    */
    Cartridge(const ByteBuffer& image, size_t size, string_view md5,
              const Settings& settings, bankswitch_type type, string_view path);
    ~Cartridge() override;

    cartridge_t* core() const { return myCore; }

    /**
      Set/query some information about this cartridge.
    */
    void setAbout(string_view about, string_view type, string_view id);
    const string& about() const { return myAbout; }
    const string& detectedType() const { return myDetectedType; }
    const string& multiCartID() const  { return myMultiCartID;  }

    /**
      Save the internal (patched) ROM image.

      @param out  The output file to save the image
    */
    bool saveROM(const FSNode& out) const;

    /**
      Saves or loads state that isn't part of what 'save' writes.  A frontend
      that undoes frames has to undo it as well.
    */
    void saveCarried(serializer_t* out) const {
      if(ops().save_carried) ops().save_carried(myCore, out);
    }
    void loadCarried(serializer_t* in) {
      if(ops().load_carried) ops().load_carried(myCore, in);
    }

    /**
      Lock/unlock bankswitching and other hotspot capabilities. The debugger
      will lock the hotspots before querying the cart state, otherwise reading
      values could inadvertantly cause e.g. a bankswitch to occur.
    */
    void lockHotspots()   { myCore->hotspots_locked = true;  }
    void unlockHotspots() { myCore->hotspots_locked = false; }
    bool hotspotsLocked() const { return myCore->hotspots_locked; }

    void enableRandomHotspots(bool enable) { myCore->random_hotspots = enable; }

    /**
      Get the default startup bank for a cart.  This is the bank where
      the system will look at address 0xFFFC to determine where to
      start running code.

      @return  The startup bank
    */
    uInt16 startBank() const { return myCore->start_bank; }

    /**
      Set the function to use when we want to query the 'Cartridge.StartBank'
      ROM property.
    */
    void setStartBankFromPropsFunc(const StartBankFromPropsFunc& func) {
      myStartBankFromPropsFunc = func;
    }

    /**
      Answer whether the bank has changed since the last time this
      method was called.

      @return  Whether the bank was changed
    */
    bool bankChanged();

    /**
      Query the internal RAM size of the cart.

      @return The internal RAM size
    */
    uInt32 internalRamSize() const;

    /**
      Read a byte from cart internal RAM.

      @return The value of the interal RAM byte
    */
    uInt8 internalRamGetValue(uInt16 addr) const;

    /**
      Answer whether this is a PlusROM cart.  Note that until the
      initialize method has been called, this will always return false.

      @return  Whether this is actually a PlusROM cart
    */
    bool isPlusROM() const { return plus_rom_is_valid(&myCore->plus_rom); }

    /**
      Set the callback for displaying messages
    */
    void setMessageCallback(const messageCallback& callback)
    {
      myMsgCallback = callback;
    }

  #ifdef DEBUGGER_SUPPORT
    /**
      To be called at the start of each instruction.
      Clears information about all accesses to cart RAM.
    */
    void clearAllRAMAccesses() {
      myCore->ram_read_count = 0;
      myCore->ram_write_access = 0;
    }

    /**
      To be called at the end of each instruction.
      Answers whether an access in the last instruction cycle generated
      an illegal read RAM access.

      @return  Address of illegal access if one occurred, else 0
    */
    inline uInt16 getIllegalRAMReadAccess() const {
      return myCore->ram_read_count > 0 ? myCore->ram_reads[0] : 0;
    }

    /**
      To be called at the end of each instruction.
      Answers whether an access in the last instruction cycle generated
      an illegal RAM write access.

      @return  Address of illegal access if one occurred, else 0
    */
    inline uInt16 getIllegalRAMWriteAccess() const { return myCore->ram_write_access; }

    /**
      Query the access counters

      @return  The access counters as comma separated string
    */
    string getAccessCounters() const override;

    /**
      Determine the bank's origin

      @param bank  The bank to query
      @param PC    The current PC
      @return  The origin of the bank
    */
    uInt16 bankOrigin(uInt16 bank, uInt16 PC = 0) const;
  #endif

  public:
    void install(System& system) override;
    void reset() override { ops().reset(myCore); }
    void consoleChanged(ConsoleTiming timing) override {
      device()->console_changed(myCore, static_cast<unsigned>(timing));
    }

    bool save(serializer_t* out) const override { return ops().save(myCore, out); }
    bool load(serializer_t* in) override { return ops().load(myCore, in); }

    uInt8 peek(uInt16 address) override { return ops().peek(myCore, address); }
    bool poke(uInt16 address, uInt8 value) override {
      return ops().poke(myCore, address, value);
    }

    /**
      Set the specified bank.

      @param bank     The bank that should be installed in the system
      @param segment  The segment the bank should be using

      @return  true, if bank has changed
    */
    bool bank(uInt16 bank, uInt16 segment = 0) {
      return ops().bank(myCore, bank, segment);
    }

    /**
      Get the current bank for the provided address. Carts which have only
      one bank (either real or virtual) always report that bank as zero.

      @param address  Query the bank used for this specific address, which
                      only makes sense for some carts
    */
    uInt16 getBank(uInt16 address = 0) const { return ops().get_bank(myCore, address); }

    /**
      Get the current bank for a bank segment.

      @param segment  The segment to get the bank for
    */
    uInt16 getSegmentBank(uInt16 segment = 0) const {
      return ops().segments ? ops().segments->bank(myCore, segment) : getBank();
    }

    /**
      Query the number of ROM 'banks' supported by the cartridge.  Note that
      each scheme basically defines what a 'bank' is.
    */
    uInt16 romBankCount() const { return ops().bank_count(myCore); }

    /**
      Query the number of RAM 'banks' supported by the cartridge.
    */
    uInt16 ramBankCount() const {
      return ops().segments ? ops().segments->ram_bank_count(myCore) : 0;
    }

    /**
      Query whether the current PC allows code execution.

      @return  true, if code execution is allowed
    */
    bool canExecute(uInt16 PC) const {
      return !ops().segments || ops().segments->can_execute(myCore, PC);
    }

    /**
      Get the number of segments supported by the cartridge.
    */
    uInt16 segmentCount() const {
      return ops().segments ? ops().segments->count(myCore) : 1;
    }

    /**
      Get the size of a bank.

      @param bank  The bank to get the size for
      @return  The bank's size
    */
    uInt16 bankSize(uInt16 bank = 0) const;

    /**
      Patch the cartridge ROM.

      @param address  The ROM address to patch
      @param value    The value to place into the address
      @return    Success or failure of the patch operation
    */
    bool patch(uInt16 address, uInt8 value) { return ops().patch(myCore, address, value); }

    /**
      Access the internal ROM image for this cartridge.

      @param size  Set to the size of the internal ROM image data
      @return  A reference to the internal ROM image data
    */
    const uInt8* getImage(size_t& size) const { return ops().image(myCore, &size); }

    /**
      Get a descriptor for the cart name.

      @return The name of the cart
    */
    string name() const { return myCore->name; }

    /**
      Informs the cartridge about the name of the nvram file it will
      use; not all carts support this.

      @param path  The full path of the nvram file
    */
    void setNVRamFile(string_view path) {
      if(ops().set_nvram_file) ops().set_nvram_file(myCore, string{path}.c_str());
    }

  #ifdef DEBUGGER_SUPPORT
    /**
      Get optional debugger widget responsible for displaying info about the cart.
      This can be used when the debugWidget runs out of space.
    */
    CartDebugWidget* infoWidget(GuiObject* boss, const GUI::Font& lfont,
                                const GUI::Font& nfont, int x, int y, int w, int h);

    /**
      Get debugger widget responsible for accessing the inner workings
      of the cart.
    */
    CartDebugWidget* debugWidget(GuiObject* boss, const GUI::Font& lfont,
                                 const GUI::Font& nfont, int x, int y, int w, int h);
  #endif

  private:
    const cartridge_ops_t& ops() const { return *myCore->ops; }

  private:
    // Settings class for the application
    const Settings& mySettings;

    // The cartridge itself
    cartridge_t* const myCore;

    // Callback to output messages
    messageCallback myMsgCallback{nullptr};

    // Contains various info about this cartridge
    // This needs to be stored separately from child classes, since
    // sometimes the information in both do not match
    // (ie, detected type could be '2in1' while name of cart is '4K')
    string myAbout, myDetectedType, myMultiCartID;

    // Used when we want the 'Cartridge.StartBank' ROM property
    StartBankFromPropsFunc myStartBankFromPropsFunc;

    // Following constructors and assignment operators not supported
    Cartridge() = delete;
    Cartridge(const Cartridge&) = delete;
    Cartridge(Cartridge&&) = delete;
    Cartridge& operator=(const Cartridge&) = delete;
    Cartridge& operator=(Cartridge&&) = delete;
};

#endif
