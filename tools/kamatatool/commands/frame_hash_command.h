#pragma once
#include <span>
#include <string_view>

namespace kamata::tool {

// frame-hash <disc> [--course N] [--threads N] [--frames N] [--expect key=value]...: prepares the scene of a course from the user's disc, builds the command
// stream of a few frames over facts made by hand, and prints the scene's hash, each frame's stream hash and the counts of draws and pipelines.
int runFrameHash(std::span<const std::string_view> args);

}  // namespace kamata::tool
