#pragma once
#include <span>
#include <string_view>

namespace kamata::tool {

// rt-size <disc> [--course N] [--adapter name] [--instances N] [--iterations N] [--threads N] [--no-debug]: K9 RT0's sizing. Loads a course and
// one car of the disc, builds bottom-level acceleration structures from the scene's own vertex and index buffers (the opaque static course
// geometry as one structure and as one per block and per mesh, with and without compaction; one structure per part of a car), and prints their
// memory, the GPU time of the builds and of a top-level rebuild and refit of a few hundred instances.
// rt-size <disc> --survey [--threads N]: every course's triangle counts by class, no GPU (finds the largest course).
int runRtSize(std::span<const std::string_view> args);

}  // namespace kamata::tool
