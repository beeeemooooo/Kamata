#pragma once
// What the GPU's skinning of the opening cinematic's character reads that never changes (D2000): the character's vertices as the skin pass takes them, in plain terms. The host makes it from the assets and the ui's
// rule for a part's runs (`host::buildCharacterSkinData`); the executor's `CharacterSkinPass` packs it for the shader and makes it resident. Rest vertices of the 45 parts (the 44 and the shadow's) come first, then every
// frame of every vertex animation; a tick (`CharacterSkinPart`) names a vertex source by part, set, entry and frame.
#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace kamata::render {

inline constexpr std::size_t kCharacterSkinParts = 45;   // the character's 44 parts and the shadow's (`render::kCharacterParts` + 1: character_geometry.h asserts it)

// A run of vertices that share their bones (`ui::SkinRun`, in the pool's own indices).
struct CharacterSkinRun {
  std::uint32_t begin = 0, count = 0;
  std::array<std::uint16_t, 4> bone{};
  bool skinned = false, weighted = false;
};

struct CharacterSkinPartData {
  std::uint32_t vertexCount = 0;   // the part's vertices (every frame of an animation of it has as many)
  std::uint32_t restBase = 0;      // the index of its first rest vertex in `positions` and `normals`
  std::uint32_t slotBase = 0;      // its first slot in the tick's table
  std::uint32_t weightBase = 0, weightCount = 0;   // its weights in `weights` (none for a rigid part)
  std::uint32_t runFirst = 0, runCount = 0;        // its runs in `runs`
};

struct CharacterSkinEntry {
  std::uint32_t part = 0;     // the part the animation moves
  std::uint32_t base = 0;     // the index of frame 0's first vertex in `positions` and `normals`
  std::uint32_t frames = 0;   // each of the part's vertex count
};

struct CharacterSkinData {
  std::vector<std::array<std::int16_t, 3>> positions;   // the file's integers
  std::vector<std::array<std::int16_t, 3>> normals;     // the file's integers (over 4,096 they are the normals), parallel to `positions`
  std::vector<std::array<std::uint8_t, 4>> weights;     // four bytes a vertex, the skinned parts' in the order of their groups
  std::vector<CharacterSkinRun> runs;
  std::array<CharacterSkinPartData, kCharacterSkinParts> parts{};   // the 44 parts, then the shadow's
  std::vector<std::vector<CharacterSkinEntry>> animations;   // [vertex-animation set][entry of the set]
  std::uint32_t slotCount = 0;                          // the table's slots in all
  std::uint64_t fingerprint = 0;                        // a hash of all of the above: equal data, equal fingerprint (a pass made over it is the pass of the next load of the same character)
};

}  // namespace kamata::render
