#pragma once
// The light points some scenery objects carry and the beacon of four night courses (docs/behaviour/scenery-objects.md 4; K3b W6 piece 3). The game's start function (`0x239B20`) writes, for each type that has
// lamps, the lamps' fields into the pool slot; `0x23A968` draws them after the objects. What the code writes as literals is in `makeSceneryLampTable`; what it reads from the executable's data (22 floats
// at consecutive words below the global pointer, `SceneryLampWord`) is read at load. The beacon's words (`0x23B7A0`) are `SceneryBeacon`'s.
#include <array>
#include <cstddef>
#include <cstdint>

#include "sim/scenery_types.h"

namespace kamata::sim {

inline constexpr std::size_t kSceneryLampsMax = 5;   // the room a pool slot has for lamps (`0x23A968` walks `count` of them)

// One lamp of a type (a pool slot's per-lamp arrays, spec 4.1). The colour's fourth word is 0x80 for every lamp and is not kept.
struct SceneryLamp {
  std::array<float, 3> place{};            // in bone 0's frame
  std::array<std::uint8_t, 3> colour{};    // red, green and blue of the glow's disc
  bool facing = false;                     // the kind word: 1 gates the lamp by how squarely bone 0's z axis faces the camera, and scales its levels (`0x23B8C8`); 0 draws it as it is
  std::int32_t levelA = 0;                 // the ring's alpha (the game's `0x334E3C`); scaled by `facing - 0.5` for a facing lamp
  std::int32_t levelB = 0;                 // the star's alpha (`0x334E28`); scaled by the sixteenth power of the facing value for a facing lamp
  std::int32_t blinkPeriod = 0;            // fields in a blink cycle; 0 is no blink
  std::int32_t blinkThreshold = 0;         // the lamp shows while its counter is at or under this
  std::int32_t blinkStart = 0;             // the counter's value when the object starts
  std::int32_t courses = 0;                // a nibble for each course (sub), as an event's: the lamp shows on course `sub` when `(courses >> 4 sub) & 15` is not zero
  float sizeMin = 0;                       // the glow's least scale
  float sizeMul = 0;                       // what `1 / w` is multiplied by for its scale (`0x225860`)
};

struct SceneryLampSet {
  std::uint8_t count = 0;
  std::array<SceneryLamp, kSceneryLampsMax> lamps;
};

// The lamps of every type; a type the start function gives none has a set of count 0.
using SceneryLampTable = std::array<SceneryLampSet, kSceneryTypeCount>;

// The executable's floats the start function reads for the lamps' places and sizes: 22 consecutive words, `gp - 0x7534` upward (the decompiler's `uGpffff8acc` to `uGpffff8b20`), named by the lamp they
// belong to. The values the data holds are the places in the units of the object's own frame.
enum class SceneryLampWord : std::size_t {
  HelicopterSideX,       // 25.92: the first side lamp's x (the second's is the next word's)
  HelicopterSize,        // 0.34: the side and tail lamps' size
  HelicopterSideY,       // 19.36
  HelicopterSideZ,       // -76.48
  HelicopterSideXOther,  // -25.92
  HelicopterNoseY,       // 28.8: the nose lamps' y
  HelicopterNoseZ,       // 49.6
  HelicopterSmallSize,   // 0.8: the small nose glow's size
  PlaneX,                // 164.8: the aeroplane's two lamps
  PlaneY,                // -8.32
  FlasherY,              // -44.48: the flashing pair of types 8 and 0x12
  FlasherZ,              // 7.84
  FlasherSizeMin,        // 1.2
  FlasherXLeft,          // -12.48
  FlasherXRight,         // 12.48
  WideSize,              // 0.34: the five lamps of types 3 and 4
  WideY,                 // -52.96
  WideZ,                 // -101.92
  WideXLeft,             // -503.84
  WideXRight,            // 503.84
  WideTailY,             // 6.4: the blinking lamp's y
  WideTailZ,             // -288.8
  Count,
};
inline constexpr std::size_t kSceneryLampWordCount = static_cast<std::size_t>(SceneryLampWord::Count);
using SceneryLampWords = std::array<float, kSceneryLampWordCount>;

// The lamps of each type as `0x239B20` writes them (spec 4.1): types 0 (helicopter), 1 and 0x13 (aeroplanes), 3 and 4, 8 and 0x12. Pure.
SceneryLampTable makeSceneryLampTable(const SceneryLampWords& words);

// The night beacon (spec 4.4; `0x23B7A0`, `0x23BB80`): one lamp that turns about a fixed point of the course. `present` is the course's: the groups 0, 1, 3 and 5 on course sub 2 (`0x239300`). The floats
// are the executable's words `0x333204` to `0x333220`; the beacon's height is the immediate -832.
struct SceneryBeacon {
  bool present = false;
  float step = 0;        // the angle's step each field (`0x333204`)
  float halfTurn = 0;    // the angle wraps when it is above this (`0x333208`: pi)
  float fullTurn = 0;    // by this (`0x333214`: 2 pi)
  float x = 0, z = 0;    // the turning point's x and z (`0x33320C`, `0x333210`)
  float arm = 0;         // the lamp's distance from it along the bone's z axis (`0x333218`)
  float facing = 0;      // the facing value the lamp needs to show (`0x333220`: 0.8)
  std::array<std::uint8_t, 4> colour{};   // the glow's colour record (`0x302F30`, four words: red, green, blue and the disc's centre alpha; 255, 255, 255, 128)
};
inline constexpr float kSceneryBeaconY = -832.0f;   // the turning point's height (the immediate 0xC4500000)

// Whether a course has the beacon: `0x239300` sets its word for the groups 0, 1, 3 and 5 and clears it when the course's sub is not 2.
constexpr bool sceneryBeaconOn(std::int32_t group, std::int32_t sub) { return sub == 2 && (group == 0 || group == 1 || group == 3 || group == 5); }

}  // namespace kamata::sim
