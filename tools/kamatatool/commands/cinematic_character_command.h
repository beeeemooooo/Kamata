#pragma once
#include <span>
#include <string_view>

namespace kamata::tool {

// cinematic-character <disc> [--expect key=value]...: reads the character of the opening cinematic from entry 897 (parts, skin groups, skeleton records, animation tracks; docs/formats/CINEMATIC.md 7) and prints the counts the
// structure gives: parts, skin groups, vertices, tracks and frames, and a digest. Exit 0, 1 an expectation differs or the structure is refused, 2 usage or file error.
int runCinematicCharacter(std::span<const std::string_view> args);

}  // namespace kamata::tool
