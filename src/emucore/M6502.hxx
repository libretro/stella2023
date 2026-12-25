//============================================================================
//
// MM     MM  6666  555555  0000   2222
// MMMM MMMM 66  66 55     00  00 22  22
// MM MMM MM 66     55     00  00     22
// MM  M  MM 66666  55555  00  00  22222  --  "A 6502 Microprocessor Emulator"
// MM     MM 66  66     55 00  00 22
// MM     MM 66  66 55  55 00  00 22
// MM     MM  6666   5555   0000  222222
//
// Copyright (c) 1995-2024 by Bradford W. Mott, Stephen Anthony
// and the Stella Team
//
// See the file "License.txt" for information on usage and redistribution of
// this file, and for a DISCLAIMER OF ALL WARRANTIES.
//============================================================================

#ifndef M6502_HXX
#define M6502_HXX

class Settings;
class System;

#ifdef DEBUGGER_SUPPORT
  class Debugger;
  class CpuDebug;

  #include "Expression.hxx"
  #include "TrapArray.hxx"
  #include "BreakpointMap.hxx"
  #include "TimerMap.hxx"
#endif

#include "bspf.hxx"
#include "Device.hxx"
#include "DispatchResult.hxx"
#include "m6502.h"

/**
  The CPU as the classes that are still C++ see it: the m6502_t itself with
  the names its methods used to have, the settings it reads on reset, and
  what the debugger hangs on it (break points, traps, timers), which is
  called from the CPU through its hooks.

  @author  Bradford W. Mott
*/
class M6502 : public m6502_t
{
  public:
    explicit M6502(const Settings& settings);

  public:
    void install(System& system);

    void reset() { m6502_reset(this); }

    void irq() { m6502_irq(this); }
    void nmi() { m6502_nmi(this); }

    void requestHalt() { m6502_request_halt(this); }
    void clearHaltRequest() { m6502_clear_halt_request(this); }

    void execute(uInt64 cycles, DispatchResult& result) {
      m6502_execute(this, cycles, &result);
    }
    bool execute(uInt64 cycles) { return m6502_execute(this, cycles, nullptr); }

    void stop() { m6502_stop(this); }

    bool fatalError() const { return m6502_fatal_error(this); }

    bool lastWasGhostPeek() const { return m6502_last_was_ghost_peek(this); }

    uInt16 lastReadAddress() const { return last_peek_address; }
    uInt16 lastWriteAddress() const { return last_poke_address; }
    uInt16 lastReadBaseAddress() const { return last_peek_base_address; }
    uInt16 lastWriteBaseAddress() const { return last_poke_base_address; }
    uInt16 lastDataAddressForPoke() const { return data_address_for_poke; }

    Int32 lastSrcAddressS() const { return last_src_address_s; }
    Int32 lastSrcAddressA() const { return last_src_address_a; }
    Int32 lastSrcAddressX() const { return last_src_address_x; }
    Int32 lastSrcAddressY() const { return last_src_address_y; }

    uInt32 distinctAccesses() const { return number_of_distinct_accesses; }

    bool save(serializer_t* out) const { return m6502_save(this, out); }
    bool load(serializer_t* in) { return m6502_load(this, in); }

    uInt8 PS() const { return m6502_ps(this); }
    void PS(uInt8 ps) { m6502_set_ps(this, ps); }

#ifdef DEBUGGER_SUPPORT
  public:
    void attach(Debugger& debugger);

    TrapArray& readTraps() { return myReadTraps; }
    TrapArray& writeTraps() { return myWriteTraps; }

    BreakpointMap& breakPoints() { return myBreakPoints; }

    // methods for 'breakif' handling
    uInt32 addCondBreak(Expression* e, string_view name, bool oneShot = false);
    bool delCondBreak(uInt32 idx);
    void clearCondBreaks();
    const StringList& getCondBreakNames() const;

