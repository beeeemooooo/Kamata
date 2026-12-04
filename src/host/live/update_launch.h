#pragma once
// The launch's check for a newer release (ours, docs/status/update-check.md): started on a thread when the launch files are settled, so that it overlaps the disc's setup, and finished just before the run
// starts: the answer is read, and the player is asked once per release whether to open the download page. It only ever looks at the version number; it downloads and installs nothing.
#include <filesystem>
#include <future>
#include <string>
#include <thread>

#include "host/launch_policy.h"
#include "host/live/update_fetch.h"
#include "host/options.h"
#include "host/player_settings.h"

namespace kamata::host::live {

// Whether a run checks at all: it is played by hand (shows dialogs, uses the player's files), has a window, is not deterministic and not the menus' shot run, kamata.ini's `check_updates` is true, and the
// environment variable KAMATA_NO_UPDATE_CHECK is empty or not set.
bool updateCheckWanted(const RaceOptions& options, const LaunchPolicy& policy, const PlayerSettings& settings);

class UpdateCheck {
 public:
  UpdateCheck() = default;
  ~UpdateCheck();   // a check still running is let go (it only touches its own state); nothing is asked
  UpdateCheck(const UpdateCheck&) = delete;
  UpdateCheck& operator=(const UpdateCheck&) = delete;

  // Starts the request on a thread when the run wants it (`updateCheckWanted`); otherwise does nothing.
  void start(const RaceOptions& options, const LaunchPolicy& policy, const PlayerSettings& settings);

  // Waits for the answer (never past about three seconds since `start`), and asks the question when there is a newer release the player was not asked about: Yes opens the download page, and either answer
  // records the version as `update_notified` in `iniFile`. Any failure is one line in the log and nothing else. Does nothing when `start` started nothing.
  void finish(const std::filesystem::path& iniFile, const std::string& alreadyNotified);

 private:
  std::future<UpdateAnswer> answer_;
  std::thread thread_;
  std::chrono::steady_clock::time_point started_;
};

}  // namespace kamata::host::live
