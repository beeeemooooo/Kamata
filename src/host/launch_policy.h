#pragma once
// What a run may do with the player's files and the screen at its start (ours, the portable launch: docs/status/k8/portable-launch.md 2 and 3), decided once from its options. A run someone plays may
// make and repair kamata.ini, ask in dialogs and keep the career and the last race; a run nobody plays (every test and tool) writes none of the player's files and never shows a dialog, unless it was
// given a CHD to set up, which makes the ini and writes its disc (with no dialog).
#include <filesystem>
#include <string>

#include "host/disc_setup.h"
#include "host/options.h"

namespace kamata::host {

struct LaunchPolicy {
  bool createSettings = false;      // a missing kamata.ini is made from the defaults; the first start's disc is written into it
  bool repairBadSettings = false;   // a kamata.ini that does not read is repaired after the player agrees in a message box (the file kept as .bad)
  bool showDialogs = false;         // the first start's welcome, picker and progress, and the messages
  bool windowed = false;            // the ini's disc, the unpacked disc and the first start are looked at (a run with no window reads only the command line and the environment)
  bool playerFiles = false;         // the career and the last race beside the exe are read and written
};

LaunchPolicy launchPolicyOf(const RaceOptions& options, bool droppedChd);

// The disc choice a run asks for (host/disc_setup.h): the command line's or the environment's disc (`discPath`), what the policy lets it look at and ask, the data root, the ini's disc and the dropped
// CHD (UTF-8, as the arguments are).
DiscRequest discRequestOf(const RaceOptions& options, const LaunchPolicy& policy, const std::filesystem::path& root, const std::string& iniDisc, const std::string& droppedChd);

}  // namespace kamata::host
