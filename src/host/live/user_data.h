#pragma once
// Where the program keeps what it writes for the player (ours, the portable launch: docs/status/k8/portable-launch.md 1): the folder of kamata.exe, else the per-user folder of the versions before it
// (%APPDATA%\Kamata\Kamata) when the exe's folder cannot be written. The only place that asks the system for its folders; the choice itself is `host::chooseDataRoot` (host/data_root.h).
#include <filesystem>
#include <string>

#include "host/data_root.h"

namespace kamata::host::live {

// The per-user folder the versions before the portable launch wrote to (SDL's preference path for Kamata/Kamata: %APPDATA%\Kamata\Kamata on Windows, not made here). On the Mac it is
// ~/Library/Application Support/Kamata, which SDL_GetPrefPath makes when it is missing: every Mac start makes it, bundled or not. Empty when the system has none.
std::filesystem::path oldUserFolder();

// This run's data root: the exe's folder (SDL_GetBasePath, which is GetModuleFileNameW's folder on Windows) when it can be written, else `oldUserFolder()` (made then). A program inside a Mac
// application bundle (SDL's base path is then the bundle's `Contents/Resources`) always takes `oldUserFolder()`: host/data_root.h `insideAppBundle`. That test is made on the Mac only; Windows
// keeps the exe's-folder-or-fallback choice whatever the path.
DataRoot userDataRoot();

// The path of the run's log: `KAMATA_LOG_FILE` when it is set (a launcher that reads the log itself, as the test `host_console_log_file` does), else `kamata.log` in `root` when `logFile` (kamata.ini
// `log_file`), else empty (no log file).
std::string logFilePath(const DataRoot& root, bool logFile);
// The path of the force feedback's diagnostic log (host/wheel_ffb_log.h): `kamata_ffb.log` in `root` when `wanted` ([ffb] log) or `KAMATA_FFB_LOG`
// is set (1, on, true or yes), else empty.
std::string ffbLogFilePath(const DataRoot& root, bool wanted);

// The process's code page for the log ("UTF-8" when kamata.exe's manifest took effect: Windows 10 1903 and later), so an older system or a manifest that did not merge shows in the log.
std::string activeCodePageName();

// Whether `KAMATA_LOG_FILE` names the log: its launcher reads it, so a failure shows no message box.
bool logFileNamedByLauncher();

}  // namespace kamata::host::live
