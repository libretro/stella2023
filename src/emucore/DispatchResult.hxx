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

#ifndef DISPATCH_RESULT_HXX
#define DISPATCH_RESULT_HXX

#include "bspf.hxx"
#include "dispatch_result.h"

/**
  The dispatch_result_t with the names its methods used to have, for the
  classes that are still C++.
*/
class DispatchResult : public dispatch_result_t
{
  public:
    enum class Status {
      invalid = DISPATCH_INVALID, ok = DISPATCH_OK,
      debugger = DISPATCH_DEBUGGER, fatal = DISPATCH_FATAL
    };

  public:
    DispatchResult() { dispatch_result_init(this); }

    Status getStatus() const { return static_cast<Status>(status); }

    uInt64 getCycles() const { return cycles; }

    string getMessage() const { return message; }

    int getAddress() const { return address; }

    bool wasReadTrap() const { return was_read_trap; }

    string getToolTip() const { return tooltip; }

    bool isSuccess() const { return dispatch_result_is_success(this); }

    void setOk(uInt64 used) { dispatch_result_set_ok(this, used); }

    void setDebugger(uInt64 used, string_view text = "",
                     string_view tip = "", int addr = -1,
                     bool readTrap = true)
    {
      status = DISPATCH_DEBUGGER;
      cycles = used;
      setMessage(text);
      const size_t length = std::min(tip.size(), sizeof(tooltip) - 1);
      memcpy(tooltip, tip.data(), length);
      tooltip[length] = '\0';
      address = addr;
      was_read_trap = readTrap;
    }

    void setFatal(uInt64 used) { dispatch_result_set_fatal(this, used); }

    void setMessage(string_view text)
    {
      const size_t length = std::min(text.size(), sizeof(message) - 1);
      memcpy(message, text.data(), length);
      message[length] = '\0';
    }
};

#endif // DISPATCH_RESULT_HXX
