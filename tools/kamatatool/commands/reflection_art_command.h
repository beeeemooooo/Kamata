#pragma once
#include <span>
#include <string_view>

namespace kamata::tool {

// reflection-art <disc> [--out folder] [--expect key=value]...: for each of the release's course keys finds the archive entry the loader reads for the cars' reflection pictures,
// plays it and reads the three pictures (docs/formats/ENV_MAP.md 1 and 2). Prints the entry of each key, the counts and a digest of the pictures; with --out writes each distinct
// entry's pictures as PNGs for looking at. Exit 0, 1 an expectation differs, 2 usage or file error.
int runReflectionArt(std::span<const std::string_view> args);

}  // namespace kamata::tool
