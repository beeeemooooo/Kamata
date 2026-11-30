#pragma once
// The camera path of the demo and the replay as the simulation plays it (docs/formats/CAMERA_PATH.md 2; docs/behaviour/demo-camera.md): sections 1 to 3 of the race's camera-path file. Each is a list
// of shots tied to a range of the course's nodes. The shot is the flyover's (`PathShot`); the game's demo camera reads one more word of a
// moving shot, +0x54, which is how many ticks the shot's blend lasts in the demo's own units. `load::loadDemoPath` makes it from the file (`assets::CameraPath`; `sim` never includes `assets`).
#include <array>
#include <cstdint>
#include <vector>

#include "sim/intro_path.h"

namespace kamata::sim {

// One record of a section: the shot and the node range it is used in, from the higher node number to the lower (a range may wrap the ring, and then the first is below the last).
struct DemoEntry {
  std::uint16_t firstNode = 0;   // the record's first halfword: the range's higher end
  std::uint16_t lastNode = 0;    // the second: its lower end
  PathShot shot;                // `nodeHint` is the range's margin in nodes (the game's `0x241D38` returns it as a float)
  float span = 0.0f;             // a moving shot's +0x54, 2.0 to 2.8 in the data; 0 means the game's default (`CameraConstants::demoDefaultSpan`)
};

// The sections the demo camera picks from: section 1 serves the camera's second record and sections 2 and 3 its first, by the parity of the followed car's lap less one (`0x241820`).
inline constexpr std::size_t kDemoSections = 3;

struct DemoPath {
  std::array<std::vector<DemoEntry>, kDemoSections> sections;   // sections 1, 2 and 3 of the file, in the file's order (sorted by their first node, descending)
};

}  // namespace kamata::sim
