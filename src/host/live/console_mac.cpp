#include <SDL3/SDL_messagebox.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cstdio>
#include <deque>
#include <fstream>
#include <string>

#include "host/live/console.h"
#include "host/live/crash_dump.h"

// The Mac's console and crash handling (docs/status/k13/phase1.md, phase 3). A Mac program run from a terminal has a console already, so there is no `kamata-console`: a start from a terminal is `Attached`, and a start
// with pipes and files (what a test or a script gives) is `Given`, as on Windows. A start with nowhere to say anything (what a double-click, `open` or a login item gives: standard output and error are /dev/null or
// closed) is the Windows "no terminal" start: what the program says goes to kamata.log beside kamata.ini (the last run's is kamata.prev.log), and a run that ends in an error shows the log's last lines in a message box
// (SDL3's). A crash is a signal here: `reportCrashes` installs the handlers of crash_dump_mac.cpp for the runs played by hand, as Windows installs its filter (console.cpp).

namespace kamata::host::live {

namespace {

// The log's lines a failure's message box shows: the last ones, where the error is.
constexpr std::size_t kShownLines = 12;

// Whether standard stream `fd` leads nowhere: closed, or /dev/null (a terminal, a pipe and a file all lead somewhere).
bool leadsNowhere(int fd) {
  struct stat stream{}, null{};
  if (fstat(fd, &stream) != 0) return true;   // closed
  return S_ISCHR(stream.st_mode) && stat("/dev/null", &null) == 0 && stream.st_rdev == null.st_rdev;
}

}  // namespace

ConsoleKind openConsole(const std::function<std::string()>& logPath, std::string& opened) {
  opened.clear();
  if (!leadsNowhere(STDOUT_FILENO) || !leadsNowhere(STDERR_FILENO)) return isatty(STDERR_FILENO) || isatty(STDOUT_FILENO) ? ConsoleKind::Attached : ConsoleKind::Given;   // a terminal; or the pipes and files of the parent
  const std::string path = logPath();
  if (path.empty()) return ConsoleKind::None;
  std::rename(path.c_str(), previousLogPath(path).c_str());   // the last run's log kept (nothing to keep, or a copy that cannot be replaced: the log is emptied below all the same)
  std::FILE* emptied = std::fopen(path.c_str(), "w");
  if (emptied == nullptr) return ConsoleKind::None;
  std::fclose(emptied);
  if (std::freopen(path.c_str(), "a", stdout) == nullptr || std::freopen(path.c_str(), "a", stderr) == nullptr) return ConsoleKind::None;
  std::setvbuf(stdout, nullptr, _IONBF, 0);   // every write goes to the file's end, in the order it was said
  std::setvbuf(stderr, nullptr, _IONBF, 0);
  opened = path;
  return ConsoleKind::LogFile;
}

void reportFailure(ConsoleKind kind, int exitCode, const std::string& logPath) {
  if (kind != ConsoleKind::LogFile || exitCode == 0) return;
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
  SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Kamata stopped", text.c_str(), nullptr);
}

void reportCrashes(ConsoleKind kind, const std::string& logPath, bool, const std::string& dataFolder) {
  if (kind != ConsoleKind::LogFile && kind != ConsoleKind::Attached) return;   // played by hand: no terminal (the log file) or one it was started from; pipes and files are tests and tools
  // With no log (kamata.ini `log_file` off), the report goes to the data folder beside kamata.ini: the program's own folder may be inside a bundle, and a temporary folder is cleaned away.
  installSignalCrashReport(logPath.empty() ? dataFolder : directoryOf(logPath), logPath);
}

}  // namespace kamata::host::live
