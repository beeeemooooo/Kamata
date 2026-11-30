#pragma once
// The records the cars' cull reads (docs/behaviour/draw-select.md 6): the car model's bounding box and a row of the table of levels of detail. Plain data, so that `draw_data.h`
// (what the loader makes) and `car_cull.h` (the port that reads it) share them without one including the other.
#include <array>

namespace kamata::sim {

// The car model's bounding box: the model block's first six floats (x, x, y, y, z, z; `CarModel::sideFirst`, `sideSecond`, `roofHeight`, `cornerHeight`, `reachRear`, `reachFront`).
struct CarBounds {
  float x[2]{};
  float y[2]{};
  float z[2]{};
};

// A row of the table at 0x2F5460 (0x14 bytes): the depth below which the car is drawn at level 1, 2, 3 (a zero skips the level) and the depth beyond which it is not drawn.
struct LodRow {
  std::array<float, 4> level{};
  float cullDistance = 0;
};

}  // namespace kamata::sim
