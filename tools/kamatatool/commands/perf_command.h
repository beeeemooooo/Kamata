#pragma once
#include <span>
#include <string_view>

namespace kamata::tool {

// perf <frame-log.csv> [options]: the figures of a frame log and the gates of PLAN 4 read from it (docs/behaviour/render-present.md 6). Exit 0 every gate that could
// be read holds (skipped ones are said, not counted), 1 a gate or an `--expect` failed, 2 usage or file error.
int runPerf(std::span<const std::string_view> args);

}  // namespace kamata::tool
