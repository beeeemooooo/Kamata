// The cinematic character's animation and skinning (src/ui/cinematic/character_rig.h, character_skin.h) over made-up data: the angle, the bones' matrices (the hierarchy, the rest position, the placement), the clocks of the
// vertex animations and of the morph phases, and the three skinning programs for a rigid, a skinned and a morphing part. The real data's equality with the oracle is `cinematic_character_lockstep`.
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <vector>

#include "check.h"
#include "ui/cinematic/character_rig.h"
#include "ui/cinematic/character_shadow.h"
#include "ui/cinematic/character_shot.h"
#include "ui/cinematic/character_skin.h"

int g_failures = 0;

using namespace kamata;

namespace {

bool near(float a, float b, float tolerance = 1e-5f) { return std::fabs(a - b) <= tolerance; }

core::Mat4 translation(float x, float y, float z) {
  core::Mat4 m = core::identity();
  m.row[3] = {x, y, z, 1.0f};
  return m;
}

void testAngle() {
  CHECK(ui::characterAngle(0) == 0.0f);
  CHECK(near(ui::characterAngle(0x4000), 1.5707964f));
  CHECK(near(ui::characterAngle(static_cast<std::int16_t>(0xC000)), -1.5707964f));
  CHECK(near(ui::characterAngle(static_cast<std::int16_t>(0x8000)), 3.1415927f));         // exactly pi is not above pi
  CHECK(near(ui::characterAngle(static_cast<std::int16_t>(0x8001)), -3.1414968f, 1e-6f));   // the first value above pi comes round to the negative side
}

void testBones() {
  ui::CharacterSkeleton skeleton;
  skeleton.parent = {-1, 0};
  skeleton.offsetFromTrack = {1, 0};
  skeleton.restOffset = {{0, 0, 0, 0}, {0, 2, 0, 0}};
  skeleton.restPosition = {{0, 0, 0, 0}, {0, 2, 0, 0}};
  const std::array<std::array<std::int16_t, 3>, 2> angles = {{{0, 0, 0}, {0, 0, 0}}};
  const std::array<std::array<float, 4>, 1> offsets = {{{5.0f, 0.0f, 0.0f, 1.0f}}};
  const ui::CharacterFrame frame{angles, offsets};
  const auto placed = ui::evaluateBones(skeleton, frame, ui::characterPlacement({0.0f, 0.0f, 10.0f, 0.0f}));
  CHECK(placed.size() == 2);
  if (placed.size() == 2) {
    // The root's offset comes from the track: (5, 0, 0) in the world (its rest position is the origin) and 10 further in z; the child hangs 2 above it and its skin matrix cancels its own rest position.
    CHECK(near(placed[0].row[3].x, 5.0f) && near(placed[0].row[3].z, 10.0f));
    CHECK(near(placed[1].row[3].x, 5.0f) && near(placed[1].row[3].y, 0.0f, 1e-4f) && near(placed[1].row[3].z, 10.0f));
    CHECK(near(placed[1].row[0].x, 1.0f) && near(placed[1].row[1].y, 1.0f));
  }
  const std::array<std::array<float, 4>, 2> tooMany = {{{0, 0, 0, 0}, {0, 0, 0, 0}}};
  CHECK(ui::evaluateBones(skeleton, {angles, tooMany}, core::identity()).empty());   // one flagged bone, two offsets
  // A quarter turn about z of the root swings the child's offset: (0, 2, 0) becomes (-2, 0, 0) (rows: v * M).
  const std::array<std::array<std::int16_t, 3>, 2> turned = {{{0, 0, 0x4000}, {0, 0, 0}}};
  const auto swung = ui::evaluateBones(skeleton, {turned, offsets}, core::identity());
  CHECK(swung.size() == 2 && near(swung[1].row[3].x, 5.0f, 1e-3f) && near(swung[1].row[3].y, 0.0f, 1e-3f));
}

void testClocks() {
  const std::array<std::uint16_t, 3> keys = {1, 5, 9};
  ui::KeyClock clock = ui::startKeyClock(1);
  std::array<float, 8> weights{};
  std::array<std::uint32_t, 8> frames{};
  for (std::size_t i = 0; i < weights.size(); ++i) {
    const ui::KeyStep s = ui::stepKeyClock(clock, keys, 9, 1);
    weights[i] = s.weightA;
    frames[i] = s.frameA;
  }
  CHECK(weights[0] == 1.0f && weights[1] == 0.75f && weights[3] == 0.25f && weights[4] == 1.0f && weights[7] == 0.25f);
  CHECK(frames[3] == 0 && frames[4] == 1 && frames[7] == 1);
  const ui::KeyStep wrapped = ui::stepKeyClock(clock, keys, 9, 1);   // the counter reached the last counter: the clock starts again
  CHECK(wrapped.frameA == 0 && wrapped.weightA == 1.0f);

  const std::array<std::int32_t, 16> table = {0, 75, 180, -1, 0, 0, 0, 0, 16, 16, 23, 23, 0, 0, 0, 0};
  ui::PhaseClock phase = ui::startPhaseClock();
  CHECK(ui::stepPhaseClock(phase, table, 0) && phase.setA == 16 && phase.setB == 16 && phase.weightB == 0.0f && phase.state == 2);
  CHECK(ui::stepPhaseClock(phase, table, 74) && phase.weightB == 74.0f / 75.0f);
  CHECK(ui::stepPhaseClock(phase, table, 75) && phase.setA == 16 && phase.setB == 23 && phase.weightB == 0.0f);
  CHECK(ui::stepPhaseClock(phase, table, 100) && phase.weightB == 25.0f / 105.0f);
  CHECK(ui::stepPhaseClock(phase, table, 180) && phase.setA == 23 && phase.setB == 23 && phase.state == 1);
  const float held = phase.weightB;
  CHECK(ui::stepPhaseClock(phase, table, 200) && phase.weightB == held);   // finished: nothing changes
}

void testSkin() {
  const core::Mat4 identity = core::identity();
  const std::array<std::array<std::int16_t, 3>, 1> positions = {{{100, 200, -300}}};
  const std::array<std::array<float, 3>, 1> normals = {{{1.0f, 0.0f, 0.0f}}};
  ui::PartVertices rigid;
  rigid.positions = positions;
  rigid.normals = normals;
  rigid.positionScale = 0.01f;
  rigid.rigidBone = 1;
  const std::array<core::Mat4, 2> bones = {identity, translation(0.0f, 0.0f, 4.0f)};
  std::vector<core::Vec4> blended;
  ui::skinPositions(rigid, bones, blended);
  CHECK(blended.size() == 1 && near(blended[0].x, 1.0f) && near(blended[0].y, 2.0f) && near(blended[0].z, 1.0f) && blended[0].w == 1.0f);   // -3 + 4 through bone 1
  const auto screen = ui::screenPosition(blended[0]);
  CHECK(screen[0] == 16 && screen[1] == 32 && screen[3] == 16);

  // A skinned vertex on bones 0 and 1 with the weights 128 and 127 (sum 255): the position is the weighted sum divided by the sum.
  ui::PartVertices skinned = rigid;
  const std::array<ui::SkinGroup, 1> groups = {{{{0, 1, 0xFFFF, 0xFFFF}, 1}}};
  const std::array<std::array<std::uint8_t, 4>, 1> weights = {{{128, 127, 0, 0}}};
  skinned.groups = groups;
  skinned.weights = weights;
  const std::array<core::Mat4, 2> apart = {identity, translation(2.0f, 0.0f, 0.0f)};
  std::vector<core::Vec4> skinnedOut;
  ui::skinPositions(skinned, apart, skinnedOut);
  const core::Vec4 mixed = ui::normalizeByW(skinnedOut[0]);
  CHECK(near(mixed.x, 1.0f + 2.0f * 127.0f / 255.0f) && near(mixed.y, 2.0f) && near(mixed.w, 1.0f));

  // The colour: the normal (1, 0, 0) lights the first row; the alpha is held at 255.
  core::Mat4 lightRows = {};
  lightRows.row[0] = {0.5f, 0.25f, 0.0f, 0.0f};
  lightRows.row[3] = {0.0f, 0.0f, 1.0f, 0.0f};
  std::vector<std::array<std::int32_t, 4>> colours;
  ui::skinColours(rigid, bones, lightRows, colours);
  const auto colour = colours[0];
  CHECK(colour[0] == 127 && colour[1] == 63 && colour[2] == 255 && colour[3] == 255);
  // The environment coordinate: the turned normal plus one, times half the texture.
  std::vector<std::array<float, 2>> uvs;
  ui::skinEnvironment(rigid, bones, 32.0f, 16.0f, uvs);
  const auto uv = uvs[0];
  CHECK(uv[0] == 64.0f && uv[1] == 16.0f && ui::environmentFixed(uv)[0] == 1024);

  // A morphing part: frames A and B with the weights 0.25 and 0.75.
  const std::array<std::array<std::int16_t, 3>, 1> frameB = {{{200, 0, 0}}};
  const std::array<std::array<float, 3>, 1> normalsB = {{{0.0f, 1.0f, 0.0f}}};
  ui::PartVertices morph = rigid;
  morph.rigidBone = 0;
  morph.morphPositions = frameB;
  morph.morphNormals = normalsB;
  morph.weightA = 0.25f;
  morph.weightB = 0.75f;
  ui::skinPositions(morph, bones, blended);
  const auto moved = blended[0];
  CHECK(near(moved.x, (100.0f * 0.25f + 200.0f * 0.75f) * 0.01f) && near(moved.y, 0.5f));

  // D894: a tick allocates nothing in skinning. The three functions build no table of their own; into buffers that have held the part once they reuse the storage (the same block, the same capacity) and give the same values.
  const core::Vec4* positionsData = skinnedOut.data();
  const std::size_t positionsCapacity = skinnedOut.capacity();
  ui::skinPositions(skinned, apart, skinnedOut);
  CHECK(skinnedOut.data() == positionsData && skinnedOut.capacity() == positionsCapacity && near(ui::normalizeByW(skinnedOut[0]).x, mixed.x));
  const auto* coloursData = colours.data();
  const auto* uvsData = uvs.data();
  ui::skinColours(skinned, bones, lightRows, colours);
  ui::skinEnvironment(skinned, bones, 32.0f, 16.0f, uvs);
  CHECK(colours.data() == coloursData && uvs.data() == uvsData && colours.capacity() >= 1 && uvs.capacity() >= 1);
}

void testShotFacts() {
  ui::CharacterShotPlan plan;
  plan.character = true;
  plan.animation = 5;
  plan.keyAnimation = 2;
  plan.hideLaterAt = 3;
  plan.hide.fill(1);
  plan.hideLater.fill(0);
  plan.hideLater[7] = 1;
  plan.placement = {16.0f, -32.0f, 48.0f};
  plan.cars = {-1, 4};
  // The mask the game switches to when the counter equals 3 shows from the next tick's draw.
  CHECK(ui::characterFacts(plan, 3).hidden[0] == 1);
  const view::CinematicCharacterFacts later = ui::characterFacts(plan, 4);
  CHECK(later.hidden[0] == 0 && later.hidden[7] == 1 && later.present && later.animation == 5 && later.frame == 4 && later.keyAnimation == 2);
  CHECK(later.placement[1] == -32.0f && later.carAnimation[1] == 4 && !later.hasPhases);
  // A shot of cars only has no character.
  ui::CharacterShotPlan cars;
  cars.cars = {2, -1};
  const view::CinematicCharacterFacts carFacts = ui::characterFacts(cars, 10);
  CHECK(!carFacts.present && carFacts.carAnimation[0] == 2);

  // The light: three directions along the axes (the table's x is negated, then all three are, and the vector is normalised), the colours halved.
  std::array<float, ui::kCharacterLightWords> table{};
  table[0] = 1.0f;
  table[4] = 1.0f;
  table[8] = 1.0f;
  for (std::size_t i = 9; i < table.size(); ++i) table[i] = 2.0f;
  const view::CinematicLight light = ui::characterLight(table);
  CHECK(light.basis.row[0].x == 1.0f && light.basis.row[1].y == -1.0f && light.basis.row[2].z == -1.0f && light.basis.row[3].w == 0.0f);
  CHECK(light.colours.row[0].x == 1.0f && light.colours.row[3].z == 1.0f && light.colours.row[3].w == 0.0f);
}


void testShadow() {
  // The flattening moves a point along the light onto the plane `(0, planeScale, 0) . p = 1`: the result lies on the plane, and the displacement is along the light.
  const float planeScale = 0.5f;
  const core::Vec4 light{0.2f, 1.0f, 0.3f, 0.0f};
  const core::Mat4 m = ui::shadowFlattening(planeScale, light);
  const core::Vec4 p{1.0f, 5.0f, 3.0f, 1.0f};
  const auto row = [&](float a, float b, float c, float d) { return a * p.x + b * p.y + c * p.z + d * p.w; };
  const float w = row(m.row[0].w, m.row[1].w, m.row[2].w, m.row[3].w);
  const core::Vec4 q{row(m.row[0].x, m.row[1].x, m.row[2].x, m.row[3].x) / w, row(m.row[0].y, m.row[1].y, m.row[2].y, m.row[3].y) / w, row(m.row[0].z, m.row[1].z, m.row[2].z, m.row[3].z) / w, 1.0f};
  CHECK(near(planeScale * q.y, 1.0f, 1e-4f));
  const float t = (q.y - p.y) / light.y;
  CHECK(near(q.x - p.x, t * light.x, 1e-4f) && near(q.z - p.z, t * light.z, 1e-4f));
  // One matrix a bone, the skin first: with identity view and clip the matrices are the skins flattened.
  const std::array<core::Mat4, 2> skins = {core::identity(), translation(1.0f, 2.0f, 3.0f)};
  const auto matrices = ui::shadowPositionMatrices(skins, 2.0f, light, core::identity(), core::identity());
  CHECK(matrices.size() == 2 && near(matrices[0].row[1].y, ui::shadowFlattening(0.5f, light).row[1].y));
}

}  // namespace

int main() {
  testAngle();
  testBones();
  testClocks();
  testSkin();
  testShotFacts();
  testShadow();
  if (g_failures == 0) std::printf("ui_cinematic_character_unit: all checks passed\n");
  return g_failures == 0 ? 0 : 1;
}
