#pragma once
#include <span>
#include <string_view>

namespace kamata::tool {

// presentmon-merge <frame-log.csv> <presentmon.csv> --out <merged.csv> [--application kamata.exe] [--process-id N] [--qpc-hz N]: gives the frame log of a run the display times PresentMon captured
// (docs/behaviour/render-present.md 6), so that `perf` judges the pacing, the motion error and the missed flips. Exit 0 merged, 2 usage or file error or a capture of another run.
int runPresentMonMerge(std::span<const std::string_view> args);

}  // namespace kamata::tool
