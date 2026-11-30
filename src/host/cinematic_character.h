#pragma once
// The opening cinematic's character as the tick's table and draws (docs/behaviour/cinematic.md 7.2; register D875 and its reversal of 2026-11-24): each tick the host poses the 64 bones of the shot's track
// (`ui::evaluateBones`) and decides, for each part that is shown, which vertices it is drawn from (the rest pose, the morph between two expression sets, the key frames of a baked animation). The skinning of those vertices
// with the game's vector-unit programs (`ui::skinPositions`, `skinColours`, `skinEnvironment`, plain float functions, the lockstep's reference) is done
//  - on the CPU, into the tick's table (`render::CharacterTick::table`: the world position, the lit colour and the reflection's coordinates of every skinned vertex, one entry a slot), or
//  - on the GPU: the tick then carries only what each part needs (`skinParts`: which vertices, which weights, which programs) and the bones' matrices (`matrices`), and the executor's skin pass makes the same table, bit for
//    bit (`render::CharacterSkinPass`, a second copy of the maths in HLSL that D2000 sanctions and the start-up check guards).
// The geometry the draws take is static (`render::SceneCharacterGeometry`: rows and indices of the scene's character mesh); the draws, in the order the chip receives them (`0x22D390`, `0x22D810`: the display list is sent
// back to front, so the shadow first, then the parts from the first to the last, each part's batches last to first with the own pass and its prelude, and its reflection pass last), are ranges of those indices.
//
// It is the one place that knows the cinematic's character in both forms (the assets' parts and the ui's maths): `render` knows the rows, the table and the passes, not the maths or the clocks (the skin pass's shader
// is the maths' one second copy), `ui` and `assets` know nothing of each other.
#include <array>
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

#include "assets/cinematic_character.h"
#include "assets/cinematic_character_draw.h"
#include "core/outcome.h"
#include "render/frontend/character_geometry.h"
#include "render/frontend/character_tick.h"
#include "render/frontend/scene.h"
#include "ui/cinematic/character_rig.h"
#include "ui/cinematic/character_skin.h"
#include "view/cinematic_frame.h"

namespace kamata::host {

// The normals of one frame of a part's vertex animation as floats (the file's integers over 4,096), kept for as long as the part is on that frame (a shot's expression frame, a baked animation's key frame): they are
// converted again only when the (entry, frame) changes, and only the frames in use are held (all frames converted at load would be the RAM the load's reduction gave back).
struct CharacterFrameNormals {
  const assets::VertexAnimationPart* entry = nullptr;
  std::uint32_t frame = 0;
  std::vector<std::array<float, 3>> normals;
};

// The triangles before each strip of a part (one more entry: the total): a strip of n records is n - 2 triangles. Fixed by the part: made once.
struct CharacterStripLayout {
  std::vector<std::uint32_t> triangles;
};

// Where a tick's skinning is done (`CinematicCharacterPoser::pose`'s argument).
enum class CharacterSkinning { Cpu, Gpu };

class CinematicCharacterPoser {
 public:
  // Keeps the character's data and the scene's materials of its passes and its static geometry (`render::Scene::cinematic.character`, which must be present and hold the geometry). Fails for a scene with no character.
  static core::Outcome<std::unique_ptr<CinematicCharacterPoser>> make(assets::CinematicCharacter character, assets::CinematicCharacterDraw draw, const render::SceneCharacter& materials);

  // The character of `frame` (its `character` facts and its camera), skinned `where`: on the CPU into the tick's table, or described for the GPU (parts and matrices). Empty (no draws) for a frame with no character. Fails for a
  // track or a vertex animation the character does not have, a shadow whose matrices are not one a bone, and the GPU for a character it may not skin (`SceneCharacterGeometry::gpuRefusal`).
  // `out` is reused from tick to tick and ends equal to what a fresh tick would hold: its vectors are cleared (the storage stays; the frame builder gives it back the last stream's, `FrameBuilder::build`), the table's
  // entries are written whole, and the poser keeps its scratch.
  core::Status pose(const view::CinematicFrame& frame, render::CharacterTick& out, CharacterSkinning where);

 private:
  struct Clocks;
  // A part's vertices for the tick's skinning functions: views of the part's own arrays, or of the animation frames it is drawn between and their converted normals (`normalsA_`, `normalsB_`; the CPU's), and which
  // frames they are (the GPU's description, `render::CharacterSource`).
  struct PartSource {
    ui::PartVertices vertices;
    bool skinnedType = false;   // the game's type 1: the environment coordinates take the skin matrices (docs/behaviour/cinematic.md 7.2, D848)
    render::CharacterSource a, b;
    bool morph = false;
  };

  CinematicCharacterPoser(assets::CinematicCharacter character, assets::CinematicCharacterDraw draw, const render::SceneCharacter& materials);

  assets::CinematicCharacter character_;
  assets::CinematicCharacterDraw draw_;
  render::SceneCharacter materials_;
  std::shared_ptr<const render::SceneCharacterGeometry> geometry_;
  ui::CharacterSkeleton skeleton_;

  core::Status poseBones(const view::CinematicFrame& frame);
  core::Status startClocks(const view::CinematicCharacterFacts& facts, Clocks& clocks) const;
  void choosePartMorph(std::uint32_t index, const view::CinematicCharacterFacts& facts, const Clocks& clocks, CharacterSkinning where);
  core::Status poseParts(const view::CinematicFrame& frame, render::CharacterTick& out, CharacterSkinning where);
  void appendPart(std::uint32_t index, const view::CinematicCharacterFacts& facts, render::CharacterTick& out, CharacterSkinning where);
  core::Status appendShadow(const view::CinematicCharacterFacts& facts, render::CharacterTick& out, CharacterSkinning where);
  void addDraws(std::uint32_t index, const view::CinematicCharacterFacts& facts, bool environment, render::CharacterTick& out) const;
  render::CharacterSkinPart skinPartOf(std::uint32_t index) const;

  // The tick's scratch, kept so that the skinning functions allocate nothing once the largest part has been seen (D894). The animation frames are views of the entries' own integers; only their normals are converted (`normalsA_`,
  // `normalsB_`: the frames in use, per part, about 0.5 MB in all, the CPU's only), and again only when the (entry, frame) changes.
  std::vector<core::Mat4> skin_, environmentMatrices_, lightMatrices_;
  std::vector<core::Vec4> blended_;
  std::vector<std::array<std::int32_t, 4>> colours_;
  std::vector<std::array<float, 2>> environmentUv_;
  PartSource source_;
  std::size_t tableCursor_ = 0;   // the entries of the tick's table written so far
  // Fixed by the character and its draw record, made once: for each part (the 44, then the shadow's) its skin groups and strip layout.
  std::vector<std::vector<ui::SkinGroup>> groups_;
  std::vector<CharacterStripLayout> layouts_;
  std::vector<CharacterFrameNormals> normalsA_, normalsB_;   // per part, the two frames the part is drawn between
};

}  // namespace kamata::host
