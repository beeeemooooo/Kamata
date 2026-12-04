// The material signals (RT plan M0, src/render/frontend/material_signals.h): the precedence of the rules on made-up evidence, and the walk of a small made-up scene. Disc-free, no device.
#include <cstdio>

#include "check.h"
#include "render/frontend/material_signals.h"

using namespace kamata;
using namespace kamata::render;

int g_failures = 0;

namespace {

TextureEvidence evidence(std::uint32_t uses, std::initializer_list<std::pair<SignalRule, std::uint32_t>> hits) {
  TextureEvidence e;
  e.uses = uses;
  for (const auto& [rule, count] : hits) e.hits[static_cast<std::size_t>(rule)] = count;
  return e;
}

void testPrecedence() {
  CHECK(!resolveSignal(evidence(3, {})).settled());   // nothing fired: left for the labels
  const MaterialSignal sky = resolveSignal(evidence(2, {{SignalRule::SkyMesh, 2}}));
  CHECK(sky.classId == MaterialClass::Sky && sky.rule == SignalRule::SkyMesh && sky.confidence == ruleConfidence(SignalRule::SkyMesh));
  // Every draw reached: the rule's own confidence. A draw elsewhere cuts it.
  const MaterialSignal partial = resolveSignal(evidence(4, {{SignalRule::BillboardTree, 3}}));
  CHECK(partial.classId == MaterialClass::Foliage && partial.confidence == ruleConfidence(SignalRule::BillboardTree) * kPartialCoverage);
  // Within a class, the first rule by precedence names it: a redraw's picture and a car's glass are both glass.
  const MaterialSignal glass = resolveSignal(evidence(2, {{SignalRule::CarGlass, 1}, {SignalRule::GlassRedraw, 1}}));
  CHECK(glass.classId == MaterialClass::Glass && glass.rule == SignalRule::GlassRedraw && glass.confidence == ruleConfidence(SignalRule::GlassRedraw));
  // Two exclusive contexts of different classes: the key is used both ways.
  const MaterialSignal both = resolveSignal(evidence(2, {{SignalRule::BillboardTree, 1}, {SignalRule::GlareSprite, 1}}));
  CHECK(both.classId == MaterialClass::Mixed && both.rule == SignalRule::Conflict && both.confidence == kConflictConfidence);
  // An exclusive rule beats a hint, whatever the hint's class.
  const MaterialSignal over = resolveSignal(evidence(2, {{SignalRule::EnvMapped, 1}, {SignalRule::GlareSprite, 2}}));
  CHECK(over.classId == MaterialClass::Emissive && over.rule == SignalRule::GlareSprite);
  // Hints: the environment pass has no "elsewhere" (a second pass over the same surface), the others are cut.
  const MaterialSignal env = resolveSignal(evidence(5, {{SignalRule::EnvMapped, 5}}));
  CHECK(env.classId == MaterialClass::MetalPainted && env.confidence == ruleConfidence(SignalRule::EnvMapped));
  const MaterialSignal cut = resolveSignal(evidence(5, {{SignalRule::CutoutAlpha, 2}}));
  CHECK(cut.classId == MaterialClass::Mixed && cut.rule == SignalRule::CutoutAlpha && cut.confidence == ruleConfidence(SignalRule::CutoutAlpha) * kPartialCoverage);
  const MaterialSignal hints = resolveSignal(evidence(2, {{SignalRule::AdditiveBlend, 1}, {SignalRule::CutoutAlpha, 1}}));
  CHECK(hints.rule == SignalRule::Conflict && hints.classId == MaterialClass::Mixed);
  // A hint alone (a rule with no hits beside it is no rule): the facade rule names `mixed` at its own confidence.
  const MaterialSignal same = resolveSignal(evidence(2, {{SignalRule::GlassRedrawnBase, 2}, {SignalRule::EnvMapped, 0}}));
  CHECK(same.rule == SignalRule::GlassRedrawnBase && same.classId == MaterialClass::Mixed && same.confidence == ruleConfidence(SignalRule::GlassRedrawnBase));   // a facade: panes in a wall
  CHECK(className(MaterialClass::MetalPainted) == "metal_painted" && ruleName(SignalRule::GlassRedrawnBase) == "glass_redrawn_base" && ruleName(SignalRule::Conflict) == "conflict");
}

SceneTexture texture(std::initializer_list<std::uint32_t> texels) {
  SceneTexture t;
  t.levels.push_back({static_cast<std::uint32_t>(texels.size()), 1, texels});
  return t;
}

// The facade rule reads `write.alpha`, which only `convertRedrawnCourseMaterial` sets on a course material (the other bit defaults to true in a bare `PassState`): pinned against the real converters.
void testConverters() {
  const assets::geometry::Material lifted{};
  const MaterialContext context{};
  const auto plain = convertCourseMaterial(lifted, context);
  const auto redrawn = convertRedrawnCourseMaterial(lifted, context);
  CHECK(plain.ok() && !plain.value.state.output.write.alpha);
  CHECK(redrawn.ok() && redrawn.value.state.output.write.alpha);
  CHECK(!convertGlassMaterial(lifted, context).state.output.write.alpha);
}

void testAlphaProfile() {
  CHECK(alphaProfileOf(texture({0xFF000000u, 0xFF112233u})) == AlphaProfile::Opaque);
  CHECK(alphaProfileOf(texture({0xFF000000u, 0x00112233u})) == AlphaProfile::CutOut);
  CHECK(alphaProfileOf(texture({0xFF000000u, 0x00112233u, 0x80445566u})) == AlphaProfile::Blended);   // one texel between clear and opaque: a blend, not a cut-out
  CHECK(alphaProfileOf(SceneTexture{}) == AlphaProfile::Unknown);
}

// A scene of twelve textures and the materials that name them (a material per texture, `material i` names texture i except where said).
// A course surface as `convertCourseMaterial` makes it: it leaves the picture's alpha alone (only the batches a window redraw covers write it).
Material worldSurface() {
  Material m;
  m.state.output.write.alpha = false;
  return m;
}

struct Rig {
  Scene scene;
  MaterialId add(TextureId t, Material m = worldSurface()) {
    m.texture = t;
    scene.materials.push_back(m);
    return MaterialId{static_cast<std::uint32_t>(scene.materials.size() - 1)};
  }
  static MeshItem item(MaterialId m, std::uint32_t first = 0, std::uint32_t count = 3) {
    MeshItem i;
    i.firstIndex = first;
    i.indexCount = count;
    i.material = m;
    return i;
  }
};

constexpr std::uint32_t kOpaque = 0xFF808080u, kClear = 0x00000000u;

void testScene() {
  Rig rig;
  for (int i = 0; i < 12; ++i) rig.scene.textures.push_back(texture({kOpaque, i == 4 ? kClear : kOpaque}));   // texture 4 is a cut-out
  Material additive = worldSurface();
  additive.state.output.blend = {true, BlendTerm::Source, BlendTerm::Zero, BlendFactor::SourceAlpha, BlendTerm::Destination, 0};
  additive.state.output.alphaTest.enabled = true;
  Material billboard = worldSurface();
  billboard.billboard = true;
  Material redrawn = worldSurface();
  redrawn.state.output.write.alpha = true;
  Material cutout = worldSurface();
  cutout.state.output.alphaTest.enabled = true;
  Material front = worldSurface();
  front.frontOnly = true;

  const MaterialId sky = rig.add(TextureId{0}), tree = rig.add(TextureId{1}, billboard), pane = rig.add(TextureId{2}), window = rig.add(TextureId{3}, redrawn), fence = rig.add(TextureId{4}, cutout), lit = rig.add(TextureId{5}, additive);
  const MaterialId plain = rig.add(TextureId{6}), glare = rig.add(TextureId{7}), strip = rig.add(TextureId{8}), paint = rig.add(TextureId{9}), paintEnv = rig.add(kNoTexture, front), rear = rig.add(TextureId{10});
  const MaterialId treeAndWall = rig.add(TextureId{1});   // texture 1 is also drawn as a plain wall

  MeshDraws course;
  course.items = {Rig::item(tree), Rig::item(treeAndWall), Rig::item(window), Rig::item(pane), Rig::item(fence), Rig::item(lit), Rig::item(plain)};
  course.items[3].glass = true;   // the pane's picture is the glass redraw's
  rig.scene.courseBlocks.push_back({course, MeshDraws{}});
  MeshDraws skyDraws;
  skyDraws.items = {Rig::item(sky)};
  rig.scene.sky.push_back(skyDraws);
  SceneBlockLamps lamps;
  SceneGlare g;
  g.material = glare;
  lamps.glares.push_back(g);
  SceneBlinkStrips s;
  s.material = strip;
  lamps.strips.push_back(s);
  rig.scene.courseLamps.push_back(lamps);

  // A car part whose base draw has two ranges (paint, then a rear lamp) and whose environment draw covers only the paint's triangles.
  SceneCarPart part;
  part.draws.items = {Rig::item(paint, 0, 30), Rig::item(rear, 30, 30)};
  part.environment.items = {Rig::item(paintEnv, 6, 12)};
  SceneCar car;
  car.levels[0].push_back(part);
  rig.scene.cars.push_back(car);

  // A prop whose material is a billboard that writes the alpha: the course's rules (tree, redrawn facade) do not apply to a model.
  Material propMaterial = worldSurface();
  propMaterial.billboard = true;
  propMaterial.state.output.write.alpha = true;
  MeshDraws propPart;
  propPart.items = {Rig::item(rig.add(TextureId{11}, propMaterial))};
  rig.scene.props.parts.push_back(propPart);

  const std::vector<MaterialSignal> signals = classifyScene(rig.scene);
  CHECK(signals.size() == 12);
  CHECK(signals[0].rule == SignalRule::SkyMesh && signals[0].classId == MaterialClass::Sky);
  CHECK(signals[1].rule == SignalRule::BillboardTree && signals[1].confidence == ruleConfidence(SignalRule::BillboardTree) * kPartialCoverage);   // also drawn as a wall: cut
  CHECK(signals[2].rule == SignalRule::GlassRedraw && signals[2].classId == MaterialClass::Glass);
  CHECK(signals[3].rule == SignalRule::GlassRedrawnBase && signals[3].classId == MaterialClass::Mixed);
  CHECK(signals[4].rule == SignalRule::CutoutAlpha && signals[4].classId == MaterialClass::Mixed);
  CHECK(signals[5].rule == SignalRule::AdditiveBlend && signals[5].classId == MaterialClass::Emissive);
  CHECK(!signals[6].settled());
  CHECK(signals[7].rule == SignalRule::GlareSprite && signals[7].confidence == ruleConfidence(SignalRule::GlareSprite));
  CHECK(signals[8].rule == SignalRule::BlinkStrip);
  CHECK(signals[9].rule == SignalRule::EnvMapped && signals[9].classId == MaterialClass::MetalPainted);   // the environment draw overlaps its range
  CHECK(!signals[10].settled());   // the range it does not overlap
  CHECK(!signals[11].settled());
}

}  // namespace

int main() {
  testPrecedence();
  testConverters();
  testAlphaProfile();
  testScene();
  if (g_failures != 0) {
    std::printf("%d check(s) failed\n", g_failures);
    return 1;
  }
  std::printf("material_signals: ok\n");
  return 0;
}
