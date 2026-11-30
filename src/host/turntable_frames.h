#pragma once
// The frames of every turntable path on the disc (playtest 4, docs/formats/TURNTABLE_PATH.md 1): the count the status report's driver runs to, which the game's loads set from the path they read (`0x229700` the sum
// of a car path's steps, `0x22A078` the sum of an engine path's lengths). Read once with the menus' data; the host gives the screen the count of the car or the engine it shows (`MenuFlowScreen`'s input, by `ui::menu::kit::ext::turntable::turntableCount`).
#include <cstdint>
#include <optional>
#include <vector>

#include "assets/game_files.h"
#include "core/outcome.h"

namespace kamata::host {

struct TurntableFrames {
  std::vector<std::int32_t> car;      // by car model: entry `turntableCarPathFirst + model`
  std::vector<std::int32_t> engine;   // by engine: entry `turntableEnginePathFirst + engine`
  // The count of car model (or engine) `index`; none past the disc's paths.
  std::optional<std::int32_t> of(bool isEngine, std::uint32_t index) const {
    const std::vector<std::int32_t>& frames = isEngine ? engine : car;
    if (index >= frames.size()) return std::nullopt;
    return frames[index];
  }
};

// Reads the release's `turntableCarPaths` car paths and `turntableEnginePaths` engine paths. Fails, naming the entry, when one does not read or parse.
core::Outcome<TurntableFrames> readTurntableFrames(assets::GameFiles& game);

}  // namespace kamata::host
