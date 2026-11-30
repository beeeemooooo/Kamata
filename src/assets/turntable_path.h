#pragma once
// A turntable path (playtest 4, docs/formats/TURNTABLE_PATH.md): the shots the status report's new car and new engine are shown with, R5.ALL entries `0x346 + model` (the car, read by `0x27E7F8` and installed by
// `0x229700`) and `0x35B + engine` (the engine, read by `0x27E980` and installed by `0x22A078`). A shot is a timed blend of two keys of six vectors and a scalar (`0x229A38`, `0x22A3D8`); a car's path also holds
// the lamp events its draw reads (`0x229B38`). Read from one archive entry as plain values: nothing of the file is kept. How a picture plays the path is the host's (`host/turntable_pose.h`).
#include <array>
#include <cstdint>
#include <span>
#include <vector>

#include "assets/game_files.h"
#include "core/outcome.h"
#include "core/vec4.h"

namespace kamata::assets {

// One end of a shot: six vectors and a scalar (docs/formats/TURNTABLE_PATH.md 2). What each vector is depends on whose path it is: `0x2297D0` (the car) and `0x22A0D0` (the engine) read them.
struct TurntableKey {
  std::array<core::Vec4, 6> vectors{};
  float scalar = 0.0f;
};

struct TurntableShot {
  std::int32_t length = 0;   // the frames the blend from `from` to `to` takes (word 0)
  std::int32_t step = 0;     // a car path's: the frames from this shot's start to the next's (word 1); less than `length`, the two shots overlap and the first fades out over the second
  TurntableKey from, to;
};

// A car path's lamp event: at `frame` the lamp field `field` (0, 1 or 2) of the car's lamp record takes `value` (`0x229B38`'s loop over gp - 0x57FC).
struct TurntableLampEvent {
  std::uint16_t frame = 0;
  std::uint8_t field = 0;
  std::uint8_t value = 0;
};

struct TurntablePath {
  std::vector<TurntableShot> shots;
  std::array<std::uint8_t, 3> lampStart{};    // the lamp fields' values at frame 0 (the bytes after the events' count)
  std::vector<TurntableLampEvent> lampEvents;  // empty in an engine's path
};

// Reads a path. `lamps`: the file is a car's and holds the lamp table after the shots; an engine's ends with its shots. Fails, saying what, for a file shorter than its shots or its table, or a shot count of 0.
core::Outcome<TurntablePath> parseTurntablePath(std::span<const std::uint8_t> file, bool lamps);

// Reads archive entry `entry` of `game` and parses it (`lamps` as above). Fails, naming the entry.
core::Outcome<TurntablePath> readTurntablePath(GameFiles& game, std::uint32_t entry, bool lamps);

// The frames a car's path runs (`0x229700`: the sum of the shots' steps) and an engine's (`0x22A078`: the sum of their lengths): the game's turntable frame count (gp - 0x5824, `0x334E4C`).
std::int32_t turntableCarFrames(const TurntablePath& path);
std::int32_t turntableEngineFrames(const TurntablePath& path);

}  // namespace kamata::assets
