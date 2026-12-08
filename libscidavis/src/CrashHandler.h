#ifndef TORIGRAPH_CRASH_HANDLER_H
#define TORIGRAPH_CRASH_HANDLER_H

#include <QString>

namespace ToriGraphCrash {

// Installs a lightweight process-wide crash dump writer on Windows (MiniDumpWriteDump).
// Automatically skips installation when AddressSanitizer is active or when
// TORIGRAPH_DISABLE_CRASH_DUMP=1 is set in the environment.
// Safe to call multiple times.
void installCrashHandler();

// Returns true if the unhandled exception minidump filter is currently installed.
bool isCrashHandlerInstalled();

// Returns the directory where crash minidumps (.dmp) are written, or an empty string if disabled.
QString crashDumpDirectory();

// Debug aid for the crash-dump pipeline: when TORIGRAPH_CRASH_SELFTEST is "seh" (access
// violation), "cxx" (uncaught C++ exception), "abort" (std::abort, as qFatal does) or "stack"
// (stack overflow), crashes the process that way on purpose. Does nothing when the variable is
// unset or has another value.
void runCrashSelfTestIfRequested();

} // namespace ToriGraphCrash

#endif // TORIGRAPH_CRASH_HANDLER_H
