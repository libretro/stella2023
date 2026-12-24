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

#include "Logger.hxx"

#ifdef __LIB_RETRO__
extern void libretro_logger(int log_level, const char *string);
#endif

#ifdef HAVE_THREADS
namespace {
  struct QueuedMessage
  {
    retro_mpsc_node_t node;  // comes first, the queue hands out nodes
    string text;
    Logger::Level level;
  };
} // namespace
#endif

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
Logger::Logger()
{
#ifdef HAVE_THREADS
  retro_mpsc_init(&myQueue);
  retro_atomic_int_init(&myToken, 0);
#endif
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
Logger& Logger::instance()
{
  static Logger loggerInstance;

  return loggerInstance;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void Logger::log(string_view message, Level level)
{
  instance().logMessage(message, level);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void Logger::error(string_view message)
{
  instance().logMessage(message, Level::ERR);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void Logger::info(string_view message)
{
  instance().logMessage(message, Level::INFO);
}
// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void Logger::debug(string_view message)
{
  instance().logMessage(message, Level::DEBUG);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void Logger::logMessage(string_view message, Level level)
{
#ifdef HAVE_THREADS
  auto* queued = new QueuedMessage{{nullptr}, string{message}, level};

  retro_mpsc_push(&myQueue, &queued->node);

  // Nobody waits here: a thread that finds the token taken leaves its message
  // to the holder, who looks at the queue again after giving the token back.
  while(!retro_mpsc_empty(&myQueue) && !retro_atomic_exchange_int(&myToken, 1))
  {
    retro_mpsc_node_t* node = retro_mpsc_take_all(&myQueue);

    while(node)
    {
      queued = reinterpret_cast<QueuedMessage*>(node);
      node = node->next;
      writeMessage(queued->text, queued->level);
      delete queued;
    }
    retro_atomic_exchange_int(&myToken, 0);
  }
#else
  writeMessage(message, level);
#endif
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void Logger::writeMessage(string_view message, Level level)
{
#ifdef __LIB_RETRO__
  libretro_logger(static_cast<int>(level), string{message}.c_str());
#endif

  if(level == Logger::Level::ERR)
  {
    cout << message << '\n' << std::flush;
    myLogMessages += message;
    myLogMessages += "\n";
  }
  else if(static_cast<int>(level) <= myLogLevel ||
          level == Logger::Level::ALWAYS)
  {
    if(myLogToConsole)
      cout << message << '\n' << std::flush;
    myLogMessages += message;
    myLogMessages += "\n";
  }
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void Logger::setLogParameters(int logLevel, bool logToConsole)
{
  if(logLevel >= static_cast<int>(Level::MIN) &&
     logLevel <= static_cast<int>(Level::MAX))
  {
    myLogLevel = logLevel;
    myLogToConsole = logToConsole;
  }
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void Logger::setLogParameters(Level logLevel, bool logToConsole)
{
  setLogParameters(static_cast<int>(logLevel), logToConsole);
}
