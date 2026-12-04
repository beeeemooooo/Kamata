#pragma once
// `kamata.ini` on disk (ours, the portable launch: docs/status/k8/portable-launch.md 2): made from the defaults when it is missing, read, set aside when it does not read, and a value written back with
// the comments kept. What a run may write is the caller's (host/launch_policy.h); no dialog is shown here.
#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "core/status.h"
#include "host/player_settings.h"

namespace kamata::host {

inline constexpr const char* kSettingsFileName = "kamata.ini";

// What loading may write.
struct SettingsWrites {
  bool createMissing = false;   // a missing file is made from the defaults
  bool addMissingKeys = false;  // a file that reads but lacks keys this version has gets them at their defaults, with their comments (`addMissingSettings`); its own lines stay as they were
};

struct SettingsLoad {
  PlayerSettings settings;              // the file's, or the defaults where it gives none or does not read
  std::optional<std::string> problem;   // the first problem of a file that does not read, naming its line ("kamata.ini line 4: ..."); none when it read
  bool created = false;                 // the file was missing and was made from the defaults
  bool unreadable = false;              // the file is there but could not be read at all (locked, a folder): nothing to repair
  std::vector<std::string> added;       // the keys added to the file (`SettingsWrites::addMissingKeys`)
  std::vector<std::string> notes;       // lines to log: unknown keys, a file that could not be made, keys added
};

// Reads the settings at `file`, writing only what `writes` allows. A missing file not made gives the defaults; a bad file gives the defaults with its first problem said and is left alone (the
// caller asks the player, then `repairSettingsFile`). A new file is never written over one another process made meanwhile (`createFileOnly`).
SettingsLoad loadSettingsFile(const std::filesystem::path& file, SettingsWrites writes);

// Repairs a file that does not read, once the player agreed: the file as it was is kept beside it as `<name>.bad` (an older one replaced), and the file is rewritten with each bad value set back to
// its default and each line that is not a setting made a comment; the good keys and the comments stay (`repairedSettings`). Returns the settings it now gives.
core::Outcome<PlayerSettings> repairSettingsFile(const std::filesystem::path& file);

// The settings step of a start: the file loaded (made when missing and `createMissing`, and then also given the keys it lacks), and a file with a problem repaired when `ask` is given and says yes. `ask` is shown the problem (naming its
// line) and answers whether to repair; with none (a run nobody plays), or for a file that cannot be read at all, the defaults are used and the file is left alone. A No ends the run.
using RepairQuestion = std::function<bool(const std::string& problem)>;
enum class SettleEnd : std::uint8_t { Ready, Declined, RepairFailed };
struct SettingsSettled {
  PlayerSettings settings;
  bool created = false, repaired = false;
  SettleEnd end = SettleEnd::Ready;
  std::string message;              // why the run ends (Declined, RepairFailed)
  std::vector<std::string> notes;   // lines to log
};
SettingsSettled settleSettings(const std::filesystem::path& file, bool createMissing, const RepairQuestion& ask);

// Sets `key` in `section` of the file (made from the defaults when it is missing), keeping its other lines; written beside it and renamed over it.
core::Status writeSetting(const std::filesystem::path& file, std::string_view section, std::string_view key, std::string_view value);

// Several values at once (the settings menu's close, S4): the file is read once, every value set in it, and the file replaced once (one atomic rewrite, so one wait on a busy file, not one for each).
struct SettingWrite {
  std::string section, key, value;
};
core::Status writeSettings(const std::filesystem::path& file, const std::vector<SettingWrite>& writes);

// A path setting (UTF-8) as a path: relative to `base` (the ini's folder) unless it is absolute; empty stays empty.
std::filesystem::path resolveSettingPath(const std::filesystem::path& base, const std::string& path);

}  // namespace kamata::host
