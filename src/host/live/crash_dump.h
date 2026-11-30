#pragma once
// The crash dump (K10 H1, real-machine cases): a small minidump of the process, written beside kamata.log when the program crashes, so that a player can hand it over and a developer can open it. It holds the
// threads' stacks, the loaded modules and the memory those stacks point at (MiniDumpWithIndirectlyReferencedMemory: a few MB, not the whole process); it holds no files of the game. It stays on the player's
// machine: nothing is sent anywhere. Windows only (DbgHelp); elsewhere nothing is written.
#include <cstddef>
#include <cstdint>
#include <string>

namespace kamata::host::live {

// How many crash dumps stay in the folder: the newest ones; a crash that repeats at every start must not fill the disk (K10 review N4).
inline constexpr std::size_t kCrashDumpsKept = 10;

// The moment and the process a dump is named for.
struct CrashDumpStamp {
  unsigned year = 0, month = 0, day = 0, hour = 0, minute = 0, second = 0, millisecond = 0;
  std::uint32_t processId = 0;
};

// `kamata-crash-<yyyymmdd>-<hhmmss>-<mmm>-p<process id>.dmp`, the time in UTC: unique to the millisecond and the process, and sorting by name sorts by time.
std::string crashDumpName(const CrashDumpStamp& stamp);

// Whether `name` is a file name `crashDumpName` makes (the only files `pruneCrashDumps` may delete).
bool isCrashDumpName(const std::string& name);

// Deletes the oldest crash dumps in `directory` (by name: the time is in it) until `keep` are left. Files of any other name stay; a file that cannot be deleted is left. Returns how many were deleted.
std::size_t pruneCrashDumps(const std::string& directory, std::size_t keep);

// Writes a dump named by `crashDumpName` in `directory` (never over a file: a name that exists is a failure), prunes the older ones (`kCrashDumpsKept`) and returns the new path, or an empty string when it could
// not be written (no folder, no room). `exceptionPointers` is the system's EXCEPTION_POINTERS of a fault (an opaque pointer here), or null for a stop that has none (an exception nothing caught: the dump holds every thread's stack, with no exception record). The dump is written by a thread of its own, with a stack of its own, while the caller
// waits: a stack overflow leaves the faulting thread with no room to write it (the main thread keeps 256 KB for the filter, `reportCrashes`; another thread's overflow may still end without a dump).
std::string writeMiniDump(const std::string& directory, void* exceptionPointers);

// The folder a file path is in (its text up to the last separator; "." when it has none).
std::string directoryOf(const std::string& path);

}  // namespace kamata::host::live
