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

#include "Base.hxx"
#include "Cart.hxx"
#include "Debugger.hxx"
#include "Vec.hxx"
#include "tia.h"
#include "CpuHooks.hxx"

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
CpuHooks::CpuHooks(Debugger& debugger, m6502_t* cpu, Cartridge& cart)
  : myDebugger{debugger},
    myCPU{cpu},
    myCart{cart}
{
  cpu->hook_data = this;
  cpu->before_instruction = [] (void* self, dispatch_result_t* result, uint64_t currentCycles) {
    return static_cast<CpuHooks*>(self)->beforeInstruction(result, currentCycles);
  };
  cpu->after_instruction = [] (void* self, dispatch_result_t* result, uint64_t currentCycles,
                               uint16_t oldPC) {
    return static_cast<CpuHooks*>(self)->afterInstruction(result, currentCycles, oldPC);
  };
  cpu->peeked = [] (void* self, uint16_t address, system_access_flags_t flags) {
    static_cast<CpuHooks*>(self)->peeked(address, flags);
  };
  cpu->poked = [] (void* self, uint16_t address) {
    static_cast<CpuHooks*>(self)->poked(address);
  };
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void CpuHooks::peeked(uInt16 address, system_access_flags_t flags)
{
  if(myReadTraps.isInitialized() && myReadTraps.isSet(address)
     && (myCPU->ghost_reads_trap || flags != SYSTEM_ACCESS_NONE))
  {
    myCPU->last_peek_base_address = Debugger::getBaseAddress(myCPU->last_peek_address, true); // mirror handling
    const int cond = evalCondTraps();
    if(cond > -1)
    {
      myJustHitReadTrapFlag = true;
      stringstream msg;
      msg << "RTrap" << (flags == SYSTEM_ACCESS_NONE ? "G[" : "[") << Common::Base::HEX2 << cond << "]"
        << (myTrapCondNames[cond].empty() ? ": " : "If: {" + myTrapCondNames[cond] + "} ");
      myHitTrapInfo.message = msg.str();
      myHitTrapInfo.address = address;
    }
  }
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void CpuHooks::poked(uInt16 address)
{
  if(myWriteTraps.isInitialized() && myWriteTraps.isSet(address))
  {
    myCPU->last_poke_base_address = Debugger::getBaseAddress(myCPU->last_poke_address, false); // mirror handling
    const int cond = evalCondTraps();
    if(cond > -1)
    {
      myJustHitWriteTrapFlag = true;
      stringstream msg;
      msg << "WTrap[" << Common::Base::HEX2 << cond << "]" << (myTrapCondNames[cond].empty() ? ":" : "If: {" + myTrapCondNames[cond] + "}");
      myHitTrapInfo.message = msg.str();
      myHitTrapInfo.address = address;
    }
  }
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
enum m6502_hook_result CpuHooks::beforeInstruction(dispatch_result_t* result,
                                                   uInt64 currentCycles)
{
  const uInt64 cycles = myCPU->system->cycles;
  const uInt16 PC = myCPU->pc;

  // Don't break if we haven't actually executed anything yet
  if (myCPU->last_break_cycle != cycles) {
    if(myJustHitReadTrapFlag || myJustHitWriteTrapFlag)
    {
      const bool read = myJustHitReadTrapFlag;
      myJustHitReadTrapFlag = myJustHitWriteTrapFlag = false;

      myCPU->last_break_cycle = cycles;

      if(myCPU->log_breaks)
        myDebugger.log(myHitTrapInfo.message);
      else
      {
        dispatch_result_set_debugger(result, currentCycles, (myHitTrapInfo.message + " ").c_str(),
                                     read ? "Read trap" : "Write trap", myHitTrapInfo.address, read);
        return M6502_HOOK_RETURN;
      }
    }

    if(myBreakPoints.isInitialized())
    {
      const uInt8 bank = myCart.getBank(PC);

      if(myBreakPoints.check(PC, bank))
      {
        myCPU->last_break_cycle = cycles;
        const uInt32 flags = myBreakPoints.get(PC, bank);

        // disable a one-shot breakpoint
        if(flags & BreakpointMap::ONE_SHOT)
        {
          myBreakPoints.erase(PC, bank);
          return M6502_HOOK_RETURN;
        }
        else
        {
          if(myCPU->log_breaks)
          {
            // Make sure that the TIA state matches the current system clock.
            // Else Scanlines, Cycles and Pixels are not updated for logging.
            tia_update_emulation(myCPU->system->tia);
            myDebugger.log("BP:");
          }
          else
          {
            ostringstream msg;

            msg << "BP: $" << Common::Base::HEX4 << PC << ", bank #"
                << std::dec << static_cast<int>(bank);
            dispatch_result_set_debugger(result, currentCycles, msg.str().c_str(),
                                         "Breakpoint", -1, true);
            return M6502_HOOK_RETURN;
          }
        }
      }
    }

    if(myTimer.isInitialized())
      myTimer.update(PC, myCart.getBank(PC), cycles);

    const int cond = evalCondBreaks();
    if(cond > -1)
    {
      ostringstream msg;

      myCPU->last_break_cycle = cycles;

      if(myCPU->log_breaks)
      {
        msg << "CBP[" << Common::Base::HEX2 << cond << "]:";
        myDebugger.log(msg.str());
      }
      else
      {
        msg << "CBP[" << Common::Base::HEX2 << cond << "]: " << myCondBreakNames[cond];
        dispatch_result_set_debugger(result, currentCycles, msg.str().c_str(),
                                     "Conditional breakpoint", -1, true);
        return M6502_HOOK_RETURN;
      }
    }

    if(myCPU->log_trace)
    {
      // Make sure that the TIA state matches the current system clock.
      // Else Scanlines, Cycles and Pixels are not updated for logging.
      tia_update_emulation(myCPU->system->tia);
      myDebugger.log("trace");
    }
  }

  const int cond = evalCondSaveStates();
  if(cond > -1)
  {
    ostringstream msg;
    msg << "conditional savestate [" << Common::Base::HEX2 << cond << "]";
    myDebugger.addState(msg.str());
  }

  myCart.clearAllRAMAccesses();

  if(!myCart.canExecute(PC))
  {
    strlcpy(result->message, "cannot run code from cart RAM", sizeof(result->message));
    return M6502_HOOK_FATAL;
  }

  return M6502_HOOK_CONTINUE;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
bool CpuHooks::afterInstruction(dispatch_result_t* result, uInt64 currentCycles,
                                uInt16 oldPC)
{
  if(myCPU->read_from_write_port_break)
  {
    const uInt16 rwpAddr = myCart.getIllegalRAMReadAccess();
    if(rwpAddr)
    {
      ostringstream msg;
      msg << "RWP[@ $" << Common::Base::HEX4 << rwpAddr << "]: ";
      dispatch_result_set_debugger(result, currentCycles, msg.str().c_str(),
                                   "Read from write port", oldPC, true);
      return true;
    }
  }

  if (myCPU->write_to_read_port_break)
  {
    const uInt16 wrpAddr = myCart.getIllegalRAMWriteAccess();
    if (wrpAddr)
    {
      ostringstream msg;
      msg << "WRP[@ $" << Common::Base::HEX4 << wrpAddr << "]: ";
      dispatch_result_set_debugger(result, currentCycles, msg.str().c_str(),
                                   "Write to read port", oldPC, true);
      return true;
    }
  }

  return false;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
uInt32 CpuHooks::addCondBreak(Expression* e, string_view name, bool oneShot)
{
  myCondBreaks.emplace_back(e);
  myCondBreakNames.emplace_back(name);

  updateStepStateByInstruction();

  return static_cast<uInt32>(myCondBreaks.size() - 1);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
bool CpuHooks::delCondBreak(uInt32 idx)
{
  if(idx < myCondBreaks.size())
  {
    Vec::removeAt(myCondBreaks, idx);
    Vec::removeAt(myCondBreakNames, idx);

    updateStepStateByInstruction();

    return true;
  }
  return false;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void CpuHooks::clearCondBreaks()
{
  myCondBreaks.clear();
  myCondBreakNames.clear();

  updateStepStateByInstruction();
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
const StringList& CpuHooks::getCondBreakNames() const
{
  return myCondBreakNames;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
uInt32 CpuHooks::addCondSaveState(Expression* e, string_view name)
{
  myCondSaveStates.emplace_back(e);
  myCondSaveStateNames.emplace_back(name);

  updateStepStateByInstruction();

  return static_cast<uInt32>(myCondSaveStates.size() - 1);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
bool CpuHooks::delCondSaveState(uInt32 idx)
{
  if(idx < myCondSaveStates.size())
  {
    Vec::removeAt(myCondSaveStates, idx);
    Vec::removeAt(myCondSaveStateNames, idx);

    updateStepStateByInstruction();

    return true;
  }
  return false;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void CpuHooks::clearCondSaveStates()
{
  myCondSaveStates.clear();
  myCondSaveStateNames.clear();

  updateStepStateByInstruction();
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
const StringList& CpuHooks::getCondSaveStateNames() const
{
  return myCondSaveStateNames;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
uInt32 CpuHooks::addCondTrap(Expression* e, string_view name)
{
  myTrapConds.emplace_back(e);
  myTrapCondNames.emplace_back(name);

  updateStepStateByInstruction();

  return static_cast<uInt32>(myTrapConds.size() - 1);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
bool CpuHooks::delCondTrap(uInt32 idx)
{
  if(idx < myTrapConds.size())
  {
    Vec::removeAt(myTrapConds, idx);
    Vec::removeAt(myTrapCondNames, idx);

    updateStepStateByInstruction();

    return true;
  }
  return false;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void CpuHooks::clearCondTraps()
{
  myTrapConds.clear();
  myTrapCondNames.clear();

  updateStepStateByInstruction();
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
const StringList& CpuHooks::getCondTrapNames() const
{
  return myTrapCondNames;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void CpuHooks::updateStepStateByInstruction()
{
  myCPU->step_state_by_instruction =
    !myCondBreaks.empty() || !myCondSaveStates.empty() || !myTrapConds.empty();
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
uInt32 CpuHooks::addTimer(uInt16 fromAddr, uInt16 toAddr,
                       uInt8 fromBank, uInt8 toBank,
                       bool mirrors, bool anyBank)
{
  return myTimer.add(fromAddr, toAddr, fromBank, toBank, mirrors, anyBank);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
uInt32 CpuHooks::addTimer(uInt16 addr, uInt8 bank,
                       bool mirrors, bool anyBank)
{
  return myTimer.add(addr, bank, mirrors, anyBank);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
bool CpuHooks::delTimer(uInt32 idx)
{
  return myTimer.erase(idx);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void CpuHooks::clearTimers()
{
  myTimer.clear();
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void CpuHooks::resetTimers()
{
  myTimer.reset();
}

