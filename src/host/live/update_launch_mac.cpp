#include "host/live/update_launch.h"

// The update check is dropped on the Mac for the first release (docs/status/k13/phase1.md, phase 3): there are no Mac releases to update to yet, so no request is made and no prompt is shown. The same interface
// as the Windows one (update_launch.cpp), so that main.cpp is the same; `updateCheckWanted` is never true, so `start` and `finish` have nothing to do.

namespace kamata::host::live {

bool updateCheckWanted(const RaceOptions&, const LaunchPolicy&, const PlayerSettings&) { return false; }

UpdateCheck::~UpdateCheck() = default;

void UpdateCheck::start(const RaceOptions&, const LaunchPolicy&, const PlayerSettings&) {}

void UpdateCheck::finish(const std::filesystem::path&, const std::string&) {}

}  // namespace kamata::host::live
