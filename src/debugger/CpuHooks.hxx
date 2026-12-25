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

#ifndef CPU_HOOKS_HXX
#define CPU_HOOKS_HXX

class Cartridge;
class Debugger;

#include "bspf.hxx"
#include "Expression.hxx"
#include "TrapArray.hxx"
#include "BreakpointMap.hxx"
#include "TimerMap.hxx"
#include "m6502.h"

/**
  What the debugger hangs on the CPU: break points, traps and timers.  The CPU
  calls it through its hooks, so it must not run any more once this is gone.

  @author  Bradford W. Mott
*/
class CpuHooks
{
  public:
    CpuHooks(Debugger& debugger, m6502_t* cpu, Cartridge& cart);

  public:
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

  private:
    // What the CPU calls before and after each instruction and bus access
    enum m6502_hook_result beforeInstruction(dispatch_result_t* result, uInt64 currentCycles);
    bool afterInstruction(dispatch_result_t* result, uInt64 currentCycles, uInt16 oldPC);
    void peeked(uInt16 address, system_access_flags_t flags);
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

    Debugger& myDebugger;
    m6502_t* const myCPU;
    Cartridge& myCart;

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

  private:
    // Following constructors and assignment operators not supported
    CpuHooks() = delete;
    CpuHooks(const CpuHooks&) = delete;
    CpuHooks(CpuHooks&&) = delete;
    CpuHooks& operator=(const CpuHooks&) = delete;
    CpuHooks& operator=(CpuHooks&&) = delete;
};

#endif
