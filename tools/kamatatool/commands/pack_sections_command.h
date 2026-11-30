#pragma once
#include <span>
#include <string_view>

namespace kamata::tool {

// pack-sections <disc> <entry>: opens entry `entry` of R5.ALL as a pack (docs/formats/R5_ALL.md 5) and prints its section table (index, offset, size, the first 16 bytes), then whether the cinematic character's reader
// (`assets::readCinematicCharacter`) takes it. Structure only: no data is stored. Exit 0 read, 2 usage or file error.
int runPackSections(std::span<const std::string_view> args);

}  // namespace kamata::tool
