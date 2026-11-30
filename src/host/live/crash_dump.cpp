#include "host/live/crash_dump.h"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <dbghelp.h>
#endif

#include "host/path_text.h"

namespace kamata::host::live {

namespace fs = std::filesystem;

namespace {

constexpr char kPrefix[] = "kamata-crash-";
constexpr char kSuffix[] = ".dmp";

bool digits(const std::string& text, std::size_t from, std::size_t count) {
  if (from + count > text.size()) return false;
  return std::all_of(text.begin() + static_cast<std::ptrdiff_t>(from), text.begin() + static_cast<std::ptrdiff_t>(from + count), [](char c) { return c >= '0' && c <= '9'; });
}

}  // namespace

std::string crashDumpName(const CrashDumpStamp& s) {
  char name[96];
  std::snprintf(name, sizeof name, "%s%04u%02u%02u-%02u%02u%02u-%03u-p%u%s", kPrefix, s.year, s.month, s.day, s.hour, s.minute, s.second, s.millisecond, static_cast<unsigned>(s.processId), kSuffix);
  return name;
}

// `kamata-crash-yyyymmdd-hhmmss` then either `.dmp` (the first versions' names, which are pruned too) or `-mmm-p<digits>.dmp`.
bool isCrashDumpName(const std::string& name) {
  const std::size_t prefix = sizeof kPrefix - 1, suffix = sizeof kSuffix - 1;
  if (name.compare(0, prefix, kPrefix) != 0 || name.size() < prefix + 15 + suffix || name.compare(name.size() - suffix, suffix, kSuffix) != 0) return false;
  if (!digits(name, prefix, 8) || name[prefix + 8] != '-' || !digits(name, prefix + 9, 6)) return false;
  const std::size_t rest = prefix + 15;
  if (name.size() == rest + suffix) return true;   // the old name
  return name.size() > rest + 6 + suffix && name[rest] == '-' && digits(name, rest + 1, 3) && name[rest + 4] == '-' && name[rest + 5] == 'p' && digits(name, rest + 6, name.size() - suffix - (rest + 6));
}

std::size_t pruneCrashDumps(const std::string& directory, std::size_t keep) {
  std::error_code problem;
  std::vector<std::string> names;
  for (fs::directory_iterator it(pathFromUtf8(directory), problem), end; !problem && it != end; it.increment(problem)) {
    std::error_code unreadable;   // (one entry that cannot be read does not end the scan)
    const std::string name = it->path().filename().string();
    if (isCrashDumpName(name) && it->is_regular_file(unreadable)) names.push_back(name);
  }
  if (names.size() <= keep) return 0;
  std::sort(names.begin(), names.end());   // the time is in the name
  std::size_t deleted = 0;
  for (std::size_t i = 0; i + keep < names.size(); ++i) {
    std::error_code ignored;
    if (fs::remove(pathFromUtf8(directory) / names[i], ignored)) ++deleted;
  }
  return deleted;
}

std::string directoryOf(const std::string& path) {
  const std::size_t cut = path.find_last_of("/\\");
  return cut == std::string::npos ? "." : path.substr(0, cut);
}

#ifdef _WIN32

namespace {

struct DumpJob {
  const std::string* directory;
  void* exceptionPointers;
  unsigned long faultingThread;
  std::string path;   // the result
};

// The dump, written on whatever thread this runs on; `faultingThread` is the thread the exception information belongs to.
void writeDump(DumpJob& job) {
  SYSTEMTIME now;
  GetSystemTime(&now);   // UTC: the names sort by time through a change of the clock for the summer
  CrashDumpStamp stamp;
  stamp.year = now.wYear, stamp.month = now.wMonth, stamp.day = now.wDay, stamp.hour = now.wHour, stamp.minute = now.wMinute, stamp.second = now.wSecond, stamp.millisecond = now.wMilliseconds;
  stamp.processId = GetCurrentProcessId();
  const std::string path = *job.directory + "\\" + crashDumpName(stamp);
  const fs::path file = pathFromUtf8(path);
  const HANDLE handle = CreateFileW(file.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);   // (never over a file: the name is the moment and the process)
  if (handle == INVALID_HANDLE_VALUE) return;
  MINIDUMP_EXCEPTION_INFORMATION exception{};
  exception.ThreadId = job.faultingThread;
  exception.ExceptionPointers = static_cast<EXCEPTION_POINTERS*>(job.exceptionPointers);
  exception.ClientPointers = FALSE;
  const auto type = static_cast<MINIDUMP_TYPE>(MiniDumpNormal | MiniDumpWithIndirectlyReferencedMemory | MiniDumpWithThreadInfo | MiniDumpWithUnloadedModules);
  const BOOL written = MiniDumpWriteDump(GetCurrentProcess(), GetCurrentProcessId(), handle, type, job.exceptionPointers != nullptr ? &exception : nullptr, nullptr, nullptr);
  CloseHandle(handle);
  if (!written) {
    DeleteFileW(file.c_str());
    return;
  }
  job.path = path;
  pruneCrashDumps(*job.directory, kCrashDumpsKept);
}

DWORD WINAPI dumpThread(void* argument) {
  try {
    writeDump(*static_cast<DumpJob*>(argument));
  } catch (...) {   // (a crashing process: an exception here would reach terminate and the filter again; no dump is the answer)
  }
  return 0;
}

}  // namespace

std::string writeMiniDump(const std::string& directory, void* exceptionPointers) {
  DumpJob job{&directory, exceptionPointers, GetCurrentThreadId(), {}};
  const HANDLE thread = CreateThread(nullptr, 0, dumpThread, &job, 0, nullptr);   // a fresh stack: the faulting thread of a stack overflow has none left
  if (thread == nullptr) {
    dumpThread(&job);   // (no thread to be had: on this one, as before)
    return job.path;
  }
  WaitForSingleObject(thread, INFINITE);
  CloseHandle(thread);
  return job.path;
}

#else

std::string writeMiniDump(const std::string&, void*) { return {}; }

#endif

}  // namespace kamata::host::live
