#pragma once
// The opening cinematic's character for one tick (docs/behaviour/cinematic.md 7.2; D875 and its reversal, D2000): its geometry is static (`SceneCharacterGeometry`: rows and indices, a scene mesh) and what changes every
// tick is a table with one entry for each skinned vertex (the world position, the lit colour, the reflection's coordinates), which the vertex shader reads by the slot the static rows name, and the draws, in the order the
// game's display list is sent, back to front (`0x22D390`, `0x22D810`): the shadow first, then the parts from the first to the last, each its prelude and own pass by batch (the last batch first) and its reflection pass last.
// The table is made on the CPU (`table`: the host skins the parts) or on the GPU (`skinParts` and `matrices`: the executor's skin pass skins them, `CharacterSkinPass`); a tick carries one of the two. Plain data: what each
// part needs is said in the character's own terms (which vertices, which weights, which matrices), the binary layout of the GPU's inputs is the skin pass's.
#include <cstdint>
#include <vector>

#include "core/vec4.h"
#include "render/frontend/scene_ids.h"

namespace kamata::render {

struct CharacterDraw {
  MaterialId material{};
  std::uint32_t firstIndex = 0, indexCount = 0;   // into the character mesh's indices (`SceneCharacterGeometry::mesh`), triangles
};

// One slot of the per-tick table. 40 bytes, as the shader's structured buffer and the skin pass's raw stores lay them out.
struct CharacterVertexGpu {
  float world[4] = {};    // x, y, z in the world (the blended position divided by w); w is not read
  float colour[4] = {};   // the lit colour over 128
  float uv[2] = {};       // the reflection's coordinates over the pass's size
};
static_assert(sizeof(CharacterVertexGpu) == 40);

// Slots [first, first + count) of the table, whose entries the tick holds (in `CharacterTick::table`, one after the other in the order of the ranges).
struct CharacterSlotRange {
  std::uint32_t first = 0, count = 0;
};

inline constexpr std::uint32_t kCharacterBones = 64;

// Where a part's vertices of this tick are: its own rest vertices (`set` below zero), or `frame` of entry `entry` of vertex-animation set `set` (an index in `assets::CinematicCharacter::vertexAnimations`, the entry an
// index in that set's `parts`).
struct CharacterSource {
  std::int32_t set = -1;
  std::uint32_t entry = 0, frame = 0;
  bool operator==(const CharacterSource&) const = default;
};

// What the GPU is to make of one part this tick: the vertices (frame A, and frame B with the morph's weights when `morph`), which of the three programs run (the world position always; the lit colour for a part; the
// reflection's coordinates for a part with a reflection pass) and, for that, which of the tick's matrices the normals turn through.
struct CharacterSkinPart {
  std::uint32_t part = 0;   // 0 to 43; 44 is the shadow's part
  CharacterSource a, b;
  bool morph = false;
  float weightA = 1.0f, weightB = 0.0f, positionScale = 0.0f;
  bool shadow = false;                // the world position goes through the flattened matrices (`CharacterMatrices::flattened`), and there is no colour
  bool colour = false;                // the lit colour (`CharacterMatrices::light`, `lightRows`)
  bool environment = false;           // the reflection's coordinates over the pass's size (`passWidth` and `passHeight`: a power of two)
  bool environmentFromSkin = false;   // the game's type 1: they turn the normal through the skin matrices, not the environment's
  float passWidth = 0.0f, passHeight = 0.0f;
};

// The tick's matrices: each set is one a bone (`kCharacterBones`). `flattened` is the shadow's and is empty without a shadow.
struct CharacterMatrices {
  std::vector<core::Mat4> skin, light, environment, flattened;
  core::Mat4 lightRows;   // the game's light (0x1E24700): the four rows the squared normal goes through

  // Empties the four sets and keeps their storage (a tick that is refilled every frame allocates nothing: `recycleCharacterTick`).
  void clear() {
    skin.clear();
    light.clear();
    environment.clear();
    flattened.clear();
    lightRows = core::Mat4{};
  }
};

struct CharacterTick {
  std::vector<CharacterDraw> draws;
  // The CPU's table: the entries of the slot ranges, one after the other. Empty when the GPU skins.
  std::vector<CharacterVertexGpu> table;
  std::vector<CharacterSlotRange> written;
  // The GPU's inputs: a part for each shown part (and the shadow) and the matrices they read. Empty when the CPU skinned.
  std::vector<CharacterSkinPart> skinParts;
  CharacterMatrices matrices;
};

}  // namespace kamata::render
