#ifndef _CRT_SECURE_NO_WARNINGS
#define _CRT_SECURE_NO_WARNINGS   // _wfreopen, the sharing open (reopenShared)
#endif
#include "host/live/console.h"

#include "host/live/crash_dump.h"
#include "host/live/dll_search.h"

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <exception>
#include <fstream>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <io.h>
#include <windows.h>
#endif

namespace kamata::host::live {

namespace {

// The log's lines a failure's message box shows: the last ones, where the error is.
constexpr std::size_t kShownLines = 12;

#ifdef _WIN32
bool validHandle(DWORD which) {
  const HANDLE h = GetStdHandle(which);
  return h != nullptr && h != INVALID_HANDLE_VALUE;
}

// A character device: a terminal's handle, which a launcher may pass on to a windowed program that is not attached to that terminal (cmd's `kamata > out.txt` passes its own for the error
// stream), or NUL.
bool characterDevice(DWORD which) { return GetFileType(GetStdHandle(which)) == FILE_TYPE_CHAR; }

// A terminal's handle, asked once the program is attached to one (NUL is not one).
bool terminalHandle(DWORD which) {
  DWORD mode = 0;
  return characterDevice(which) && GetConsoleMode(GetStdHandle(which), &mode) != 0;
}

std::wstring wide(const std::string& text) {
  if (text.empty()) return {};
  const int n = MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
  std::wstring out(static_cast<std::size_t>(n), L'\0');
  MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), out.data(), n);
  return out;
}

// The system's standard handle `which` made the C stream `stream`'s: what writes to the handle itself (the sanitiser's report, SDL's log) goes where the C library's streams do.
void followStream(DWORD which, FILE* stream) { SetStdHandle(which, reinterpret_cast<HANDLE>(_get_osfhandle(_fileno(stream)))); }

// The last run's log kept as `previousLogPath` (playtest 2 A: a crash's log was lost when the next launch emptied the file): the old copy replaced, nothing done when there is no log yet. A failure
// (the copy open in a viewer) leaves the old log to be emptied, as before.
void keepPreviousLog(const std::string& path) {
  const std::wstring file = wide(path);
  if (GetFileAttributesW(file.c_str()) == INVALID_FILE_ATTRIBUTES) return;
  const std::wstring previous = wide(previousLogPath(path));
  MoveFileExW(file.c_str(), previous.c_str(), MOVEFILE_REPLACE_EXISTING);
}

// The stream `stream` reopened on the file `file` in append mode, shared with the other stream: `_wfreopen_s` opens a file no one else may write to, so the second stream could not open it.
bool reopenShared(const std::wstring& file, FILE* stream) {
  return _wfreopen(file.c_str(), L"a", stream) != nullptr;
}
#endif

}  // namespace

std::string previousLogPath(const std::string& logPath) {
  constexpr std::string_view kLog = ".log";
  if (logPath.size() >= kLog.size() && logPath.compare(logPath.size() - kLog.size(), kLog.size(), kLog) == 0) return logPath.substr(0, logPath.size() - kLog.size()) + ".prev.log";
  return logPath + ".prev";
}

ConsoleKind openConsole(const std::function<std::string()>& logPath, std::string& opened) {
  opened.clear();
#ifdef _WIN32
  const bool outGiven = validHandle(STD_OUTPUT_HANDLE), errGiven = validHandle(STD_ERROR_HANDLE);
  if (outGiven && errGiven && !characterDevice(STD_OUTPUT_HANDLE) && !characterDevice(STD_ERROR_HANDLE)) return ConsoleKind::Given;   // pipes or files: the C library's streams write to them
  if (AttachConsole(ATTACH_PARENT_PROCESS)) {   // started from a terminal: the streams not given a pipe or a file go to it
    FILE* ignored = nullptr;
    if ((!outGiven || terminalHandle(STD_OUTPUT_HANDLE)) && freopen_s(&ignored, "CONOUT$", "w", stdout) == 0) followStream(STD_OUTPUT_HANDLE, stdout);
    if ((!errGiven || terminalHandle(STD_ERROR_HANDLE)) && freopen_s(&ignored, "CONOUT$", "w", stderr) == 0) followStream(STD_ERROR_HANDLE, stderr);
    return ConsoleKind::Attached;
  }
  if (outGiven || errGiven) return ConsoleKind::Given;   // a console program's own terminal, or one stream given and no terminal: the other is lost, as a console program's would be
  const std::string path = logPath();
  if (path.empty()) return ConsoleKind::None;
  // A windowed program started with no handles has no descriptors behind its streams, so each stream is opened on the file itself: emptied first, then both in append mode, unbuffered, so that
  // every write goes to the file's end and neither stream overwrites the other's lines, which stay in the order they were said.
  const std::wstring file = wide(path);
  keepPreviousLog(path);
  FILE* stream = nullptr;
  if (_wfopen_s(&stream, file.c_str(), L"w") != 0 || stream == nullptr) return ConsoleKind::None;
  std::fclose(stream);
  if (!reopenShared(file, stdout) || !reopenShared(file, stderr)) return ConsoleKind::None;
  std::setvbuf(stdout, nullptr, _IONBF, 0);
  std::setvbuf(stderr, nullptr, _IONBF, 0);
  followStream(STD_OUTPUT_HANDLE, stdout);
  followStream(STD_ERROR_HANDLE, stderr);
  opened = path;
  return ConsoleKind::LogFile;
#else
  (void)logPath;
  return ConsoleKind::Given;
#endif
}

