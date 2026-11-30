#pragma once
#include <span>
#include <string_view>

namespace kamata::tool {

// gate-v7 <disc> [--replay file.krpl] [--ticks N] [--threads N] [--list file] [--expect key=value]...: the K3a gate's V7 (K3 plan 1; docs/status/k3-v4.md). Runs the race three
// times (the load on 1 thread, again on 1 thread, then on N threads), builds four frames of every tick at the fixed alpha table, and says whether the command stream's hash of every
// frame, and the facts' hash of every tick, are equal in the three runs. Exit 0 equal, 1 a frame differs (the first one is named), 2 usage, disc or file error.
int runGateV7(std::span<const std::string_view> args);

}  // namespace kamata::tool
