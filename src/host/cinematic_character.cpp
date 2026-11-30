#include "host/cinematic_character.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <span>
#include <string>
#include <utility>

#include "host/character_skin_groups.h"
#include "ui/cinematic/character_shadow.h"
#include "ui/cinematic/character_skin.h"

namespace kamata::host {

namespace {

float lane(const core::Vec4& v, int i) { return i == 0 ? v.x : i == 1 ? v.y : v.z; }

// The world-to-view matrix of a camera pose (rows: the axes, then the eye): the rotation turned about, which is all the environment coordinates read (they turn a normal).
core::Mat4 viewOf(const core::Mat4& pose) {
  core::Mat4 v = core::identity();
  for (int i = 0; i < 3; ++i) v.row[i] = {lane(pose.row[0], i), lane(pose.row[1], i), lane(pose.row[2], i), 0.0f};
  return v;
}

// The positions of `frame` of `entry`: a view of the entry's own, not a copy.
std::span<const std::array<std::int16_t, 3>> positionsOf(const assets::VertexAnimationPart& entry, std::uint32_t frame) {
  return std::span<const std::array<std::int16_t, 3>>(entry.positions).subspan(std::size_t{frame} * entry.vertexCount, entry.vertexCount);
}


const assets::VertexAnimationPart* entryOf(const assets::VertexAnimationSet& set, std::uint32_t part) {
  for (const assets::VertexAnimationPart& entry : set.parts) {
    if (entry.part == part) return &entry;
  }
  return nullptr;
}

// The triangles before each strip of `part` (a strip of n records is n - 2 triangles).
CharacterStripLayout stripLayoutOf(const assets::CharacterPart& part) {
  CharacterStripLayout layout;
  std::uint32_t triangles = 0;
  for (const assets::CharacterStrip& strip : part.strips) {
    layout.triangles.push_back(triangles);
    const auto n = static_cast<std::uint32_t>(strip.records.size());
    triangles += n > 2 ? n - 2 : 0;
  }
  layout.triangles.push_back(triangles);
  return layout;
}

// The converted normals of `frame` of `entry`, from the part's cache when it already holds them.
std::span<const std::array<float, 3>> normalsOf(CharacterFrameNormals& cache, const assets::VertexAnimationPart& entry, std::uint32_t frame) {
  if (cache.entry != &entry || cache.frame != frame) {
    const std::size_t begin = std::size_t{frame} * entry.vertexCount;
    cache.normals.resize(entry.vertexCount);
    for (std::size_t i = 0; i < entry.vertexCount; ++i) cache.normals[i] = {entry.normals[begin + i][0] / 4096.0f, entry.normals[begin + i][1] / 4096.0f, entry.normals[begin + i][2] / 4096.0f};
    cache.entry = &entry;
    cache.frame = frame;
  }
  return cache.normals;
}

// The entries of a part's slots: the world position, the lit colour of a part (`colours`; the shadow has none) and no reflection coordinates yet (a part with a reflection pass fills them).
void fillEntries(render::CharacterVertexGpu* entries, const std::vector<core::Vec4>& world, const std::vector<std::array<std::int32_t, 4>>* colours) {
  for (std::size_t i = 0; i < world.size(); ++i) {
    render::CharacterVertexGpu& e = entries[i];
    e.world[0] = world[i].x;
    e.world[1] = world[i].y;
    e.world[2] = world[i].z;
    e.world[3] = 0.0f;
    const std::array<float, 4> colour = colours != nullptr ? render::characterColourOf((*colours)[i]) : std::array<float, 4>{};
    for (std::size_t k = 0; k < 4; ++k) e.colour[k] = colour[k];
    e.uv[0] = e.uv[1] = 0.0f;
  }
}

// The tick's table grows only by how much this tick's count exceeds the vector's size (the entries of the last tick are still there and are written over whole), and `pose` cuts it to the count written.
render::CharacterVertexGpu* takeEntries(render::CharacterTick& out, std::size_t& cursor, std::uint32_t slotBase, std::uint32_t count) {
  out.written.push_back({slotBase, count});
  const std::size_t base = cursor;
  cursor += count;
  if (out.table.size() < cursor) out.table.resize(cursor);
  return out.table.data() + base;
}

}  // namespace

// The clocks of the tick, replayed from the shot's start (one step a tick: `frame + 1` steps).
struct CinematicCharacterPoser::Clocks {
  std::uint32_t steps = 0;
  ui::PhaseClock phase = ui::startPhaseClock();
  const assets::VertexAnimationSet* keySet = nullptr;
};

CinematicCharacterPoser::CinematicCharacterPoser(assets::CinematicCharacter character, assets::CinematicCharacterDraw draw, const render::SceneCharacter& materials)
    : character_(std::move(character)), draw_(std::move(draw)), materials_(materials), geometry_(materials.geometry) {
  skeleton_.parent = character_.hierarchy.parent;
  skeleton_.offsetFromTrack = character_.hierarchy.offsetFromTrack;
  for (const auto& o : character_.restOffsets) skeleton_.restOffset.push_back({o[0], o[1], o[2], o[3]});
  for (const auto& o : character_.restOffsetsSecond) skeleton_.restPosition.push_back({o[0], o[1], o[2], o[3]});
  // (`make` has checked that there are the 44 parts and the shadow's, and the geometry of each.)
  for (std::uint32_t i = 0; i < assets::kCharacterDrawParts; ++i) {
    groups_.push_back(skinGroupsOf(character_.parts[i]));
    layouts_.push_back(stripLayoutOf(character_.parts[i]));
  }
  groups_.push_back(skinGroupsOf(character_.extraParts[0]));
  layouts_.push_back(stripLayoutOf(character_.extraParts[0]));
  normalsA_.resize(assets::kCharacterDrawParts);
  normalsB_.resize(assets::kCharacterDrawParts);
}

core::Outcome<std::unique_ptr<CinematicCharacterPoser>> CinematicCharacterPoser::make(assets::CinematicCharacter character, assets::CinematicCharacterDraw draw, const render::SceneCharacter& materials) {
  using Result = core::Outcome<std::unique_ptr<CinematicCharacterPoser>>;
  if (!materials.present) return Result::failure("the scene has no character");
  if (materials.geometry == nullptr) return Result::failure("the scene's character has no static geometry");
  if (character.parts.size() != assets::kCharacterDrawParts || character.extraParts.size() != 1) return Result::failure("the character pack does not hold the 44 parts and the shadow's");
  const render::SceneCharacterGeometry& g = *materials.geometry;
  for (std::uint32_t i = 0; i <= assets::kCharacterDrawParts; ++i) {
    const assets::CharacterPart& part = i < assets::kCharacterDrawParts ? character.parts[i] : character.extraParts[0];
    if (g.parts[i].slotCount != part.positions.size()) return Result::failure("the scene's character geometry was made for other parts than the poser's");
  }
  return Result::success(std::unique_ptr<CinematicCharacterPoser>(new CinematicCharacterPoser(std::move(character), std::move(draw), materials)));   // NOLINT(modernize-make-unique): the constructor is private
}

core::Status CinematicCharacterPoser::poseBones(const view::CinematicFrame& frame) {
  const view::CinematicCharacterFacts& facts = frame.character;
  if (facts.animation >= character_.rotations.size() || facts.animation >= character_.translations.size()) return core::failed("the shot names a track the character does not have");
  const assets::RotationTrack& rotation = character_.rotations[facts.animation];
  const assets::TranslationTrack& translation = character_.translations[facts.animation];
  if (rotation.frames == 0 || rotation.frames != translation.frames) return core::failed("the character's track is empty or its two tracks differ in length");
  const std::uint32_t trackFrame = std::min(facts.frame, rotation.frames - 1);   // (the game wraps the counter at the track's end: a shot is cut before it does)
  ui::CharacterFrame bones;
  bones.angles = std::span<const std::array<std::int16_t, 3>>(rotation.angles).subspan(std::size_t{trackFrame} * rotation.bones, rotation.bones);
  bones.offsets = std::span<const std::array<float, 4>>(translation.offsets).subspan(std::size_t{trackFrame} * translation.entries, translation.entries);
  skin_ = ui::evaluateBones(skeleton_, bones, ui::characterPlacement({facts.placement[0], facts.placement[1], facts.placement[2], 0.0f}));
  if (skin_.size() != assets::kCharacterBones) return core::failed("the track's frame does not match the skeleton");

  // The matrices of the tick (`0x231500`): the environment's (skin x view) and the light's (skin x the shot's basis); the clip is not used (the picture's projection is the renderer's).
  const core::Mat4 view = viewOf(frame.camera.pose), noClip = core::identity();
  environmentMatrices_.clear();
  lightMatrices_.clear();
  for (const core::Mat4& m : skin_) {
    const ui::BoneMatrices composed = ui::composeBoneMatrices(m, view, noClip, facts.light.basis);
    environmentMatrices_.push_back(composed.environment);
    lightMatrices_.push_back(composed.light);
  }
  return core::done();
}

core::Status CinematicCharacterPoser::startClocks(const view::CinematicCharacterFacts& facts, Clocks& clocks) const {
  clocks.steps = facts.frame + 1;
  if (facts.hasPhases) {
    for (std::uint32_t i = 0; i < clocks.steps; ++i) {
      if (!ui::stepPhaseClock(clocks.phase, std::span<const std::int32_t, view::kCinematicPhaseWords>(facts.phases), i)) return core::failed("the shot's morph table is not the form the game reads");
    }
  }
  if (facts.keyAnimation >= 0) {
    const std::uint32_t section = assets::kVertexAnimationFirst + static_cast<std::uint32_t>(facts.keyAnimation);
    if (section < assets::kMorphTargetFirst || section - assets::kMorphTargetFirst >= character_.vertexAnimations.size()) return core::failed("the shot names a vertex animation the character does not have");
    clocks.keySet = &character_.vertexAnimations[section - assets::kMorphTargetFirst];
  }
  return core::done();
}

// Fills the scratch with the vertices of part `index` for the tick's skinning: its own run, or the morph between two expression sets (the game's type 3: the weight of the second is the clock's), or the two key
// frames the clock of a baked animation (type 2) is between. The source is both the spans the CPU's functions take (the normals converted only when the CPU skins) and which frames they are (the GPU's description).
void CinematicCharacterPoser::choosePartMorph(std::uint32_t index, const view::CinematicCharacterFacts& facts, const Clocks& clocks, CharacterSkinning where) {
  const assets::CharacterPart& part = character_.parts[index];
  const bool cpu = where == CharacterSkinning::Cpu;
  ui::PartVertices& v = source_.vertices;
  v = {};
  v.positions = part.positions;
  v.normals = part.normals;
  v.positionScale = character_.partSetHeader.positionScale;
  v.groups = groups_[index];
  v.weights = part.weights;
  v.rigidBone = static_cast<std::uint16_t>(assets::kCharacterRigidBone);
  source_.skinnedType = part.skinned;
  source_.morph = false;
  source_.a = source_.b = {};   // the part's own vertices
  if (facts.hasPhases) {
    const auto phaseSet = [&](std::uint32_t section) -> const assets::VertexAnimationSet* {
      return section >= assets::kMorphTargetFirst && section - assets::kMorphTargetFirst < character_.vertexAnimations.size() ? &character_.vertexAnimations[section - assets::kMorphTargetFirst] : nullptr;
    };
    const assets::VertexAnimationSet *setA = phaseSet(clocks.phase.setA), *setB = phaseSet(clocks.phase.setB);
    const assets::VertexAnimationPart *a = setA ? entryOf(*setA, index) : nullptr, *b = setB ? entryOf(*setB, index) : nullptr;
    if (a && b) {
      v.positions = positionsOf(*a, 0);
      v.morphPositions = positionsOf(*b, 0);
      if (cpu) {
        v.normals = normalsOf(normalsA_[index], *a, 0);
        v.morphNormals = normalsOf(normalsB_[index], *b, 0);
      }
      source_.a = {static_cast<std::int32_t>(setA - character_.vertexAnimations.data()), static_cast<std::uint32_t>(a - setA->parts.data()), 0};
      source_.b = {static_cast<std::int32_t>(setB - character_.vertexAnimations.data()), static_cast<std::uint32_t>(b - setB->parts.data()), 0};
      source_.morph = true;
      v.weightA = static_cast<float>(1.0 - static_cast<double>(clocks.phase.weightB));
      v.weightB = clocks.phase.weightB;
      source_.skinnedType = false;
      return;
    }
  }
  // A part the shot's expression sets do not hold keeps its baked animation (the hair's, in the shots that morph the face: the part's type is the record's, a part at a time, 7.1).
  if (clocks.keySet != nullptr) {
    if (const assets::VertexAnimationPart* entry = entryOf(*clocks.keySet, index)) {
      ui::KeyClock clock = ui::startKeyClock(clocks.keySet->firstCounter);
      ui::KeyStep step;
      for (std::uint32_t i = 0; i < clocks.steps; ++i) step = ui::stepKeyClock(clock, entry->keys, clocks.keySet->lastCounter, clocks.keySet->firstCounter);
      v.positions = positionsOf(*entry, step.frameA);
      v.morphPositions = positionsOf(*entry, step.frameB);
      if (cpu) {
        v.normals = normalsOf(normalsA_[index], *entry, step.frameA);
        v.morphNormals = normalsOf(normalsB_[index], *entry, step.frameB);
      }
      const auto set = static_cast<std::int32_t>(clocks.keySet - character_.vertexAnimations.data());
      const auto at = static_cast<std::uint32_t>(entry - clocks.keySet->parts.data());
      source_.a = {set, at, step.frameA};
      source_.b = {set, at, step.frameB};
      source_.morph = true;
      v.weightA = step.weightA;
      v.weightB = 1.0f - step.weightA;
      v.positionScale = clocks.keySet->scale;
      source_.skinnedType = false;
    }
  }
}

// The draws of a part in the order the chip receives them (7.1): the game's display list is sent back to front, link by link. A part with no prelude, or in a shot with the extra passes off, links its own pass once, every
// batch behind one register list: one draw, the strips first to last. A part with a prelude links each batch's prelude and then its own pass: the batches last to first, each its own pass and then its prelude. The
// environment pass, linked first, is the part's last. A draw is a range of the character mesh's indices: the strips' triangles are the part's own pass's, in strip order.
void CinematicCharacterPoser::addDraws(std::uint32_t index, const view::CinematicCharacterFacts& facts, bool environment, render::CharacterTick& out) const {
  const assets::CharacterPart& part = character_.parts[index];
  const render::CharacterPartLayout& at = geometry_->parts[index];
  const CharacterStripLayout& layout = layouts_[index];
  const render::SceneCharacterPart& materials = materials_.parts[index];
  const auto draw = [&](render::MaterialId material, std::size_t firstStrip, std::size_t endStrip) {
    const std::uint32_t triangles = layout.triangles[endStrip] - layout.triangles[firstStrip];
    if (triangles > 0) out.draws.push_back({material, at.ownFirstIndex + 3 * layout.triangles[firstStrip], 3 * triangles});
  };
  const bool extraPasses = !facts.extraPassesOff;   // the part's `+0x86`: set, `0x22D810` sends neither the reflection nor the prelude
  if (!extraPasses || materials.prelude == render::kNoMaterial) {
    if (materials.own != render::kNoMaterial) draw(materials.own, 0, part.strips.size());
  } else {
    std::size_t batchEnd = part.strips.size();
    for (std::size_t s = part.strips.size(); s-- > 0;) {   // a batch ends at a strip that says so, and at the last
      if (s != 0 && !part.strips[s - 1].endsBatch) continue;
      if (materials.own != render::kNoMaterial) draw(materials.own, s, batchEnd);
      draw(materials.prelude, s, batchEnd);
      batchEnd = s;
    }
  }
  if (environment && at.environmentIndexCount > 0) out.draws.push_back({materials.environment, at.environmentFirstIndex, at.environmentIndexCount});
}

// One shown part (`0x22D390`, `0x22D810`) from the scratch `choosePartMorph` filled: its skinned vertices (the reflection's coordinates and the record's constant colour for the reflection pass are the static rows') into the
// tick's table, or as a job for the GPU, and its draws.
void CinematicCharacterPoser::appendPart(std::uint32_t index, const view::CinematicCharacterFacts& facts, render::CharacterTick& out, CharacterSkinning where) {
  const assets::CharacterPartDraw& partDraw = draw_.parts[index];
  const render::SceneCharacterPart& materials = materials_.parts[index];
  const render::CharacterPartLayout& at = geometry_->parts[index];
  const ui::PartVertices& v = source_.vertices;
  const bool extraPasses = !facts.extraPassesOff;
  const bool environment = extraPasses && partDraw.environment.present && materials.environment != render::kNoMaterial;
  if (where == CharacterSkinning::Gpu) {
    render::CharacterSkinPart skinPart = skinPartOf(index);
    skinPart.colour = true;
    skinPart.environment = environment;
    if (environment) {
      skinPart.environmentFromSkin = source_.skinnedType;   // (the skin's matrices, or the environment's)
      skinPart.passWidth = partDraw.environment.width;
      skinPart.passHeight = partDraw.environment.height;
    }
    out.skinParts.push_back(skinPart);
    addDraws(index, facts, environment, out);
    return;
  }
  ui::skinPositions(v, skin_, blended_);   // the world matrices: the position is the world's
  ui::skinColours(v, lightMatrices_, facts.light.colours, colours_);
  for (core::Vec4& p : blended_) p = ui::normalizeByW(p);   // the world position of each vertex, divided once (each record that names the vertex reads the same value)
  render::CharacterVertexGpu* entries = takeEntries(out, tableCursor_, at.slotBase, at.slotCount);
  fillEntries(entries, blended_, &colours_);
  if (environment) {
    const assets::CharacterExtraPass& pass = partDraw.environment;
    ui::skinEnvironment(v, source_.skinnedType ? std::span<const core::Mat4>(skin_) : std::span<const core::Mat4>(environmentMatrices_), pass.width * 0.5f, pass.height * 0.5f, environmentUv_);
    for (std::size_t i = 0; i < environmentUv_.size(); ++i) {   // over the picture's size, once a vertex
      entries[i].uv[0] = environmentUv_[i][0] / pass.width;
      entries[i].uv[1] = environmentUv_[i][1] / pass.height;
    }
  }
  addDraws(index, facts, environment, out);
}

// What the skin pass needs of the part the scratch holds: which vertices (the frames) and the morph's weights; the caller says which programs.
render::CharacterSkinPart CinematicCharacterPoser::skinPartOf(std::uint32_t index) const {
  const ui::PartVertices& v = source_.vertices;
  render::CharacterSkinPart part;
  part.part = index;
  part.a = source_.a;
  part.b = source_.b;
  part.morph = source_.morph;
  part.weightA = v.weightA;
  part.weightB = v.weightB;
  part.positionScale = v.positionScale;
  return part;
}

// The shadow (`0x230FF8`, `0x22D748`): section 1's part through the skins flattened along the light, in the mode-5 colour (the static rows'); the light direction is `0x1E2CFE0`, the first column of the basis turned back.
core::Status CinematicCharacterPoser::appendShadow(const view::CinematicCharacterFacts& facts, render::CharacterTick& out, CharacterSkinning where) {
  const assets::CharacterPart& part = character_.extraParts[0];
  const render::CharacterPartLayout& at = geometry_->parts[assets::kCharacterDrawParts];
  ui::PartVertices& v = source_.vertices;
  v = {};
  v.positions = part.positions;
  v.normals = part.normals;
  v.positionScale = character_.extraPartSetHeader.positionScale;
  v.groups = groups_[assets::kCharacterDrawParts];
  v.weights = part.weights;
  v.rigidBone = static_cast<std::uint16_t>(assets::kShadowRigidBone);
  source_.morph = false;
  const core::Vec4 light{-facts.light.basis.row[0].x, -facts.light.basis.row[1].x, -facts.light.basis.row[2].x, 0.0f};
  std::vector<core::Mat4> flattened = ui::shadowPositionMatrices(skin_, facts.placement[1], light, core::identity(), core::identity());
  if (flattened.size() != render::kCharacterBones) return core::failed("the shadow's flattened matrices are not one for each of the 64 bones");
  if (where == CharacterSkinning::Gpu) {
    source_.a = source_.b = {};
    render::CharacterSkinPart skinPart = skinPartOf(assets::kCharacterDrawParts);
    skinPart.shadow = true;
    out.skinParts.push_back(skinPart);
    out.matrices.flattened.assign(flattened.begin(), flattened.end());   // (copied: the tick's storage is kept from tick to tick)
  } else {
    ui::skinPositions(v, flattened, blended_);
    for (core::Vec4& p : blended_) p = ui::normalizeByW(p);
    fillEntries(takeEntries(out, tableCursor_, at.slotBase, at.slotCount), blended_, nullptr);
  }
  if (at.ownIndexCount > 0) out.draws.push_back({materials_.shadow, at.ownFirstIndex, at.ownIndexCount});
  return core::done();
}

// The bones, the clocks, then the shadow and the shown parts into `out`.
core::Status CinematicCharacterPoser::poseParts(const view::CinematicFrame& frame, render::CharacterTick& out, CharacterSkinning where) {
  const view::CinematicCharacterFacts& facts = frame.character;
  if (const core::Status bones = poseBones(frame); !bones.ok()) return bones;
  Clocks clocks;
  if (const core::Status started = startClocks(facts, clocks); !started.ok()) return started;
  if (where == CharacterSkinning::Gpu) {   // the bones' matrices the skin pass reads: the skin's, the light's, the environment's (the shadow's flattened ones follow)
    out.matrices.skin = skin_;
    out.matrices.light = lightMatrices_;
    out.matrices.environment = environmentMatrices_;
    out.matrices.lightRows = facts.light.colours;
  }
  // The chip receives the display list back to front (7.1): the shadow first, then the parts from the first to the last.
  if (facts.shadow && materials_.shadow != render::kNoMaterial) {
    if (const core::Status shadow = appendShadow(facts, out, where); !shadow.ok()) return shadow;
  }
  for (std::uint32_t index = 0; index < assets::kCharacterDrawParts; ++index) {
    if (facts.hidden[index] != 0) continue;
    choosePartMorph(index, facts, clocks, where);
    appendPart(index, facts, out, where);
  }
  return core::done();
}

core::Status CinematicCharacterPoser::pose(const view::CinematicFrame& frame, render::CharacterTick& out, CharacterSkinning where) {
  if (where == CharacterSkinning::Gpu && !geometry_->gpuRefusal.empty()) return core::failed("the GPU may not skin this character: " + geometry_->gpuRefusal);
  out.draws.clear();   // the tick's buffers keep their storage from tick to tick (the table: its entries are written over whole and the vector is cut to the count)
  out.written.clear();
  out.skinParts.clear();
  out.matrices.clear();
  tableCursor_ = 0;
  const core::Status posed = frame.character.present ? poseParts(frame, out, where) : core::done();
  if (posed.ok() && frame.character.present) {
    out.table.resize(tableCursor_);
  } else {
    out.table.clear();   // no character, or a refusal: nothing of the tick is left
    out.draws.clear();
    out.written.clear();
    out.skinParts.clear();
    out.matrices.clear();
  }
  return posed;
}

}  // namespace kamata::host
