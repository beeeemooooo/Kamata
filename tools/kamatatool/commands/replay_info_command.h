#pragma once
#include <span>
#include <string_view>

namespace kamata::tool {

// replay-info <file>: prints the header of a replay and the reasons, if any,
// this build cannot be expected to reproduce it. Exit 0 compatible, 1 not, 2 error.
int runReplayInfo(std::span<const std::string_view> args);

}  // namespace kamata::tool
