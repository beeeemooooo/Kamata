#pragma once
// What the loader gives a run's streams (docs/behaviour/streams.md 4): the options' words the music's levels come from and where each music stream lies on the disc. Plain values, made
// by the loader (or by a test) and read at the run's start and by the flow's start of the music (sound_stream_flow.h).
#include <array>
#include <cstdint>

namespace kamata::sim {

// The options' words the music's levels come from (`StreamState::trackLevels`, `musicLevel`, `cueLevel`) as a run starts: the screens' of K8, which a run with no screens gets from the loader.
struct StreamOptions {
  std::array<std::int32_t, 23> trackLevels;
  std::int32_t musicLevel;
  std::int32_t cueLevel;
};

// Where stream id `i + 1` lies on the disc: a row of the executable's table of archive entries (0x30C258, from which the loader reads it): the entry's first sector (counted from the archive's
// base) and its length in sectors. The stream is archive entry `i`.
struct StreamExtent {
  std::int32_t firstSector;
  std::int32_t sectors;
};

}  // namespace kamata::sim
