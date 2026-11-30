#pragma once
// The opening cinematic's character as static scene geometry (docs/behaviour/cinematic.md 7.2; D875 and its reversal, D2000): what does not change from tick to tick is made once, at load.
//
//  - The rows: one `SceneVertex` for each record of each strip of each part's own pass and reflection pass, and of the shadow, in strip order. A row holds what the tick does not change (the picture's coordinates of the
//    own pass, the constant colour of the reflection and the shadow) and, in its normal's first two floats, the slot of the skinned vertex it belongs to and flags that say which of the vertex's values the tick's table
//    gives (`setCharacterSlot`; the shader reads them back with its own accessors, execute_layout.h). They are one scene mesh (`SceneCharacterGeometry::mesh`) with the index table of every pass's triangles, so a draw
//    of the character is an ordinary mesh draw whose range of indices a part and a strip give.
//  - The slots: a part's skinned vertices, `slotCount` in all, which the rows of its passes name by `slotBase + position`. The tick's table has an entry for each (`CharacterVertexGpu`).
// Made from the assets alone, so a test with synthetic parts builds it like the load does. The GPU's static skinning data is the host's (`CharacterSkinData`, `host::buildCharacterSkinData`), not the scene's.
#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "assets/cinematic_character.h"
#include "assets/cinematic_character_draw.h"
#include "core/outcome.h"
#include "render/frontend/character_skin_data.h"
#include "render/frontend/character_tick.h"
#include "render/frontend/scene.h"

namespace kamata::render {

// The slot and the flags of a character row, in the normal (a character row has no normal). Integers up to 2^24 are exact floats; a bit-cast integer would be a denormal, which the input assembler may flush.
inline constexpr std::uint32_t kCharacterRowColour = 1;   // the colour is the table's (the own pass)
inline constexpr std::uint32_t kCharacterRowUv = 2;       // the picture's coordinates are the table's (the reflection pass)
inline void setCharacterSlot(SceneVertex& row, std::uint32_t slot, std::uint32_t flags) {
  row.normal[0] = static_cast<float>(slot);
  row.normal[1] = static_cast<float>(flags);
}
inline std::uint32_t characterSlotOf(const SceneVertex& row) { return static_cast<std::uint32_t>(row.normal[0]); }
inline std::uint32_t characterFlagsOf(const SceneVertex& row) { return static_cast<std::uint32_t>(row.normal[1]); }

// The vertex the shader makes of a row and its slot's table entry (the vertex shader's selection in C++: the tests and tools use it to see the triangles a tick draws): the world position from the table, the colour and the
// picture's coordinates from the table or the row as the row's flags say, no normal and no second colour.
inline SceneVertex expandCharacterRow(const SceneVertex& row, const CharacterVertexGpu& entry) {
  SceneVertex out;
  for (std::size_t i = 0; i < 3; ++i) out.position[i] = entry.world[i];
  const std::uint32_t flags = characterFlagsOf(row);
  for (std::size_t i = 0; i < 4; ++i) out.colour[i] = (flags & kCharacterRowColour) != 0 ? entry.colour[i] : row.colour[i];
  for (std::size_t i = 0; i < 2; ++i) out.uv[i] = (flags & kCharacterRowUv) != 0 ? entry.uv[i] : row.uv[i];
  return out;
}

// The vertex colour of a lit or constant colour: the game's byte over 128 (a power of two: the product is exact).
inline std::array<float, 4> characterColourOf(const std::array<std::int32_t, 4>& colour) {
  constexpr float kOneOver128 = 1.0f / 128.0f;
  std::array<float, 4> out;
  for (std::size_t i = 0; i < 4; ++i) out[i] = static_cast<float>(colour[i]) * kOneOver128;
  return out;
}

inline constexpr std::uint32_t kCharacterParts = assets::kCharacterDrawParts;   // the 44 parts; the shadow's part is the 45th entry of the tables
static_assert(kCharacterSkinParts == kCharacterParts + 1 && assets::kCharacterBones == kCharacterBones, "the GPU's tables and matrices are those of the character");

// Where a part's slots and index ranges are. The own pass's indices of strip s are `ownFirstIndex + 3 * triangles before s`; the reflection's are one range. The shadow's (entry 44) own range is its triangles.
struct CharacterPartLayout {
  std::uint32_t slotBase = 0, slotCount = 0;
  std::uint32_t ownFirstIndex = 0, ownIndexCount = 0;
  std::uint32_t environmentFirstIndex = 0, environmentIndexCount = 0;   // 0 when the part has no reflection pass
};

struct SceneCharacterGeometry {
  MeshId mesh{};   // set when the mesh is added to the scene
  std::array<CharacterPartLayout, kCharacterParts + 1> parts{};
  std::uint32_t slotCount = 0;
  // Why the GPU may not skin this character (empty: it may): a reflection picture whose size is not a power of two (the shader multiplies by the size's exact reciprocal), normals that are not integers over 4,096 (the
  // GPU's data holds the integers), a skinned part whose weights are fewer than the vertices its skin groups cover, or whose vertices the groups do not all cover (their weights are zero, the blended w is zero, 1 / w is infinity and the
  // CPU's 0 x infinity is a NaN whose bits are the hardware's own: the GPU's differ, and no check can say they are the same number).
  std::string gpuRefusal;
};

struct BuiltCharacter {
  SceneMesh mesh;
  SceneCharacterGeometry geometry;
};

// The rows, indices and slots of `character`. Fails for a record whose position and normal indices differ (the table is read by one slot for both) and a part with no draw record.
core::Outcome<BuiltCharacter> buildCharacterGeometry(const assets::CinematicCharacter& character, const assets::CinematicCharacterDraw& draw);

}  // namespace kamata::render
