#pragma once
// The cinematic character's animation: the bones' matrices from the skeleton and a frame of the tracks (the game's 0x230658, 0x230200, 0x2313E8, 0x231430, 0x231500), and the clocks of the vertex animations (0x231F80, 0x2321F8).
// Pure functions of plain data (docs/behaviour/cinematic.md 5): the assets layer's structures are copied into these by the caller, this layer includes nothing above `core`.
//
// A bone has an angle about each axis (a track frame: 16-bit integers of `value * 2 pi / 65,536`, the value read as unsigned and brought into (-pi, pi]) and an offset from its parent (the rest offset, or a vector of the
// translation track for the bones the hierarchy flags). Its local matrix is the rotation about z, then y, then x (the game's 0x2CA7C0 turns the identity by z, y and x in that order) with the offset in row 3; its world
// matrix is the local one times its parent's (the matrices are rows: `core::rotateRows(parent, local)`); the skin matrix moves the vertex by the bone's rest position first (the world translation less the rest position
// turned by the world rotation) and is then placed in the world: `skin = world' * placement`.
#include <array>
#include <cstdint>
#include <span>
#include <vector>

#include "core/vec4.h"

namespace kamata::ui {

struct CharacterSkeleton {
  std::vector<std::int16_t> parent;             // -1 for the root; always an earlier bone
  std::vector<std::uint8_t> offsetFromTrack;    // 1: the bone's offset is the next entry of the frame's translations
  std::vector<core::Vec4> restOffset;           // the bone's offset from its parent (sections 0x25 and 0x4E)
  std::vector<core::Vec4> restPosition;         // the bone's rest position (sections 0x26 and 0x4F)
};

// A frame of the tracks: three angle integers for each bone and a vector for each flagged bone, in the bones' order.
struct CharacterFrame {
  std::span<const std::array<std::int16_t, 3>> angles;
  std::span<const std::array<float, 4>> offsets;
};

// The game's angle: the unsigned halfword turned into radians as `(v + v) * pi * 2^-16`, minus 2 pi when above pi.
float characterAngle(std::int16_t raw);

// 0x2313E8 for the placement of the character (the angles are zero in the cinematic): the identity turned by zero and the position in row 3.
core::Mat4 characterPlacement(const core::Vec4& position);

// The skin matrices of every bone (the game's +0x60 of each bone record after 0x230658), or an empty vector when the frame does not match the skeleton.
std::vector<core::Mat4> evaluateBones(const CharacterSkeleton& skeleton, const CharacterFrame& frame, const core::Mat4& placement);

// What 0x231500 makes of a skin matrix and the three matrices of the frame: with the view `v`, the clip matrix `c` and the light basis `l`.
struct BoneMatrices {
  core::Mat4 position;      // skin * v * c   (the game's +0xA0)
  core::Mat4 environment;   // skin * v       (+0xE0)
  core::Mat4 light;         // skin * l       (+0x120)
};
BoneMatrices composeBoneMatrices(const core::Mat4& skin, const core::Mat4& view, const core::Mat4& clip, const core::Mat4& lightBasis);

// The clock of a baked vertex animation of one part (0x231F80): the part is between key frames `index` and `index + 1`; `counter` counts up from the set's first counter to its last. `weight` is the fraction of the
// way back to key frame `index` (1 at the key, falling to 0 at the next: the game's value `(next - counter) / (next - key)`).
struct KeyClock {
  std::uint32_t index = 0;
  std::uint32_t counter = 0;
};
struct KeyStep {
  std::uint32_t frameA = 0, frameB = 0;
  float weightA = 0.0f;
};
// Starts a clock at the set's first counter. Steps it once: the result is what the draw of this tick uses.
KeyClock startKeyClock(std::uint16_t firstCounter);
KeyStep stepKeyClock(KeyClock& clock, std::span<const std::uint16_t> keys, std::uint16_t lastCounter, std::uint16_t firstCounter);

// The clock of the morph phases of a shot (0x2321F8): a table of 16 words, the ticks the phases end on (first 8, the last followed by -1) and the vertex-animation sets (the second 8). `setA` and `setB` are indices into
// the table's sets for the draw of this tick and `weightB` is the weight of set B (the weight of A is one less: the game takes it through a double).
struct PhaseClock {
  std::uint32_t index = 0;
  std::uint32_t state = 2;   // 2: running, 1: finished (the last sets are held), 0: none
  float weightB = 0.0f;
  std::uint32_t setA = 0, setB = 0;
};
PhaseClock startPhaseClock();
// `frame` is the shot's frame counter before this tick's evaluation. Returns false when the table is not the form the game reads.
bool stepPhaseClock(PhaseClock& clock, std::span<const std::int32_t, 16> table, std::uint32_t frame);

}  // namespace kamata::ui
