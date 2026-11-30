#pragma once
// The launch as Fukami's is (ours, the owner's ask of 2026-11-21: docs/status/k8/portable-launch.md): everything beside kamata.exe, the player's settings in kamata.ini, and the CHD asked for and
// unpacked at the first start. The entry point's steps, in order; what each may write and whether it may show a dialog is the run's `LaunchPolicy` (a test never sees a dialog).
#include <string>

#include "core/status.h"
#include "host/data_root.h"
#include "host/launch_policy.h"
#include "host/options.h"
#include "host/player_settings.h"

namespace kamata::host::live {

struct LaunchFiles {
  DataRoot root;
  PlayerSettings settings;   // kamata.ini's, or the defaults where it gives none or does not read
};

// Before the console opens: the data root and kamata.ini read without writing anything (the log's place depends on it).
LaunchFiles readLaunchFiles();

// After the options are parsed, before the player's settings are applied to them:
// - a run that may write sweeps what a killed start left (host/data_root.h `sweepLeftovers`) and makes a missing kamata.ini;
// - a bad kamata.ini is, in a run played by hand, repaired after the player agrees in a message box (the good keys kept, the old file kept as .bad); a No ends the run. Any other run says the
//   problem on standard error, uses the defaults and leaves the file alone;
// - the old per-user folder's career is copied in once, and the options get the career's and the last race's paths, when the run keeps the player's files.
// Fails when the player declined the repair (the player has been told).
core::Status settleLaunchFiles(LaunchFiles& files, RaceOptions& options, const LaunchPolicy& policy);

// The disc the run reads (host/disc_setup.h `chooseDisc`), set as `options.disc`; the first start writes it into kamata.ini when the policy allows. Fails when the player gave up or the setup failed
// (the run ends, exit 2); when the policy shows dialogs, the player has already been told why.
core::Status setUpRunDisc(const LaunchFiles& files, RaceOptions& options, const LaunchPolicy& policy, const std::string& droppedChd);

}  // namespace kamata::host::live
