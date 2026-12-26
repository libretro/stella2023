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

#ifndef OSYSTEM_HXX
#define OSYSTEM_HXX

class Console;
class Debugger;
class CommandMenu;
class DialogContainer;
class HighScoresMenu;
class Launcher;
class MessageMenu;
class OptionsMenu;
class PlusRomsMenu;
class TimeMachine;

#include "FSNode.hxx"
#include "EventHandler.hxx"
#include "FrameBuffer.hxx"
#include "PropsSet.hxx"
#include "Settings.hxx"
#include "app.h"
#include "bspf.hxx"

/**
  The contents of a ROM file, which are lent for as long as this is there.
*/
class RomImage
{
  public:
    RomImage() = default;
    explicit RomImage(const fs_data_t& data) : myData{data} { }
    RomImage(RomImage&& rom) noexcept : myData{std::exchange(rom.myData, fs_data_t{})} { }
    RomImage& operator=(RomImage&& rom) noexcept {
      std::swap(myData, rom.myData);
      return *this;
    }
    ~RomImage() { fs_data_close(&myData); }

    const uInt8* get() const { return myData.data; }
    bool operator!=(std::nullptr_t) const { return myData.data != nullptr; }

  private:
    fs_data_t myData{};

    RomImage(const RomImage&) = delete;
    RomImage& operator=(const RomImage&) = delete;
};

/**
  The dialogs, the launcher and the debugger, and what these use of the program
  (see app.h). It is made by app_gui_new().

  @author  Stephen Anthony
*/
class OSystem
{
  public:
    explicit OSystem(app_t* app);
    ~OSystem();

    // Everything else has to be there for these
    void createDialogs();
    void consoleOpened();
    void consoleClosing();
    void controllersChanged();
    DialogContainer* dialogs(event_state state) const;

    app_t* app() const { return myApp; }

    EventHandler& eventHandler() { return myEventHandler; }
    FrameBuffer& frameBuffer()   { return myFrameBuffer; }
    Settings& settings() const        { return Settings::of(&myApp->settings); }
    PropertiesSet& propSet() const    { return PropertiesSet::of(&myApp->known_roms); }
    sound_t* sound() const            { return myApp->sound; }
    audio_settings_t& audioSettings() { return myApp->audio_settings; }
    state_manager_t* states() const   { return &myApp->states; }
    image_reader_t* images()          { return &myApp->images; }
    snapshots_t* snapshots()          { return &myApp->snapshots; }
    const store_t* store() const      { return myApp->store; }
  #ifdef CHEATCODE_SUPPORT
    cheats_t* cheats() { return &myApp->cheats; }
  #endif

    // The console won't always exist, and the launcher doesn't count it
    Console& console() const        { return *myConsole; }
    console_t* consoleCore() const  { return myApp->console; }
    bool hasConsole() const         { return app_has_console(myApp); }

  #ifdef DEBUGGER_SUPPORT
    Debugger& debugger() const { return *myDebugger; }
  #endif
    MessageMenu& messageMenu() const  { return *myMessageMenu; }
    Launcher& launcher() const        { return *myLauncher; }
    TimeMachine& timeMachine() const  { return *myTimeMachine; }

    // Whether there are high scores for the current ROM, and where it has them;
    // to be freed in any case
    bool hasHighScores() const { return app_has_high_scores(myApp); }
    bool readHighScoreProps(high_score_props_t* props) const {
      return app_read_high_score_props(myApp, props);
    }

    // Directories and files
    const FSNode& baseDir() const   { return FSNode::of(&myApp->base_directory); }
    const FSNode& nvramDir() const  { return FSNode::of(&myApp->nvram_directory); }
    const FSNode& cfgDir() const    { return FSNode::of(&myApp->cfg_directory); }
    const FSNode& homeDir() const   { return FSNode::of(&myApp->home_directory); }
    const FSNode& userDir() const   { return FSNode::of(&myApp->user_directory); }
    const FSNode& romFile() const   { return FSNode::of(&myApp->rom); }
    const FSNode& snapshotLoadDir() { return FSNode::of(app_snapshot_load_directory(myApp)); }
    const FSNode& bezelDir()        { return FSNode::of(app_bezel_directory(myApp)); }
    void setUserDir(string_view path) { app_set_user_directory(myApp, string{path}.c_str()); }
    void setConfigPaths() { app_update_paths(myApp); }
    bool checkUserPalette() const { return app_has_user_palette(myApp, false); }

    /**
      Open the given ROM.  Also, the properties database is updated with a valid
      ROM name for this ROM (if necessary).

      @param rom    The file node of the ROM to open (contains path)
      @param md5    The md5 calculated from the ROM file
                    (will be recalculated if necessary)
      @param size   The size of the ROM
      @param error  Gets why it can't be used, or nullptr

      @return  The contents, or nothing if there was an error
    */
    RomImage openROM(const FSNode& rom, string& md5, size_t& size,
                     const char** error = nullptr);

    // The MD5 of a ROM (if valid), otherwise EmptyString
    static string getROMMD5(const FSNode& rom);

    // Play a ROM; returns an error message, or an EmptyString
    string createConsole(const FSNode& rom, string_view md5 = "") {
      const char* const error = app_open_rom(myApp, rom.core(), string{md5}.c_str());
      return error ? error : "";
    }
    bool reloadConsole(bool nextrom = true) { return !app_reload_rom(myApp, nextrom); }
    void createFrameBuffer() { app_open_window(myApp); }

    void saveConfig() { app_save(myApp); }
    void toggleTimeMachine() { state_manager_toggle_recording(&myApp->states, myApp->console); }

    string features() const  { return myApp->features; }
    string buildInfo() const { return myApp->build; }

  private:
    app_t* const myApp;
    EventHandler myEventHandler;
    FrameBuffer myFrameBuffer;

    unique_ptr<Console> myConsole;
  #ifdef DEBUGGER_SUPPORT
    unique_ptr<Debugger> myDebugger;
  #endif
    unique_ptr<OptionsMenu> myOptionsMenu;
    unique_ptr<CommandMenu> myCommandMenu;
    unique_ptr<HighScoresMenu> myHighScoresMenu;
    unique_ptr<Launcher> myLauncher;
    unique_ptr<MessageMenu> myMessageMenu;
    unique_ptr<PlusRomsMenu> myPlusRomMenu;
    unique_ptr<TimeMachine> myTimeMachine;

    // Following constructors and assignment operators not supported
    OSystem() = delete;
    OSystem(const OSystem&) = delete;
    OSystem(OSystem&&) = delete;
    OSystem& operator=(const OSystem&) = delete;
    OSystem& operator=(OSystem&&) = delete;
};

#endif
