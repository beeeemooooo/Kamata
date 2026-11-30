// The order of the cinematic character's draws (docs/behaviour/cinematic.md 7.1; D914, D961): the chip receives the display list back to front, link by link, so the shadow comes first, then each shown part: a part
// with a prelude its batches from the last to the first (each batch's own pass, then its prelude), a part with none (or in a shot with the extra passes off) its own pass once, the strips first to last; and the
// part's environment pass after them all. And the vertices a part is drawn from (D960): a part the shot's expression sets do not hold keeps its baked animation. Synthetic parts on a skeleton with no motion.
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include "assets/cinematic_character.h"
#include "assets/cinematic_character_draw.h"
#include "check.h"
#include "core/vec4.h"
#include "host/cinematic_character.h"
#include "render/frontend/build_frame.h"
#include "render/frontend/character_geometry.h"
#include "render/frontend/character_tick.h"
#include "render/frontend/command_stream.h"
#include "view/cinematic_frame.h"

int g_failures = 0;

namespace {

using namespace kamata;

constexpr render::MaterialId kOwn{10}, kPrelude{11}, kEnvironment{12}, kShadow{13};

assets::CharacterStrip stripOf(std::uint16_t first, bool endsBatch) {
  assets::CharacterStrip strip;
  strip.endsBatch = endsBatch;
  for (std::uint16_t i = 0; i < 3; ++i) strip.records.push_back({0, static_cast<std::uint16_t>(first + i), static_cast<std::uint16_t>(first + i), 0});
  return strip;
}

// A rigid part of six vertices and two strips (one triangle each), the first ending a batch.
assets::CharacterPart twoBatchPart() {
  assets::CharacterPart part;
  part.positions.assign(6, {1, 2, 3});
  part.normals.assign(6, {0.0f, 0.0f, 1.0f});
  part.texcoords.push_back({0, 0});
  part.strips = {stripOf(0, true), stripOf(3, false)};
  return part;
}

assets::CinematicCharacter syntheticCharacter() {
  assets::CinematicCharacter c;
  c.parts.assign(assets::kCharacterDrawParts, assets::CharacterPart{});
  c.parts[0] = twoBatchPart();
  c.extraParts.push_back(twoBatchPart());
  c.partSetHeader.positionScale = 1.0f;
  c.extraPartSetHeader.positionScale = 1.0f;
  c.hierarchy.parent.assign(assets::kCharacterBones, -1);
  c.hierarchy.offsetFromTrack.assign(assets::kCharacterBones, 0);
  c.restOffsets.assign(assets::kCharacterBones, {0.0f, 0.0f, 0.0f, 1.0f});
  c.restOffsetsSecond.assign(assets::kCharacterBones, {0.0f, 0.0f, 0.0f, 1.0f});
  assets::RotationTrack rotation;
  rotation.bones = assets::kCharacterBones;
  rotation.frames = 1;
  rotation.angles.assign(assets::kCharacterBones, {0, 0, 0});
  c.rotations.push_back(rotation);
  assets::TranslationTrack translation;
  translation.frames = 1;
  c.translations.push_back(translation);
  return c;
}

// A poser over `character` with the static geometry the scene would hold (the rows and indices are `mesh`, which the draws' index ranges are in).
struct Made {
  std::unique_ptr<host::CinematicCharacterPoser> poser;
  render::SceneMesh mesh;
  std::shared_ptr<const render::SceneCharacterGeometry> geometry;
  std::string error;
  bool ok() const { return poser != nullptr; }
};
Made makePoser(assets::CinematicCharacter character, const assets::CinematicCharacterDraw& draw, render::SceneCharacter materials) {
  Made m;
  auto built = render::buildCharacterGeometry(character, draw);
  if (!built.ok()) {
    m.error = built.error;
    return m;
  }
  m.mesh = std::move(built.value.mesh);
  m.geometry = std::make_shared<const render::SceneCharacterGeometry>(std::move(built.value.geometry));
  materials.geometry = m.geometry;
  auto made = host::CinematicCharacterPoser::make(std::move(character), draw, materials);
  if (made.ok()) m.poser = std::move(made.value);
  else m.error = made.error;
  return m;
}

// The vertex the shader makes of the mesh's index `k` and the tick's table.
render::SceneVertex vertexAt(const render::CharacterTick& tick, const render::SceneMesh& mesh, std::uint32_t k) {
  const render::SceneVertex& row = mesh.vertices[mesh.indices[k]];
  std::size_t at = 0;
  for (const render::CharacterSlotRange& range : tick.written) {
    const std::uint32_t slot = render::characterSlotOf(row);
    if (slot >= range.first && slot < range.first + range.count) return render::expandCharacterRow(row, tick.table[at + slot - range.first]);
    at += range.count;
  }
  CHECK(false);   // the row names a slot the tick did not write
  return {};
}

void theDrawsAreInTheChipsOrder() {
  assets::CinematicCharacterDraw draw;
  draw.parts[0].width = draw.parts[0].height = 8;
  draw.parts[0].environment.present = true;
  draw.parts[0].environment.width = draw.parts[0].environment.height = 8.0f;
  render::SceneCharacter materials;
  materials.present = true;
  materials.parts[0] = {kOwn, kPrelude, kEnvironment};
  materials.shadow = kShadow;
  auto made = makePoser(syntheticCharacter(), draw, materials);
  CHECK(made.ok());
  if (!made.ok()) return;

  view::CinematicFrame frame;
  frame.camera.pose = core::identity();
  view::CinematicCharacterFacts& facts = frame.character;
  facts.present = true;
  facts.shadow = true;
  facts.placement = {0.0f, 0.0f, 0.0f};
  facts.light.basis = core::identity();
  facts.hidden.fill(1);
  facts.hidden[0] = 0;   // only part 0 is shown

  render::CharacterTick out;
  const core::Status posed = made.poser->pose(frame, out, host::CharacterSkinning::Cpu);
  CHECK(posed.ok());
  if (!posed.ok()) return;

  // shadow, batch 2 (own, prelude), batch 1 (own, prelude), environment
  const std::vector<render::MaterialId> want{kShadow, kOwn, kPrelude, kOwn, kPrelude, kEnvironment};
  std::vector<render::MaterialId> got;
  for (const render::CharacterDraw& d : out.draws) got.push_back(d.material);
  CHECK(got == want);
  if (got != want) return;
  const std::array<std::uint32_t, 6> counts{6, 3, 3, 3, 3, 6};   // the shadow and the environment pass cover both strips, a batch's pass one
  for (std::size_t i = 0; i < counts.size(); ++i) CHECK(out.draws[i].indexCount == counts[i]);
  // The same strips under a batch's two passes, and the last batch's strip (the second strip's vertices, three after the first's) before the first batch's.
  const std::vector<std::uint32_t>& indices = made.mesh.indices;
  CHECK(indices[out.draws[1].firstIndex] == indices[out.draws[2].firstIndex]);
  CHECK(indices[out.draws[3].firstIndex] == indices[out.draws[4].firstIndex]);
  CHECK(indices[out.draws[1].firstIndex] == indices[out.draws[3].firstIndex] + 3);
}

// The static rows and tables of the synthetic part (`buildCharacterGeometry`): a row for each record of each pass in strip order, the slot and flags in the normal, the ranges of the indices, and the slots in order.
void theStaticGeometryIsWhatTheStripsSay() {
  assets::CinematicCharacterDraw draw;
  draw.parts[0].width = draw.parts[0].height = 8;
  draw.parts[0].environment.present = true;
  draw.parts[0].environment.width = draw.parts[0].environment.height = 8.0f;
  draw.parts[0].environment.mode.colour = {0x80, 0x40, 0x20, 0x10};
  const auto built = render::buildCharacterGeometry(syntheticCharacter(), draw);
  CHECK(built.ok());
  if (!built.ok()) return;
  const render::SceneMesh& mesh = built.value.mesh;
  const render::SceneCharacterGeometry& g = built.value.geometry;
  CHECK(g.slotCount == 12 && g.parts[0].slotBase == 0 && g.parts[0].slotCount == 6 && g.parts[assets::kCharacterDrawParts].slotBase == 6);
  CHECK(mesh.vertices.size() == 18 && mesh.indices.size() == 18);   // own 6 rows, reflection 6, shadow 6; two triangles each
  CHECK(g.parts[0].ownFirstIndex == 0 && g.parts[0].ownIndexCount == 6 && g.parts[0].environmentFirstIndex == 6 && g.parts[0].environmentIndexCount == 6);
  CHECK(g.parts[assets::kCharacterDrawParts].ownFirstIndex == 12 && g.parts[assets::kCharacterDrawParts].ownIndexCount == 6 && g.parts[1].slotCount == 0 && g.parts[1].environmentIndexCount == 0);
  CHECK(g.gpuRefusal.empty());
  if (mesh.vertices.size() != 18) return;
  for (std::size_t i = 0; i < 6; ++i) {
    CHECK(render::characterSlotOf(mesh.vertices[i]) == i && render::characterFlagsOf(mesh.vertices[i]) == render::kCharacterRowColour);        // own pass: the lit colour is the table's
    CHECK(render::characterSlotOf(mesh.vertices[6 + i]) == i && render::characterFlagsOf(mesh.vertices[6 + i]) == render::kCharacterRowUv);   // reflection: the coordinates are
    CHECK(render::characterSlotOf(mesh.vertices[12 + i]) == 6 + i && render::characterFlagsOf(mesh.vertices[12 + i]) == 0);                    // shadow: the position only
  }
  CHECK(mesh.vertices[6].colour[0] == 1.0f && mesh.vertices[6].colour[1] == 0.5f && mesh.vertices[12].colour[3] == 0x50 / 128.0f);   // the constant colours are the bytes over 128
  CHECK(mesh.indices[0] == 0 && mesh.indices[1] == 1 && mesh.indices[2] == 2 && mesh.indices[3] == 3 && mesh.indices[6] == 6 && mesh.indices[12] == 12);
  // A reflection picture that is not a power of two keeps the GPU out (the CPU path is unaffected).
  draw.parts[0].environment.width = 12.0f;
  const auto odd = render::buildCharacterGeometry(syntheticCharacter(), draw);
  CHECK(odd.ok() && !odd.value.geometry.gpuRefusal.empty());
  // A skinned part whose skin groups leave vertices uncovered (weight zero, w zero: the CPU's divide by zero) keeps the GPU out too.
  assets::CinematicCharacter uncovered = syntheticCharacter();
  uncovered.parts[0].groups.push_back({{0, 1, 2, 3}, 0, 0, 0});
  uncovered.parts[0].groups.back().vertexCount = 4;   // four of the six vertices
  const auto trailing = render::buildCharacterGeometry(uncovered, draw);
  CHECK(trailing.ok() && trailing.value.geometry.gpuRefusal.find("uncovered") != std::string::npos);
  // A record whose position and normal differ cannot be read by one slot.
  assets::CinematicCharacter bad = syntheticCharacter();
  bad.parts[0].strips[0].records[1].normal = 4;
  CHECK(!render::buildCharacterGeometry(bad, draw).ok());
}

// The tick of the GPU's path says what each part needs, in the character's terms: the shadow's part first (the flattened matrices, no colour), then the shown part with its programs and its reflection's size, and the
// bones' matrices in their sets; no table.
void theGpuTickNamesWhatEachPartNeeds() {
  assets::CinematicCharacterDraw draw;
  draw.parts[0].width = draw.parts[0].height = 8;
  draw.parts[0].environment.present = true;
  draw.parts[0].environment.width = 64.0f;
  draw.parts[0].environment.height = 32.0f;
  render::SceneCharacter materials;
  materials.present = true;
  materials.parts[0] = {kOwn, kPrelude, kEnvironment};
  materials.shadow = kShadow;
  auto made = makePoser(syntheticCharacter(), draw, materials);
  CHECK(made.ok());
  if (!made.ok()) return;
  view::CinematicFrame frame;
  frame.camera.pose = core::identity();
  frame.character.present = true;
  frame.character.shadow = true;
  frame.character.light.basis = core::identity();
  frame.character.light.colours = core::identity();
  frame.character.hidden.fill(1);
  frame.character.hidden[0] = 0;
  render::CharacterTick out;
  CHECK(made.poser->pose(frame, out, host::CharacterSkinning::Gpu).ok());
  CHECK(out.table.empty() && out.written.empty() && out.skinParts.size() == 2);
  if (out.skinParts.size() != 2) return;
  const render::CharacterSkinPart &shadow = out.skinParts[0], &part = out.skinParts[1];
  CHECK(shadow.part == assets::kCharacterDrawParts && shadow.shadow && !shadow.colour && !shadow.environment && !shadow.morph);
  CHECK(part.part == 0 && !part.shadow && part.colour && part.environment && part.passWidth == 64.0f && part.passHeight == 32.0f && part.a.set < 0 && !part.morph);
  CHECK(out.matrices.skin.size() == render::kCharacterBones && out.matrices.light.size() == render::kCharacterBones && out.matrices.environment.size() == render::kCharacterBones && out.matrices.flattened.size() == render::kCharacterBones);
  CHECK(out.draws.size() == 6);   // the same draws as the CPU's path: the draws are the static ranges
}

// The tick's storage goes round: the frame takes the tick's vectors, the next frame gives the one before's back (`render::recycleCharacterTick`), and the poser refills them without freeing: the same data() pointers
// and no smaller capacities over the third tick (the first two make the stream the frame holds and the one before it).
void theTicksStorageGoesRound() {
  assets::CinematicCharacterDraw draw;
  draw.parts[0].width = draw.parts[0].height = 8;
  draw.parts[0].environment.present = true;
  draw.parts[0].environment.width = draw.parts[0].environment.height = 32.0f;
  render::SceneCharacter materials;
  materials.present = true;
  materials.parts[0] = {kOwn, kPrelude, kEnvironment};
  materials.shadow = kShadow;
  auto made = makePoser(syntheticCharacter(), draw, materials);
  CHECK(made.ok());
  if (!made.ok()) return;
  view::CinematicFrame frame;
  frame.camera.pose = core::identity();
  frame.character.present = true;
  frame.character.shadow = true;
  frame.character.light.basis = core::identity();
  frame.character.light.colours = core::identity();
  frame.character.hidden.fill(1);
  frame.character.hidden[0] = 0;
  const auto take = [](render::CharacterTick& tick, render::CommandStream& stream) {   // what `addCharacterDraws` does with the vectors
    stream.character.table = std::move(tick.table);
    stream.character.written = std::move(tick.written);
    stream.character.skinParts = std::move(tick.skinParts);
    stream.character.matrices = std::move(tick.matrices);
  };
  render::CharacterTick tick;
  render::CommandStream before, current;
  CHECK(made.poser->pose(frame, tick, host::CharacterSkinning::Gpu).ok());
  take(tick, before);
  CHECK(made.poser->pose(frame, tick, host::CharacterSkinning::Gpu).ok());
  take(tick, current);
  const render::CharacterMatrices& kept = before.character.matrices;
  const void* const skin = kept.skin.data();
  const void* const light = kept.light.data();
  const void* const environment = kept.environment.data();
  const void* const flattened = kept.flattened.data();
  const void* const parts = before.character.skinParts.data();
  const std::size_t skinCapacity = kept.skin.capacity(), flattenedCapacity = kept.flattened.capacity();
  CHECK(skin != nullptr && flattened != nullptr && parts != nullptr);
  render::recycleCharacterTick(tick, before);   // the frame of `current` is built: the one before it is free
  CHECK(made.poser->pose(frame, tick, host::CharacterSkinning::Gpu).ok());
  CHECK(tick.matrices.skin.data() == skin && tick.matrices.light.data() == light && tick.matrices.environment.data() == environment && tick.matrices.flattened.data() == flattened);
  CHECK(tick.skinParts.data() == parts && tick.matrices.skin.capacity() >= skinCapacity && tick.matrices.flattened.capacity() >= flattenedCapacity);
  CHECK(tick.matrices.skin.size() == render::kCharacterBones && tick.skinParts.size() == 2);
  (void)current;
}

void noShadowWhenTheFactsHaveNone() {
  assets::CinematicCharacterDraw draw;
  render::SceneCharacter materials;
  materials.present = true;
  materials.parts[0].own = kOwn;
  materials.shadow = kShadow;
  auto made = makePoser(syntheticCharacter(), draw, materials);
  CHECK(made.ok());
  if (!made.ok()) return;
  view::CinematicFrame frame;
  frame.camera.pose = core::identity();
  frame.character.present = true;
  frame.character.light.basis = core::identity();
  frame.character.hidden.fill(1);
  frame.character.hidden[0] = 0;
  render::CharacterTick out;
  CHECK(made.poser->pose(frame, out, host::CharacterSkinning::Cpu).ok());
  // no prelude, no environment, no shadow: the part is linked once, both batches behind one register list, the strips first to last
  CHECK(out.draws.size() == 1 && out.draws[0].material == kOwn && out.draws[0].indexCount == 6);
  if (out.draws.size() == 1) CHECK(made.mesh.indices[out.draws[0].firstIndex] + 3 == made.mesh.indices[out.draws[0].firstIndex + 3]);
}

// A shot with the extra passes off (the parts' `+0x86`: shots 2 and 19) sends neither the prelude nor the environment pass, and the own pass as a part with no prelude does.
void theExtraPassesOffLeaveTheOwnPass() {
  assets::CinematicCharacterDraw draw;
  draw.parts[0].width = draw.parts[0].height = 8;
  draw.parts[0].environment.present = true;
  draw.parts[0].environment.width = draw.parts[0].environment.height = 8.0f;
  render::SceneCharacter materials;
  materials.present = true;
  materials.parts[0] = {kOwn, kPrelude, kEnvironment};
  auto made = makePoser(syntheticCharacter(), draw, materials);
  CHECK(made.ok());
  if (!made.ok()) return;
  view::CinematicFrame frame;
  frame.camera.pose = core::identity();
  frame.character.present = true;
  frame.character.extraPassesOff = true;
  frame.character.light.basis = core::identity();
  frame.character.hidden.fill(1);
  frame.character.hidden[0] = 0;
  render::CharacterTick out;
  CHECK(made.poser->pose(frame, out, host::CharacterSkinning::Cpu).ok());
  CHECK(out.draws.size() == 1 && out.draws[0].material == kOwn && out.draws[0].indexCount == 6);
}

assets::VertexAnimationPart framesOf(std::uint16_t part, std::uint32_t frames, std::int16_t firstX) {
  assets::VertexAnimationPart entry;
  entry.part = part;
  entry.vertexCount = 6;
  entry.frames = frames;
  for (std::uint32_t f = 0; f < frames; ++f) {
    entry.positions.insert(entry.positions.end(), 6, {static_cast<std::int16_t>(firstX * static_cast<std::int16_t>(f + 1)), 0, 0});
    entry.normals.insert(entry.normals.end(), 6, {0, 0, 4096});
  }
  return entry;
}

// In a shot that morphs the face (a phase table) the parts its expression sets hold are morphed between them, and every other part with an entry in the shot's baked animation is drawn from that (the hair, D960):
// part 0 is in the two expression sets, part 1 only in the baked set, whose first key frame holds x = 100 where the part's rest vertices hold 1.
void aPartOutsideTheExpressionSetsKeepsItsBakedAnimation() {
  assets::CinematicCharacter character = syntheticCharacter();
  character.parts[1] = twoBatchPart();
  character.vertexAnimations.assign(assets::kVertexAnimationFirst - assets::kMorphTargetFirst + 1, assets::VertexAnimationSet{});
  character.vertexAnimations[0].parts.push_back(framesOf(0, 1, 10));   // section 4
  character.vertexAnimations[1].parts.push_back(framesOf(0, 1, 20));   // section 5
  assets::VertexAnimationSet& baked = character.vertexAnimations.back();   // section 0x1A: the shot's `keyAnimation` 0
  baked.scale = 1.0f;
  baked.firstCounter = 0;
  baked.lastCounter = 10;
  baked.parts.push_back(framesOf(1, 2, 100));
  baked.parts.back().keys = {0, 10};
  assets::CinematicCharacterDraw draw;
  render::SceneCharacter materials;
  materials.present = true;
  materials.parts[0].own = kOwn;
  materials.parts[1].own = kOwn;
  auto made = makePoser(std::move(character), draw, materials);
  CHECK(made.ok());
  if (!made.ok()) return;
  view::CinematicFrame frame;
  frame.camera.pose = core::identity();
  view::CinematicCharacterFacts& facts = frame.character;
  facts.present = true;
  facts.light.basis = core::identity();
  facts.hidden.fill(1);
  facts.hidden[0] = facts.hidden[1] = 0;
  facts.keyAnimation = 0;
  facts.hasPhases = true;
  facts.phases = {0, 5, -1, 0, 0, 0, 0, 0, 4, 5, 0, 0, 0, 0, 0, 0};   // from the shot's first tick to its fifth: section 4 towards section 5
  render::CharacterTick out;
  const core::Status posed = made.poser->pose(frame, out, host::CharacterSkinning::Cpu);
  CHECK(posed.ok());
  if (!posed.ok() || out.draws.size() != 2) {
    CHECK(out.draws.size() == 2);
    return;
  }
  const auto firstX = [&](std::size_t drawIndex) { return vertexAt(out, made.mesh, out.draws[drawIndex].firstIndex).position[0]; };
  CHECK(firstX(0) == 10.0f);    // part 0: the first expression set (the weight of the second is 0 on the first tick)
  CHECK(firstX(1) == 100.0f);   // part 1: the baked animation's first key frame, not the rest vertices
}

// One part's baked animation with a different position and normal in every frame (so that a frame's stale vertices or normals would show in the frame's colours and positions).
assets::VertexAnimationPart variedFrames(std::uint16_t part, std::uint32_t frames) {
  assets::VertexAnimationPart entry;
  entry.part = part;
  entry.vertexCount = 6;
  entry.frames = frames;
  for (std::uint32_t f = 0; f < frames; ++f) {
    for (std::int16_t v = 0; v < 6; ++v) {
      entry.positions.push_back({static_cast<std::int16_t>(10 * (f + 1) + v), static_cast<std::int16_t>(3 * f), static_cast<std::int16_t>(v)});
      entry.normals.push_back({static_cast<std::int16_t>(1000 * (f + 1)), static_cast<std::int16_t>(2000 - 700 * static_cast<int>(f)), static_cast<std::int16_t>(4096 - 900 * static_cast<int>(f) - 100 * v)});
    }
  }
  entry.keys = {0, 3, 6};
  return entry;
}

// A poser over three parts (0 and 2 with a reflection pass) whose part 1 plays a baked animation of three key frames; the same every time it is made.
Made makeReusePoser() {
  assets::CinematicCharacter character = syntheticCharacter();
  character.parts[1] = twoBatchPart();
  character.parts[2] = twoBatchPart();
  character.vertexAnimations.assign(assets::kVertexAnimationFirst - assets::kMorphTargetFirst + 1, assets::VertexAnimationSet{});
  assets::VertexAnimationSet& baked = character.vertexAnimations.back();
  baked.scale = 0.5f;
  baked.firstCounter = 0;
  baked.lastCounter = 6;
  baked.parts.push_back(variedFrames(1, 3));
  assets::CinematicCharacterDraw draw;
  render::SceneCharacter materials;
  materials.present = true;
  materials.shadow = kShadow;
  for (std::size_t p : {0u, 1u, 2u}) {
    draw.parts[p].width = draw.parts[p].height = 8;
    materials.parts[p] = {kOwn, kPrelude, kEnvironment};
  }
  for (std::size_t p : {0u, 2u}) {
    draw.parts[p].environment.present = true;
    draw.parts[p].environment.width = draw.parts[p].environment.height = 8.0f;
  }
  return makePoser(std::move(character), draw, materials);
}

view::CinematicFrame reuseFrame(const std::vector<std::size_t>& shown, bool shadow, std::uint32_t tick) {
  view::CinematicFrame frame;
  frame.camera.pose = core::identity();
  view::CinematicCharacterFacts& facts = frame.character;
  facts.present = true;
  facts.shadow = shadow;
  facts.frame = tick;
  facts.keyAnimation = 0;
  facts.light.basis = core::identity();
  facts.light.colours = {{{0.9f, 0.1f, 0.2f, 0.3f}, {0.2f, 0.8f, 0.1f, 0.4f}, {0.1f, 0.3f, 0.7f, 0.5f}, {0.05f, 0.04f, 0.03f, 0.9f}}};
  facts.hidden.fill(1);
  for (const std::size_t p : shown) facts.hidden[p] = 0;
  return frame;
}

bool sameFrame(const render::CharacterTick& a, const render::CharacterTick& b) {
  if (a.table.size() != b.table.size() || a.written.size() != b.written.size() || a.skinParts.size() != b.skinParts.size() || a.matrices.skin.size() != b.matrices.skin.size() || a.draws.size() != b.draws.size()) return false;
  if (!a.table.empty() && std::memcmp(a.table.data(), b.table.data(), a.table.size() * sizeof(render::CharacterVertexGpu)) != 0) return false;
  if (!a.written.empty() && std::memcmp(a.written.data(), b.written.data(), a.written.size() * sizeof(render::CharacterSlotRange)) != 0) return false;
  for (std::size_t i = 0; i < a.skinParts.size(); ++i) {
    const render::CharacterSkinPart &x = a.skinParts[i], &y = b.skinParts[i];
    if (x.part != y.part || !(x.a == y.a) || !(x.b == y.b) || x.morph != y.morph || x.weightA != y.weightA || x.weightB != y.weightB || x.positionScale != y.positionScale || x.shadow != y.shadow || x.colour != y.colour ||
        x.environment != y.environment || x.environmentFromSkin != y.environmentFromSkin || x.passWidth != y.passWidth || x.passHeight != y.passHeight) {
      return false;
    }
  }
  if (!a.matrices.skin.empty() && std::memcmp(a.matrices.skin.data(), b.matrices.skin.data(), a.matrices.skin.size() * sizeof(core::Mat4)) != 0) return false;
  for (std::size_t i = 0; i < a.draws.size(); ++i) {
    if (a.draws[i].material != b.draws[i].material || a.draws[i].firstIndex != b.draws[i].firstIndex || a.draws[i].indexCount != b.draws[i].indexCount) return false;
  }
  return true;
}

// One poser and one frame reused tick after tick: a tick with many parts, then fewer and no shadow, then many again (the key animation's frame changes from one tick to the next and returns), each equal byte for byte to
// what a fresh poser makes into a fresh frame for the same tick (the vertices are written over the last tick's and cut to the count; the converted normals are kept per (entry, frame)).
void aReusedPoserAndFrameMakeWhatAFreshOneDoes() {
  const Made reused = makeReusePoser();
  CHECK(reused.ok());
  if (!reused.ok()) return;
  render::CharacterTick out;
  struct Tick {
    std::vector<std::size_t> shown;
    bool shadow;
    std::uint32_t frame;
  };
  const Tick ticks[] = {{{0, 1, 2}, true, 0}, {{1}, false, 4}, {{0, 1, 2}, true, 1}, {{2, 0}, true, 5}, {{}, true, 2}, {{0, 1, 2}, false, 0}};
  std::size_t at = 0;
  for (const Tick& t : ticks) {
    const view::CinematicFrame frame = reuseFrame(t.shown, t.shadow, t.frame);
    CHECK(reused.poser->pose(frame, out, host::CharacterSkinning::Cpu).ok());
    const Made fresh = makeReusePoser();
    render::CharacterTick want;
    CHECK(fresh.ok() && fresh.poser->pose(frame, want, host::CharacterSkinning::Cpu).ok());
    const bool same = sameFrame(out, want);
    if (!same) std::fprintf(stderr, "host_cinematic_character_order: reused poser differs from a fresh one at tick %zu\n", at);
    CHECK(same);
    ++at;
  }
  // A frame with no character empties it, and the next tick with one is a fresh frame's again.
  view::CinematicFrame none = reuseFrame({0u}, false, 0);
  none.character.present = false;
  CHECK(reused.poser->pose(none, out, host::CharacterSkinning::Cpu).ok() && out.table.empty() && out.written.empty() && out.draws.empty());
  const view::CinematicFrame again = reuseFrame({0u, 1u, 2u}, true, 3);
  CHECK(reused.poser->pose(again, out, host::CharacterSkinning::Cpu).ok());
  render::CharacterTick want;
  CHECK(makeReusePoser().poser->pose(again, want, host::CharacterSkinning::Cpu).ok() && sameFrame(out, want));
}

}  // namespace

int main() {
  aReusedPoserAndFrameMakeWhatAFreshOneDoes();
  theStaticGeometryIsWhatTheStripsSay();
  theDrawsAreInTheChipsOrder();
  theGpuTickNamesWhatEachPartNeeds();
  theTicksStorageGoesRound();
  noShadowWhenTheFactsHaveNone();
  theExtraPassesOffLeaveTheOwnPass();
  aPartOutsideTheExpressionSetsKeepsItsBakedAnimation();
  if (g_failures == 0) std::printf("host_cinematic_character_order: all checks passed\n");
  return g_failures == 0 ? 0 : 1;
}
