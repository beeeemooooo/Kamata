#pragma once
// The crash report (K10 H1, real-machine cases): written beside kamata.log when the program crashes, so that a player can hand it over and a developer can open it. It stays on the player's machine: nothing is sent
// anywhere. Windows writes a small minidump (`.dmp`, DbgHelp): the threads' stacks, the loaded modules and the memory those stacks point at (MiniDumpWithIndirectlyReferencedMemory: a few MB, not the whole process);
// it holds no files of the game. The Mac writes a text report from a signal handler (`.txt`, crash_dump_mac.cpp). The names and the pruning below are both platforms'; only the extension differs.
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace kamata::host::live {

// How many crash dumps stay in the folder: the newest ones; a crash that repeats at every start must not fill the disk (K10 review N4).
inline constexpr std::size_t kCrashDumpsKept = 10;

// The moment and the process a dump is named for.
struct CrashDumpStamp {
  unsigned year = 0, month = 0, day = 0, hour = 0, minute = 0, second = 0, millisecond = 0;
  std::uint32_t processId = 0;
};

// `kamata-crash-<yyyymmdd>-<hhmmss>-<mmm>-p<process id><extension>` (the extension with its dot: ".dmp" on Windows, ".txt" on the Mac), the time in UTC: unique to the millisecond and the process, and sorting by
// name sorts by time.
std::string crashDumpName(const CrashDumpStamp& stamp, std::string_view extension);

// The same name written into `out` (`capacity` bytes, the NUL kept; cut if it does not fit) and its length, with no allocation and no library formatting: safe inside a signal handler.
std::size_t formatCrashDumpName(const CrashDumpStamp& stamp, std::string_view extension, char* out, std::size_t capacity);

// Whether `name` is a file name `crashDumpName` makes with `extension` (the only files `pruneCrashDumps` may delete).
bool isCrashDumpName(const std::string& name, std::string_view extension);

// Deletes the oldest crash reports with `extension` in `directory` (by name: the time is in it) until `keep` are left. Files of any other name stay; a file that cannot be deleted is left. Returns how many were deleted.
std::size_t pruneCrashDumps(const std::string& directory, std::size_t keep, std::string_view extension);

// Writes a dump named by `crashDumpName` in `directory` (never over a file: a name that exists is a failure), prunes the older ones (`kCrashDumpsKept`) and returns the new path, or an empty string when it could
// not be written (no folder, no room). `exceptionPointers` is the system's EXCEPTION_POINTERS of a fault (an opaque pointer here), or null for a stop that has none (an exception nothing caught: the dump holds every thread's stack, with no exception record). The dump is written by a thread of its own, with a stack of its own, while the caller
// waits: a stack overflow leaves the faulting thread with no room to write it (the main thread keeps 256 KB for the filter, `reportCrashes`; another thread's overflow may still end without a dump).
std::string writeMiniDump(const std::string& directory, void* exceptionPointers);

// The Mac's crash report (crash_dump_mac.cpp; not defined on Windows): installs handlers for SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGABRT and SIGTRAP that write `kamata-crash-<time>-p<pid>.txt` in `directory`
// (the raw frame addresses first, then their symbols) and then let the system's crash reporter have the process. The older reports beyond `kCrashDumpsKept` are pruned at the install. `logPath` is named in the
// report. The handler is async-signal-safe but for the symbol lookup, which comes last; the alternate stack that a stack overflow needs is the calling thread's (the main thread's) alone.
void installSignalCrashReport(const std::string& directory, const std::string& logPath);

// The folder a file path is in (its text up to the last separator; "." when it has none).
std::string directoryOf(const std::string& path);

}  // namespace kamata::host::live