    // methods for 'savestateif' handling
    uInt32 addCondSaveState(Expression* e, string_view name);
    bool delCondSaveState(uInt32 idx);
    void clearCondSaveStates();
    const StringList& getCondSaveStateNames() const;

    // methods for 'trapif' handling
    uInt32 addCondTrap(Expression* e, string_view name);
    bool delCondTrap(uInt32 idx);
    void clearCondTraps();
    const StringList& getCondTrapNames() const;

    // methods for 'timer' handling:
    uInt32 addTimer(uInt16 fromAddr, uInt16 toAddr, uInt8 fromBank, uInt8 toBank,
                    bool mirrors, bool anyBank);
    uInt32 addTimer(uInt16 addr, uInt8 bank, bool mirrors, bool anyBank);
    bool delTimer(uInt32 idx);
    void clearTimers();
    void resetTimers();
    uInt32 numTimers() const { return myTimer.size(); }
    const TimerMap::Timer& getTimer(uInt32 idx) const { return myTimer.get(idx); }

    void setGhostReadsTrap(bool enable) { ghost_reads_trap = enable; }
    void setReadFromWritePortBreak(bool enable) { read_from_write_port_break = enable; }
    void setWriteToReadPortBreak(bool enable) { write_to_read_port_break = enable; }
    void setLogBreaks(bool enable) { log_breaks = enable; }
    bool getLogBreaks() const { return log_breaks; }
    void setLogTrace(bool enable) { log_trace = enable; }
    bool getLogTrace() const { return log_trace; }

  private:
    // What the CPU calls before and after each instruction and bus access
    enum m6502_hook_result beforeInstruction(DispatchResult& result, uInt64 currentCycles);
    bool afterInstruction(DispatchResult& result, uInt64 currentCycles, uInt16 oldPC);
    void peeked(uInt16 address, Device::AccessFlags flags);
    void poked(uInt16 address);

    void updateStepStateByInstruction();

    Int32 evalCondBreaks() {
      for(Int32 i = static_cast<Int32>(myCondBreaks.size()) - 1; i >= 0; --i)
        if(myCondBreaks[i]->evaluate())
          return i;

      return -1; // no break hit
    }

    Int32 evalCondSaveStates()
    {
      for(Int32 i = static_cast<Int32>(myCondSaveStates.size()) - 1; i >= 0; --i)
        if(myCondSaveStates[i]->evaluate())
          return i;

      return -1; // no save state point hit
    }

    Int32 evalCondTraps()
    {
      for(Int32 i = static_cast<Int32>(myTrapConds.size()) - 1; i >= 0; --i)
        if(myTrapConds[i]->evaluate())
          return i;

      return -1; // no trapif hit
    }

    /// Pointer to the debugger for this processor or the null pointer
    Debugger* myDebugger{nullptr};

    // Addresses for which the specified action should occur
    TrapArray myReadTraps, myWriteTraps;

    // Did we just now hit a trap?
    bool myJustHitReadTrapFlag{false};
    bool myJustHitWriteTrapFlag{false};
    struct HitTrapInfo {
      string message;
      int address{0};
    };
    HitTrapInfo myHitTrapInfo;

    BreakpointMap myBreakPoints;
    vector<unique_ptr<Expression>> myCondBreaks;
    StringList myCondBreakNames;
    vector<unique_ptr<Expression>> myCondSaveStates;
    StringList myCondSaveStateNames;
    vector<unique_ptr<Expression>> myTrapConds;
    StringList myTrapCondNames;

    TimerMap myTimer;
#endif  // DEBUGGER_SUPPORT

  private:
    /// Reference to the settings
    const Settings& mySettings;

  private:
    // Following constructors and assignment operators not supported
    M6502() = delete;
    M6502(const M6502&) = delete;
    M6502(M6502&&) = delete;
    M6502& operator=(const M6502&) = delete;
    M6502& operator=(M6502&&) = delete;
};

#endif
