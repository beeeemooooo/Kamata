#include "host/live/portable_launch.h"

#include <cstdio>
#include <optional>

#include "host/disc_extract.h"
#include "host/disc_setup.h"
#include "host/live/launch_dialogs.h"
#include "host/live/user_data.h"
#include "host/path_text.h"
#include "host/prepared_race.h"
#include "host/settings_file.h"

namespace kamata::host::live {

namespace fs = std::filesystem;

namespace {

// What a killed start left is swept once it is this old: no start's own write takes that long between two touches of it.
constexpr std::chrono::seconds kLeftoverAge{10 * 60};

fs::path settingsPath(const LaunchFiles& files) { return files.root.folder / kSettingsFileName; }

// A path in the narrow form the rest of the program opens files with; a warning and empty when that form cannot hold it.
std::string narrowOrWarn(const fs::path& path, const char* what) {
  if (path.empty()) return {};
  const std::optional<std::string> narrow = narrowPathOf(path);
  if (!narrow) std::fprintf(stderr, "warning: the %s path %s has characters this system's code page cannot hold: it is not used\n", what, utf8Of(path).c_str());
  return narrow.value_or(std::string());
}

}  // namespace

LaunchFiles readLaunchFiles() {
  LaunchFiles files;
  files.root = userDataRoot();
  files.settings = loadSettingsFile(settingsPath(files), {}).settings;   // a problem is said, and asked about, by `settleLaunchFiles`
  return files;
}

core::Status settleLaunchFiles(LaunchFiles& files, RaceOptions& options, const LaunchPolicy& policy) {
  std::printf("player's files: %s (code page %s)\n", utf8Of(files.root.folder).c_str(), activeCodePageName().c_str());
  if (!files.root.note.empty()) std::fprintf(stderr, "warning: %s\n", files.root.note.c_str());
  if (policy.createSettings) {   // what a killed start left
    for (const std::string& line : sweepLeftovers(files.root.folder, kLeftoverAge)) std::printf("%s\n", line.c_str());
    if (clearUnfinishedUnpack(files.root.folder / kUnpackedDiscFolder) == UnfinishedUnpack::Removed) std::printf("removed an unfinished unpack an earlier start left\n");
  }
  RepairQuestion ask;
  if (policy.repairBadSettings) {
    ask = [](const std::string& problem) {
      return askLaunchQuestion("Kamata's settings have a problem", problem + "\n\nRepair it? The lines that do not read are set back to their defaults and the rest is kept; the file as it is now is kept beside it as " +
                                                                      std::string(kSettingsFileName) + ".bad.\n\nNo quits, and leaves the file as it is.");
    };
  }
  const SettingsSettled settled = settleSettings(settingsPath(files), policy.createSettings, ask);
  if (settled.created) std::printf("made %s with the default settings\n", utf8Of(settingsPath(files)).c_str());
  for (const std::string& note : settled.notes) std::fprintf(stderr, "warning: %s\n", note.c_str());
  if (settled.end == SettleEnd::RepairFailed) showLaunchMessage("Kamata's settings could not be repaired", settled.message, true);
  if (settled.end != SettleEnd::Ready) return core::failed(settled.message);
  if (settled.repaired) std::printf("repaired %s (the old file is %s.bad)\n", utf8Of(settingsPath(files)).c_str(), kSettingsFileName);
  files.settings = settled.settings;
  if (policy.playerFiles) {   // the old folder's career, once (a portable root with no career yet), then the paths
    if (const std::string adopted = adoptOldFile(files.root, oldUserFolder(), pathFromUtf8(files.settings.career)); !adopted.empty()) std::printf("%s\n", adopted.c_str());
    options.careerFile = narrowOrWarn(resolveSettingPath(files.root.folder, files.settings.career), "career");
    options.lastRaceFile = narrowOrWarn(files.root.folder / "last_race.krpl", "last race");
    options.dlssFolder = narrowOrWarn(files.root.folder / "dlss", "DLSS files");
  }
  return core::done();
}

core::Status setUpRunDisc(const LaunchFiles& files, RaceOptions& options, const LaunchPolicy& policy, const std::string& droppedChd) {
  DiscRequest request = discRequestOf(options, policy, files.root.folder, files.settings.disc, droppedChd);
  // kamata.exe's code page is UTF-8 (live/kamata.manifest), so every path has a narrow form; only a Windows older than 10 1903 ignores that, and there an unpack in a folder the code page cannot
  // name could not be read afterwards: refused before 650 MB are written.
  if (request.windowed && !narrowPathOf(files.root.folder / kUnpackedDiscFolder)) {
    std::fprintf(stderr, "warning: %s has characters this system's code page cannot hold: Kamata cannot unpack the disc there; move kamata.exe to another folder or name the disc with --disc\n", utf8Of(files.root.folder).c_str());
    request.mayAsk = false;
    request.droppedChd.clear();
  }
  SystemDiscSetupUi dialogs;
  QuietDiscSetupUi quiet;
  DiscSetupUi& ui = policy.showDialogs ? static_cast<DiscSetupUi&>(dialogs) : static_cast<DiscSetupUi&>(quiet);
  const DiscChoice choice = chooseDisc(request, ui);
  for (const std::string& line : choice.log) std::printf("%s\n", line.c_str());
  if (choice.giveUp) return core::failed("the disc is not set up: " + choice.message);
  if (choice.iniDisc && policy.createSettings) {
    if (const core::Status written = writeSetting(settingsPath(files), kDiscSection, kDiscKey, *choice.iniDisc); !written.ok()) std::fprintf(stderr, "warning: %s\n", written.error.c_str());
    else std::printf("%s: disc = %s\n", utf8Of(settingsPath(files)).c_str(), choice.iniDisc->c_str());
  }
  options.disc = narrowOrWarn(choice.disc, "disc");
  return core::done();
}

}  // namespace kamata::host::live
