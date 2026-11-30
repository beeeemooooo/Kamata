#pragma once
// Where Kamata keeps what it writes for the player (ours, the portable launch: docs/status/k8/portable-launch.md 1): the folder of the exe, so the whole game moves and is backed up as one folder, as
// Fukami's is; the old per-user folder only when the exe's folder cannot be written. The platform's folders are given by the caller (host/live/user_data.h asks the system for them).
#include <chrono>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

namespace kamata::host {

struct DataRoot {
  std::filesystem::path folder;
  bool portable = false;   // the exe's folder; false: the fallback
  std::string note;        // a line to log: why the fallback, or that it could not be made
};

// The exe's folder when `writable` says it can be written (host/file_bytes.h `folderWritable` by default), else `fallback`, made if missing. `exeFolder` empty (the system gave no path): the fallback.
DataRoot chooseDataRoot(const std::filesystem::path& exeFolder, const std::filesystem::path& fallback, const std::function<bool(const std::filesystem::path&)>& writable = {});

// The first portable start of a player: copies `fileName` (the career) from the old folder into `root` when `root` has none and the old folder has one. The old folder is left as it was. Returns a
// line to log when it copied or failed, else empty.
std::string adoptOldFile(const DataRoot& root, const std::filesystem::path& oldFolder, const std::filesystem::path& fileName);

// The temporary files a process killed mid-way left in the root: those host/file_bytes.h's writes name (`<file>.tmp-<number>`: kamata.ini, kamata.ini.bad, the manifest; the write probe). Removed
// when last written more than `minAge` ago, so another start's write in progress is never touched; links and folders are never followed. (An unfinished unpack is the extractor's own:
// host/disc_extract.h `clearUnfinishedUnpack`.) Returns a line to log for each one removed or that could not be.
std::vector<std::string> sweepLeftovers(const std::filesystem::path& root, std::chrono::seconds minAge);

}  // namespace kamata::host