namespace {

// The log's last lines and its path in a message box titled `title`, then `extra` (empty: nothing more).
void showLogTail(const std::string& logPath, const wchar_t* title, const std::string& extra = {}) {
  std::fflush(stdout);
  std::fflush(stderr);
  std::deque<std::string> last;
  std::ifstream log(logPath);
  for (std::string line; std::getline(log, line);) {
    last.push_back(line);
    if (last.size() > kShownLines) last.pop_front();
  }
  std::string text;
  for (const std::string& line : last) text += line + "\n";
  text += "\nThe whole log: " + logPath;
  if (!extra.empty()) text += "\n" + extra;
#ifdef _WIN32
  MessageBoxW(nullptr, wide(text).c_str(), title, MB_OK | MB_ICONERROR | MB_TOPMOST | MB_SETFOREGROUND);   // (over a full-screen window too)
#else
  (void)title;
#endif
}

std::string crashLog;       // the log a crash's message box shows, and the folder its dump goes to (reportCrashes)
bool crashDialog = true;    // the crash shows its box (a test's crash does not)

// The crash's end, whatever caught it: the dump is written beside the log (nothing is sent anywhere), then the box says so. `fault` is the system's, or null.
// Only the first crash is reported. A fault inside the handler (the same thread again) or an exception in the report itself would otherwise recurse; a second thread that crashes meanwhile waits, because the first
// one's filter ends the process when it returns, and that must not cut the dump short.
void endCrash(const wchar_t* title, void* fault) {
  static std::atomic<unsigned long> reporter{0};
#ifdef _WIN32
  const unsigned long me = GetCurrentThreadId();
  unsigned long none = 0;
  if (!reporter.compare_exchange_strong(none, me)) {
    if (none != me) Sleep(INFINITE);   // the reporting thread ends the process
    return;
  }
#endif
  try {
    const std::string dump = writeMiniDump(directoryOf(crashLog), fault);
    if (dump.empty()) std::fprintf(stderr, "kamata: the crash dump could not be written beside the log\n");
    else std::fprintf(stderr, "kamata: the crash dump is %s\n", dump.c_str());
    if (crashDialog) showLogTail(crashLog, title, dump.empty() ? std::string() : "A crash dump was written, on this PC only (nothing is sent anywhere):\n" + dump);
  } catch (...) {
    std::fprintf(stderr, "kamata: the crash report itself failed\n");
  }
}

}  // namespace

void reportFailure(ConsoleKind kind, int exitCode, const std::string& logPath) {
  if (kind != ConsoleKind::LogFile || exitCode == 0) return;
  showLogTail(logPath, L"Kamata stopped");
}

void reportCrashes(ConsoleKind kind, const std::string& logPath, bool showDialog) {
  if (kind != ConsoleKind::LogFile && kind != ConsoleKind::Attached) return;   // played by hand: no terminal (the log file) or one it was started from; pipes and files are tests and tools
  crashLog = logPath;
  crashDialog = showDialog && kind == ConsoleKind::LogFile;   // a terminal shows the crash itself
#ifdef _WIN32
  preloadCrashDumpLibrary();   // DbgHelp is delay-loaded: loaded here, not for the first time inside a crash
  ULONG stackToSpare = 256 * 1024;   // a stack overflow reaches the filter on the overflowing thread: this much stack is kept for it (the main thread's; the dump itself is written on a thread of its own)
  SetThreadStackGuarantee(&stackToSpare);
  if (!showDialog) {   // a test's crash: the system's own "has stopped working" window is no more welcome than ours
    SetErrorMode(SEM_NOGPFAULTERRORBOX | SEM_FAILCRITICALERRORS);
    _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
  }
#endif
  std::set_terminate([] {
    std::fprintf(stderr, "kamata: stopped by an exception nothing caught\n");
    endCrash(L"Kamata crashed", nullptr);
    std::abort();
  });
#ifdef _WIN32
  SetUnhandledExceptionFilter([](EXCEPTION_POINTERS* fault) -> LONG {
    std::fprintf(stderr, "kamata: crashed (exception 0x%08lX)\n", static_cast<unsigned long>(fault->ExceptionRecord->ExceptionCode));
    endCrash(L"Kamata crashed", fault);
    return EXCEPTION_CONTINUE_SEARCH;
  });
#endif
}

}  // namespace kamata::host::live
