#pragma once
// Where the program's words go (ours, 2026-11-20, the owner's ask): `kamata` is a windowed program, as Fukami is, so starting it opens the game's window and no terminal of its own. What it says (the load's
// times, a refusal, an error) goes, in this order of preference: to the pipes or files its parent gave it (a test, `> file`); to the terminal it was started from (it attaches to it); else to the log file
// in the user's data folder, and a run that ends in an error then shows the log's last lines in a message box, so that a start from a shortcut never fails in silence. This is console.cpp's, Windows'; the Mac's is console_mac.cpp (a program has a terminal there already:
// the log file is for a start with nowhere to say anything, and a crash is a signal that writes a text report).
//
// A terminal does not wait for a windowed program: typed at a prompt, `kamata` returns the prompt at once and its exit code is not the prompt's. A script that needs the code runs it with `start /wait`
// (cmd) or `Start-Process -Wait` (PowerShell), or uses `kamata-console`, the same program built as a console one (tests and batch files wait either way).
#include <functional>
#include <string>

namespace kamata::host::live {

enum class ConsoleKind {
  Given,      // the parent's own handles (pipes or files; or a console program's own terminal)
  Attached,   // the terminal the program was started from
  LogFile,    // no terminal: the log file
  None,       // nowhere (no log file could be opened): what it says is lost
};

// Points the standard output and error where they can be read, as above, before anything is printed; the system's standard handles follow, so that what writes to them directly (the sanitiser's report)
// goes there too. `logPath` gives the log file's path (user_data.h `logFilePath`; empty: no log file), asked only when the log file is the place; `opened` is set to it then, else emptied.
// The log file is emptied at each start, after the last run's log is kept beside it as `previousLogPath` (playtest 2 A: a crash's log survives one more launch).
ConsoleKind openConsole(const std::function<std::string()>& logPath, std::string& opened);

// Where the last run's log is kept: `kamata.log` -> `kamata.prev.log`; a name that does not end in `.log` gets `.prev` added.
std::string previousLogPath(const std::string& logPath);

// At the end of a run started with no terminal (`LogFile`) that ends with a non-zero `exitCode`: a message box with the log's last lines and its path. Nothing otherwise.
void reportFailure(ConsoleKind kind, int exitCode, const std::string& logPath);

// For a run played by hand, with no terminal (`LogFile`) or started from one (`Attached`): a crash (a fault, or an exception nothing caught) says so, writes a minidump in the folder of `logPath`
// (`kamata-crash-<time>.dmp`, host/live/crash_dump.h; nothing is sent anywhere) and, with no terminal only, shows the log's last lines and the dump's path in a message box before the program ends, so that
// it does not end in silence either. Nothing for pipes and files (tests, tools). `showDialog` false: no box (a test's crash).
// `dataFolder` (the Mac's): where the report goes when `logPath` is empty (no log file); Windows writes beside the log or in the current folder, as it did.
void reportCrashes(ConsoleKind kind, const std::string& logPath, bool showDialog = true, const std::string& dataFolder = {});

}  // namespace kamata::host::live
