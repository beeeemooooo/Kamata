#pragma once
// Where the music streams lie (`sim::SoundData::streams`): a row of the executable's table of archive entries (0x30C258, 16 bytes a row, read by the game's 0x292FE0 and 0x293000) for each of the
// 41 stream entries of the disc. The game's stream id `i + 1` is archive entry `i`.
#include <vector>

#include "assets/executable_image.h"
#include "core/outcome.h"
#include "core/status.h"
#include "sim/sound_stream_data.h"

namespace kamata::load {

inline constexpr std::uint32_t kStreamEntryCount = 41;

// The options' levels the music starts with (see the definition).
sim::StreamOptions defaultStreamOptions();

// The extents of the streams, in the order of the entries. Fails when the executable cannot give the table.
core::Outcome<std::vector<sim::StreamExtent>> loadStreamExtents(const assets::ExecutableImage& image);

}  // namespace kamata::load
