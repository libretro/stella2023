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

#ifdef DEBUGGER_SUPPORT
  #include "Debugger.hxx"
  #include "Expression.hxx"
  #include "Base.hxx"
#endif
#include "Settings.hxx"
#include "Vec.hxx"

#include "Cart.hxx"
#include "TIA.hxx"
#include "M6532.hxx"
#include "System.hxx"
#include "M6502.hxx"

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
M6502::M6502(const Settings& settings)
  : mySettings{settings}
{
  m6502_init(this);

  host = this;
  config = [] (void* self, m6502_config_t* cfg) {
    const Settings& s = static_cast<M6502*>(self)->mySettings;
    const bool devSettings = s.getBool("dev.settings");
    const string& cpurandom = s.getString(devSettings ? "dev.cpurandom" : "plr.cpurandom");

    cfg->random_sp = BSPF::containsIgnoreCase(cpurandom, "S");
    cfg->random_a  = BSPF::containsIgnoreCase(cpurandom, "A");
    cfg->random_x  = BSPF::containsIgnoreCase(cpurandom, "X");
    cfg->random_y  = BSPF::containsIgnoreCase(cpurandom, "Y");
    cfg->random_ps = BSPF::containsIgnoreCase(cpurandom, "P");

    cfg->ghost_reads_trap = s.getBool("dbg.ghostreadstrap");
    cfg->read_from_write_port_break = devSettings ? s.getBool("dev.rwportbreak") : false;
    cfg->write_to_read_port_break = devSettings ? s.getBool("dev.wrportbreak") : false;
    cfg->log_breaks = s.getBool("dbg.logbreaks");
    cfg->log_trace = s.getBool("dbg.logtrace");
  };

#ifdef DEBUGGER_SUPPORT
  before_instruction = [] (void* self, dispatch_result_t* result, uInt64 currentCycles) {
    return static_cast<M6502*>(self)->beforeInstruction(
        *static_cast<DispatchResult*>(result), currentCycles);
  };
  after_instruction = [] (void* self, dispatch_result_t* result, uInt64 currentCycles,
                          uInt16 oldPC) {
    return static_cast<M6502*>(self)->afterInstruction(
        *static_cast<DispatchResult*>(result), currentCycles, oldPC);
  };
  m6502_t::peeked = [] (void* self, uInt16 address, system_access_flags_t flags) {
    static_cast<M6502*>(self)->peeked(address, flags);
  };
  m6502_t::poked = [] (void* self, uInt16 address) {
    static_cast<M6502*>(self)->poked(address);
  };
#endif
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void M6502::install(System& system)
{
  m6502_install(this, &system);
}

#ifdef DEBUGGER_SUPPORT
// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void M6502::peeked(uInt16 address, Device::AccessFlags flags)
{
  if(myReadTraps.isInitialized() && myReadTraps.isSet(address)
     && (ghost_reads_trap || flags != Device::NONE))
  {
    last_peek_base_address = Debugger::getBaseAddress(last_peek_address, true); // mirror handling
    const int cond = evalCondTraps();
    if(cond > -1)
    {
      myJustHitReadTrapFlag = true;
      stringstream msg;
      msg << "RTrap" << (flags == Device::NONE ? "G[" : "[") << Common::Base::HEX2 << cond << "]"
        << (myTrapCondNames[cond].empty() ? ": " : "If: {" + myTrapCondNames[cond] + "} ");
      myHitTrapInfo.message = msg.str();
      myHitTrapInfo.address = address;
    }
  }
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void M6502::poked(uInt16 address)
{
  if(myWriteTraps.isInitialized() && myWriteTraps.isSet(address))
  {
    last_poke_base_address = Debugger::getBaseAddress(last_poke_address, false); // mirror handling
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
enum m6502_hook_result M6502::beforeInstruction(DispatchResult& result,
                                                 uInt64 currentCycles)
{
  System& mySystem = *static_cast<System*>(system);
  const uInt16 PC = pc;

  // Don't break if we haven't actually executed anything yet
  if (last_break_cycle != mySystem.cycles()) {
    if(myJustHitReadTrapFlag || myJustHitWriteTrapFlag)
    {
      const bool read = myJustHitReadTrapFlag;
      myJustHitReadTrapFlag = myJustHitWriteTrapFlag = false;

      last_break_cycle = mySystem.cycles();

      if(log_breaks)
        myDebugger->log(myHitTrapInfo.message);
      else
      {
        result.setDebugger(currentCycles, myHitTrapInfo.message + " ",
                           read ? "Read trap" : "Write trap",
                           myHitTrapInfo.address, read);
        return M6502_HOOK_RETURN;
      }
    }

    if(myBreakPoints.isInitialized())
    {
      const uInt8 bank = mySystem.cart().getBank(PC);

      if(myBreakPoints.check(PC, bank))
      {
        last_break_cycle = mySystem.cycles();
        const uInt32 flags = myBreakPoints.get(PC, bank);

        // disable a one-shot breakpoint
        if(flags & BreakpointMap::ONE_SHOT)
        {
          myBreakPoints.erase(PC, bank);
          return M6502_HOOK_RETURN;
        }
        else
        {
          if(log_breaks)
          {
            // Make sure that the TIA state matches the current system clock.
            // Else Scanlines, Cycles and Pixels are not updated for logging.
            tia_update_emulation(mySystem.tia().core());
            myDebugger->log("BP:");
          }
          else
          {
            ostringstream msg;

            msg << "BP: $" << Common::Base::HEX4 << PC << ", bank #"
                << std::dec << static_cast<int>(bank);
            result.setDebugger(currentCycles, msg.str(), "Breakpoint");
            return M6502_HOOK_RETURN;
          }
        }
      }
    }

    if(myTimer.isInitialized())
      myTimer.update(PC, mySystem.cart().getBank(PC), mySystem.cycles());

    const int cond = evalCondBreaks();
    if(cond > -1)
    {
      ostringstream msg;

      last_break_cycle = mySystem.cycles();

      if(log_breaks)
      {
        msg << "CBP[" << Common::Base::HEX2 << cond << "]:";
        myDebugger->log(msg.str());
      }
      else
      {
        msg << "CBP[" << Common::Base::HEX2 << cond << "]: " << myCondBreakNames[cond];
        result.setDebugger(currentCycles, msg.str(), "Conditional breakpoint");
        return M6502_HOOK_RETURN;
      }
    }

    if(log_trace && myDebugger)
    {
      // Make sure that the TIA state matches the current system clock.
      // Else Scanlines, Cycles and Pixels are not updated for logging.
      tia_update_emulation(mySystem.tia().core());
      myDebugger->log("trace");
    }
  }

  const int cond = evalCondSaveStates();
  if(cond > -1)
  {
    ostringstream msg;
    msg << "conditional savestate [" << Common::Base::HEX2 << cond << "]";
    myDebugger->addState(msg.str());
  }

  mySystem.cart().clearAllRAMAccesses();

  if(!mySystem.cart().canExecute(PC))
  {
    result.setMessage("cannot run code from cart RAM");
    return M6502_HOOK_FATAL;
  }

  return M6502_HOOK_CONTINUE;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
bool M6502::afterInstruction(DispatchResult& result, uInt64 currentCycles,
                             uInt16 oldPC)
{
  System& mySystem = *static_cast<System*>(system);

  if(read_from_write_port_break)
  {
    const uInt16 rwpAddr = mySystem.cart().getIllegalRAMReadAccess();
    if(rwpAddr)
    {
      ostringstream msg;
      msg << "RWP[@ $" << Common::Base::HEX4 << rwpAddr << "]: ";
      result.setDebugger(currentCycles, msg.str(), "Read from write port", oldPC);
      return true;
    }
  }

  if (write_to_read_port_break)
  {
    const uInt16 wrpAddr = mySystem.cart().getIllegalRAMWriteAccess();
    if (wrpAddr)
    {
      ostringstream msg;
      msg << "WRP[@ $" << Common::Base::HEX4 << wrpAddr << "]: ";
      result.setDebugger(currentCycles, msg.str(), "Write to read port", oldPC);
      return true;
    }
  }

  return false;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void M6502::attach(Debugger& debugger)
{
  // Remember the debugger for this microprocessor
  myDebugger = &debugger;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
uInt32 M6502::addCondBreak(Expression* e, string_view name, bool oneShot)
{
  myCondBreaks.emplace_back(e);
  myCondBreakNames.emplace_back(name);

  updateStepStateByInstruction();

  return static_cast<uInt32>(myCondBreaks.size() - 1);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
bool M6502::delCondBreak(uInt32 idx)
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
void M6502::clearCondBreaks()
{
  myCondBreaks.clear();
  myCondBreakNames.clear();

  updateStepStateByInstruction();
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
const StringList& M6502::getCondBreakNames() const
{
  return myCondBreakNames;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
uInt32 M6502::addCondSaveState(Expression* e, string_view name)
{
  myCondSaveStates.emplace_back(e);
  myCondSaveStateNames.emplace_back(name);

  updateStepStateByInstruction();

  return static_cast<uInt32>(myCondSaveStates.size() - 1);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
bool M6502::delCondSaveState(uInt32 idx)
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
void M6502::clearCondSaveStates()
{
  myCondSaveStates.clear();
  myCondSaveStateNames.clear();

  updateStepStateByInstruction();
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
const StringList& M6502::getCondSaveStateNames() const
{
  return myCondSaveStateNames;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
uInt32 M6502::addCondTrap(Expression* e, string_view name)
{
  myTrapConds.emplace_back(e);
  myTrapCondNames.emplace_back(name);

  updateStepStateByInstruction();

  return static_cast<uInt32>(myTrapConds.size() - 1);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
bool M6502::delCondTrap(uInt32 idx)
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
void M6502::clearCondTraps()
{
  myTrapConds.clear();
  myTrapCondNames.clear();

  updateStepStateByInstruction();
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
const StringList& M6502::getCondTrapNames() const
{
  return myTrapCondNames;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void M6502::updateStepStateByInstruction()
{
  step_state_by_instruction =
    !myCondBreaks.empty() || !myCondSaveStates.empty() || !myTrapConds.empty();
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
uInt32 M6502::addTimer(uInt16 fromAddr, uInt16 toAddr,
                       uInt8 fromBank, uInt8 toBank,
                       bool mirrors, bool anyBank)
{
  return myTimer.add(fromAddr, toAddr, fromBank, toBank, mirrors, anyBank);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
uInt32 M6502::addTimer(uInt16 addr, uInt8 bank,
                       bool mirrors, bool anyBank)
{
  return myTimer.add(addr, bank, mirrors, anyBank);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
bool M6502::delTimer(uInt32 idx)
{
  return myTimer.erase(idx);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void M6502::clearTimers()
{
  myTimer.clear();
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void M6502::resetTimers()
{
  myTimer.reset();
}

#endif  // DEBUGGER_SUPPORT
