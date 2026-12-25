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
  #include "Device.hxx"
  #include "Base.hxx"

  // Flags for access types
  #define DISASM_CODE  Device::CODE
  #define DISASM_DATA  Device::DATA
  #define DISASM_WRITE Device::WRITE
  #define DISASM_NONE  Device::NONE
#else
  // Flags for access types
  #define DISASM_CODE  0
  #define DISASM_DATA  0
  #define DISASM_WRITE 0
  #define DISASM_NONE  0
#endif
#include "Settings.hxx"
#include "Vec.hxx"

#include "Cart.hxx"
#include "TIA.hxx"
#include "M6532.hxx"
#include "System.hxx"
#include "M6502.hxx"
#include "DispatchResult.hxx"
#include "exception/EmulationWarning.hxx"
#include "exception/FatalEmulationError.hxx"

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
M6502::M6502(const Settings& settings)
  : mySettings{settings}
{
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void M6502::install(System& system)
{
  // Remember which system I'm installed in
  mySystem = &system;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void M6502::reset()
{
  // Clear the execution status flags
  myExecutionStatus = 0;

  // Set registers to random or default values
  const bool devSettings = mySettings.getBool("dev.settings");
  const string& cpurandom = mySettings.getString(devSettings ? "dev.cpurandom" : "plr.cpurandom");
  SP = BSPF::containsIgnoreCase(cpurandom, "S") ?
          rng_next(mySystem->randGenerator()) : 0xfd;
  A  = BSPF::containsIgnoreCase(cpurandom, "A") ?
          rng_next(mySystem->randGenerator()) : 0x00;
  X  = BSPF::containsIgnoreCase(cpurandom, "X") ?
          rng_next(mySystem->randGenerator()) : 0x00;
  Y  = BSPF::containsIgnoreCase(cpurandom, "Y") ?
          rng_next(mySystem->randGenerator()) : 0x00;
  PS(BSPF::containsIgnoreCase(cpurandom, "P") ?
          rng_next(mySystem->randGenerator()) : 0x20);

  icycles = 0;

  // Load PC from the reset vector
  PC = static_cast<uInt16>(mySystem->peek(0xfffc)) | (static_cast<uInt16>(mySystem->peek(0xfffd)) << 8);

  myLastAddress = myLastPeekAddress = myLastPokeAddress =
    myLastPeekBaseAddress = myLastPokeBaseAddress = 0;
  myLastSrcAddressS = myLastSrcAddressA =
    myLastSrcAddressX = myLastSrcAddressY = -1;
  myDataAddressForPoke = 0;
  myFlags = DISASM_NONE;

  myHaltRequested = false;
  myGhostReadsTrap = mySettings.getBool("dbg.ghostreadstrap");
  myReadFromWritePortBreak = devSettings ? mySettings.getBool("dev.rwportbreak") : false;
  myWriteToReadPortBreak = devSettings ? mySettings.getBool("dev.wrportbreak") : false;
  myLogBreaks = mySettings.getBool("dbg.logbreaks");
  myLogTrace = mySettings.getBool("dbg.logtrace");

  myLastBreakCycle = ULLONG_MAX;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
inline uInt8 M6502::peek(uInt16 address, Device::AccessFlags flags)
{
  handleHalt();

  ////////////////////////////////////////////////
  // TODO - move this logic directly into CartAR
  if(address != myLastAddress)
  {
    ++myNumberOfDistinctAccesses;
    myLastAddress = address;
  }
  ////////////////////////////////////////////////
  mySystem->incrementCycles(SYSTEM_CYCLES_PER_CPU);
  icycles += SYSTEM_CYCLES_PER_CPU;
  myFlags = flags;
  const uInt8 result = mySystem->peek(address, flags);
  myLastPeekAddress = address;

#ifdef DEBUGGER_SUPPORT
  if(myReadTraps.isInitialized() && myReadTraps.isSet(address)
     && (myGhostReadsTrap || flags != DISASM_NONE))
  {
    myLastPeekBaseAddress = Debugger::getBaseAddress(myLastPeekAddress, true); // mirror handling
    const int cond = evalCondTraps();
    if(cond > -1)
    {
      myJustHitReadTrapFlag = true;
      stringstream msg;
      msg << "RTrap" << (flags == DISASM_NONE ? "G[" : "[") << Common::Base::HEX2 << cond << "]"
        << (myTrapCondNames[cond].empty() ? ": " : "If: {" + myTrapCondNames[cond] + "} ");
      myHitTrapInfo.message = msg.str();
      myHitTrapInfo.address = address;
    }
  }
#endif  // DEBUGGER_SUPPORT

  return result;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
inline void M6502::poke(uInt16 address, uInt8 value, Device::AccessFlags flags)
{
  ////////////////////////////////////////////////
  // TODO - move this logic directly into CartAR
  if(address != myLastAddress)
  {
    ++myNumberOfDistinctAccesses;
    myLastAddress = address;
  }
  ////////////////////////////////////////////////
  mySystem->incrementCycles(SYSTEM_CYCLES_PER_CPU);
  icycles += SYSTEM_CYCLES_PER_CPU;
  mySystem->poke(address, value, flags);
  myLastPokeAddress = address;

#ifdef DEBUGGER_SUPPORT
  if(myWriteTraps.isInitialized() && myWriteTraps.isSet(address))
  {
    myLastPokeBaseAddress = Debugger::getBaseAddress(myLastPokeAddress, false); // mirror handling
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
#endif  // DEBUGGER_SUPPORT
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void M6502::requestHalt()
{
  if (!myOnHaltCallback) throw runtime_error("onHaltCallback not configured");
  myHaltRequested = true;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
inline void M6502::handleHalt()
{
  if (myHaltRequested) {
    myOnHaltCallback();
    myHaltRequested = false;
  }
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void M6502::execute(uInt64 cycles, DispatchResult& result)
{
  _execute(cycles, result);

#ifdef DEBUGGER_SUPPORT
  // Debugger hack: this ensures that stepping a "STA WSYNC" will actually end at the
  // beginning of the next line (otherwise, the next instruction would be stepped in order for
  // the halt to take effect). This is safe because as we know that the next cycle will be a read
  // cycle anyway.
  handleHalt();
#endif

  // Make sure that the hardware state matches the current system clock. This is necessary
  // to maintain a consistent state for the debugger after stepping and to make sure
  // that audio samples are generated for the whole timeslice.
  tia_update_emulation(mySystem->tia().core());
  mySystem->m6532().updateEmulation();
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
bool M6502::execute(uInt64 cycles)
{
  DispatchResult result;

  execute(cycles, result);

  return result.isSuccess();
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
// NOLINTNEXTLINE (readability-function-size)
inline void M6502::_execute(uInt64 cycles, DispatchResult& result)
{
  myExecutionStatus = 0;

#ifdef DEBUGGER_SUPPORT
  tia_t* tia = mySystem->tia().core();
  M6532& riot = mySystem->m6532();
#endif

  const uInt64 previousCycles = mySystem->cycles();
  uInt64 currentCycles = 0;

  // Loop until execution is stopped or a fatal error occurs
  for(;;)
  {
    while (!myExecutionStatus && currentCycles < cycles * SYSTEM_CYCLES_PER_CPU)
    {
  #ifdef DEBUGGER_SUPPORT
      // Don't break if we haven't actually executed anything yet
      if (myLastBreakCycle != mySystem->cycles()) {
        if(myJustHitReadTrapFlag || myJustHitWriteTrapFlag)
        {
          const bool read = myJustHitReadTrapFlag;
          myJustHitReadTrapFlag = myJustHitWriteTrapFlag = false;

          myLastBreakCycle = mySystem->cycles();

          if(myLogBreaks)
            myDebugger->log(myHitTrapInfo.message);
          else
          {
            result.setDebugger(currentCycles, myHitTrapInfo.message + " ",
                               read ? "Read trap" : "Write trap",
                               myHitTrapInfo.address, read);
            return;
          }
        }

        if(myBreakPoints.isInitialized())
        {
          const uInt8 bank = mySystem->cart().getBank(PC);

          if(myBreakPoints.check(PC, bank))
          {
            myLastBreakCycle = mySystem->cycles();
            const uInt32 flags = myBreakPoints.get(PC, bank);

            // disable a one-shot breakpoint
            if(flags & BreakpointMap::ONE_SHOT)
            {
              myBreakPoints.erase(PC, bank);
              return;
            }
            else
            {
              if(myLogBreaks)
              {
                // Make sure that the TIA state matches the current system clock.
                // Else Scanlines, Cycles and Pixels are not updated for logging.
                tia_update_emulation(mySystem->tia().core());
                myDebugger->log("BP:");
              }
              else
              {
                ostringstream msg;

                msg << "BP: $" << Common::Base::HEX4 << PC << ", bank #"
                    << std::dec << static_cast<int>(bank);
                result.setDebugger(currentCycles, msg.str(), "Breakpoint");
                return;
              }
            }
          }
        }

        if(myTimer.isInitialized())
          myTimer.update(PC, mySystem->cart().getBank(PC), mySystem->cycles());

        const int cond = evalCondBreaks();
        if(cond > -1)
        {
          ostringstream msg;

          myLastBreakCycle = mySystem->cycles();

          if(myLogBreaks)
          {
            msg << "CBP[" << Common::Base::HEX2 << cond << "]:";
            myDebugger->log(msg.str());
          }
          else
          {
            msg << "CBP[" << Common::Base::HEX2 << cond << "]: " << myCondBreakNames[cond];
            result.setDebugger(currentCycles, msg.str(), "Conditional breakpoint");
            return;
          }
        }

        if(myLogTrace && myDebugger)
        {
          // Make sure that the TIA state matches the current system clock.
          // Else Scanlines, Cycles and Pixels are not updated for logging.
          tia_update_emulation(mySystem->tia().core());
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

      mySystem->cart().clearAllRAMAccesses();
  #endif  // DEBUGGER_SUPPORT

      // Reset the data poke address pointer
      myDataAddressForPoke = 0;

      try {
        uInt16 operandAddress = 0, intermediateAddress = 0;
        uInt8 operand = 0;

        icycles = 0;
    #ifdef DEBUGGER_SUPPORT
        const uInt16 oldPC = PC;

        // Only check for code in RAM execution if we have debugger support
        if(!mySystem->cart().canExecute(PC))
          FatalEmulationError::raise("cannot run code from cart RAM");
    #endif

        // Fetch instruction at the program counter
        IR = peek(PC++, DISASM_CODE);  // This address represents a code section

        // Call code to execute the instruction
        switch(IR)
        {
          // 6502 instruction emulation is generated by an M4 macro file
          #include "M6502.ins"

          default:
            FatalEmulationError::raise("invalid instruction");
        }

    #ifdef DEBUGGER_SUPPORT
        if(myReadFromWritePortBreak)
        {
          const uInt16 rwpAddr = mySystem->cart().getIllegalRAMReadAccess();
          if(rwpAddr)
          {
            ostringstream msg;
            msg << "RWP[@ $" << Common::Base::HEX4 << rwpAddr << "]: ";
            result.setDebugger(currentCycles, msg.str(), "Read from write port", oldPC);
            return;
          }
        }

        if (myWriteToReadPortBreak)
        {
          const uInt16 wrpAddr = mySystem->cart().getIllegalRAMWriteAccess();
          if (wrpAddr)
          {
            ostringstream msg;
            msg << "WRP[@ $" << Common::Base::HEX4 << wrpAddr << "]: ";
            result.setDebugger(currentCycles, msg.str(), "Write to read port", oldPC);
            return;
          }
        }
    #endif  // DEBUGGER_SUPPORT
      } catch (const FatalEmulationError& e) {
        myExecutionStatus |= FatalErrorBit;
        result.setMessage(e.what());
      } catch (const EmulationWarning& e) {
        result.setDebugger(currentCycles, e.what(), "Emulation exception", PC);
        return;
      }

      currentCycles = (mySystem->cycles() - previousCycles);

  #ifdef DEBUGGER_SUPPORT
      if(myStepStateByInstruction)
      {
        // Check out M6502::execute for an explanation.
        handleHalt();

        tia_update_emulation(tia);
        riot.updateEmulation();
      }
  #endif
    }

    // See if we need to handle an interrupt
    if((myExecutionStatus & MaskableInterruptBit) ||
        (myExecutionStatus & NonmaskableInterruptBit))
    {
      // Yes, so handle the interrupt
      interruptHandler();
    }

    // See if a fatal error has occurred
    if(myExecutionStatus & FatalErrorBit)
    {
      // Yes, so answer that something when wrong. The message has already been set when
      // the exception was handled.
      result.setFatal(currentCycles);
      return;
    }

    // See if execution has been stopped
    if(myExecutionStatus & StopExecutionBit)
    {
      // Yes, so answer that everything finished fine
      result.setOk(currentCycles);
      return;
    }

    if (currentCycles >= cycles * SYSTEM_CYCLES_PER_CPU) {
      result.setOk(currentCycles);
      return;
    }
  }
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void M6502::interruptHandler()
{
  // Handle the interrupt
  if((myExecutionStatus & MaskableInterruptBit) && !I)
  {
    mySystem->incrementCycles(7 * SYSTEM_CYCLES_PER_CPU);
    mySystem->poke(0x0100 + SP--, (PC - 1) >> 8);
    mySystem->poke(0x0100 + SP--, (PC - 1) & 0x00ff);
    mySystem->poke(0x0100 + SP--, PS() & (~0x10));
    D = false;
    I = true;
    PC = static_cast<uInt16>(mySystem->peek(0xFFFE)) | (static_cast<uInt16>(mySystem->peek(0xFFFF)) << 8);
  }
  else if(myExecutionStatus & NonmaskableInterruptBit)
  {
    mySystem->incrementCycles(7 * SYSTEM_CYCLES_PER_CPU);
    mySystem->poke(0x0100 + SP--, (PC - 1) >> 8);
    mySystem->poke(0x0100 + SP--, (PC - 1) & 0x00ff);
    mySystem->poke(0x0100 + SP--, PS() & (~0x10));
    D = false;
    PC = static_cast<uInt16>(mySystem->peek(0xFFFA)) | (static_cast<uInt16>(mySystem->peek(0xFFFB)) << 8);
  }

  // Clear the interrupt bits in myExecutionStatus
  myExecutionStatus &= ~(MaskableInterruptBit | NonmaskableInterruptBit);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
bool M6502::save(serializer_t* out) const
{
  serializer_put_byte(out, A);    // Accumulator
  serializer_put_byte(out, X);    // X index register
  serializer_put_byte(out, Y);    // Y index register
  serializer_put_byte(out, SP);   // Stack Pointer
  serializer_put_byte(out, IR);   // Instruction register
  serializer_put_short(out, PC);  // Program Counter

  serializer_put_bool(out, N);    // N flag for processor status register
  serializer_put_bool(out, V);    // V flag for processor status register
  serializer_put_bool(out, B);    // B flag for processor status register
  serializer_put_bool(out, D);    // D flag for processor status register
  serializer_put_bool(out, I);    // I flag for processor status register
  serializer_put_bool(out, notZ); // Z flag complement for processor status register
  serializer_put_bool(out, C);    // C flag for processor status register

  serializer_put_byte(out, myExecutionStatus);

  // Indicates the number of distinct memory accesses
  serializer_put_int(out, myNumberOfDistinctAccesses);
  // Indicates the last addresses which were accessed
  serializer_put_short(out, myLastAddress);
  serializer_put_short(out, myLastPeekAddress);
  serializer_put_short(out, myLastPokeAddress);
  serializer_put_short(out, myDataAddressForPoke);
  serializer_put_int(out, myLastSrcAddressS);
  serializer_put_int(out, myLastSrcAddressA);
  serializer_put_int(out, myLastSrcAddressX);
  serializer_put_int(out, myLastSrcAddressY);
  serializer_put_byte(out, myFlags);

  serializer_put_bool(out, myHaltRequested);
  serializer_put_long(out, myLastBreakCycle);

  return serializer_ok(out);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
bool M6502::load(serializer_t* in)
{
  A = serializer_get_byte(in);    // Accumulator
  X = serializer_get_byte(in);    // X index register
  Y = serializer_get_byte(in);    // Y index register
  SP = serializer_get_byte(in);   // Stack Pointer
  IR = serializer_get_byte(in);   // Instruction register
  PC = serializer_get_short(in);  // Program Counter

  N = serializer_get_bool(in);    // N flag for processor status register
  V = serializer_get_bool(in);    // V flag for processor status register
  B = serializer_get_bool(in);    // B flag for processor status register
  D = serializer_get_bool(in);    // D flag for processor status register
  I = serializer_get_bool(in);    // I flag for processor status register
  notZ = serializer_get_bool(in); // Z flag complement for processor status register
  C = serializer_get_bool(in);    // C flag for processor status register

  myExecutionStatus = serializer_get_byte(in);

  // Indicates the number of distinct memory accesses
  myNumberOfDistinctAccesses = serializer_get_int(in);
  // Indicates the last addresses which were accessed
  myLastAddress = serializer_get_short(in);
  myLastPeekAddress = serializer_get_short(in);
  myLastPokeAddress = serializer_get_short(in);
  myDataAddressForPoke = serializer_get_short(in);
  myLastSrcAddressS = serializer_get_int(in);
  myLastSrcAddressA = serializer_get_int(in);
  myLastSrcAddressX = serializer_get_int(in);
  myLastSrcAddressY = serializer_get_int(in);
  myFlags = serializer_get_byte(in);

  myHaltRequested = serializer_get_bool(in);
  myLastBreakCycle = serializer_get_long(in);

  #ifdef DEBUGGER_SUPPORT
  updateStepStateByInstruction();
  #endif

  return serializer_ok(in);
}

#ifdef DEBUGGER_SUPPORT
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
  myStepStateByInstruction =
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
