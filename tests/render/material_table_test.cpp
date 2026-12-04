// The runtime material table (RT plan M3, src/render/frontend/material_table.h): the precedence of signals and labels on made-up inputs, the fallback and the unclassified list on a made-up scene, the compiled-in labels
// against the TSV files they are made from, and Kamata's values (src/render/raytrace/material_values.h). Disc-free, no device.
#include <cstdio>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <string>

#include "check.h"
#include "render/frontend/material_table.h"
#include "render/raytrace/material_values.h"
#include "render/raytrace/rt_material_palette.h"

using namespace kamata;
using namespace kamata::render;

int g_failures = 0;

namespace {

MaterialSignal signalOf(SignalRule rule, float confidence) { return {ruleClass(rule), rule, confidence}; }
MaterialSignal conflict() { return {MaterialClass::Mixed, SignalRule::Conflict, kConflictConfidence}; }
LabelHit label(MaterialClass c, std::uint8_t percent) { return {c, percent}; }

void testPrecedence() {
  // 1. Tier A beats a label, whatever the label says.
  const TextureClass sky = mergeClass(signalOf(SignalRule::SkyMesh, 0.95f), label(MaterialClass::Concrete, 100));
  CHECK(sky.classId == MaterialClass::Sky && sky.source == ClassSource::Signal && sky.rule == SignalRule::SkyMesh);
  CHECK(mergeClass(signalOf(SignalRule::BlinkStrip, 0.9f), label(MaterialClass::Signage, 90)).classId == MaterialClass::Emissive);
  // 2. A single-class label of 60 % or more beats a tier-B signal (the label's confidence is the result's); a weaker one and a `Mixed` one never do.
  const TextureClass over = mergeClass(signalOf(SignalRule::AdditiveBlend, 0.5f), label(MaterialClass::Grass, 60));
  CHECK(over.classId == MaterialClass::Grass && over.source == ClassSource::Label && over.confidence == 0.6f);
  CHECK(mergeClass(signalOf(SignalRule::AdditiveBlend, 0.5f), label(MaterialClass::Grass, 59)).classId == MaterialClass::Emissive);
  const TextureClass paint = mergeClass(signalOf(SignalRule::EnvMapped, 0.7f), label(MaterialClass::Mixed, 90));
  CHECK(paint.classId == MaterialClass::MetalPainted && paint.source == ClassSource::Signal);   // a car's paint stays paint under an atlas label
  CHECK(mergeClass(signalOf(SignalRule::EnvMapped, 0.7f), label(MaterialClass::MetalBare, 70)).classId == MaterialClass::MetalBare);
  // A tier-B `Mixed` (a facade) stays `Mixed` unless the label names a single class at 60 % or more.
  const MaterialSignal facade = signalOf(SignalRule::GlassRedrawnBase, 0.6f);
  CHECK(mergeClass(facade, label(MaterialClass::Glass, 59)).source == ClassSource::Signal);
  CHECK(mergeClass(facade, label(MaterialClass::Glass, 60)).classId == MaterialClass::Glass);
  CHECK(mergeClass(facade, label(MaterialClass::Mixed, 90)).source == ClassSource::Signal);   // a `mixed` label never replaces the facade signal
  CHECK(mergeClass(facade, std::nullopt).classId == MaterialClass::Mixed && mergeClass(facade, std::nullopt).source == ClassSource::Signal);
  CHECK(mergeClass(conflict(), label(MaterialClass::Concrete, 70)).classId == MaterialClass::Concrete);   // a conflict is two hints: tier B
  CHECK(mergeClass(conflict(), label(MaterialClass::Concrete, 50)).rule == SignalRule::Conflict);
  // 2b. A drivable key is asphalt at tier A: it beats a label and a tier-B signal, keeps an exclusive signal, and keeps a road-paint label of 80 % or more.
  const TextureClass road = mergeClass({}, label(MaterialClass::Mixed, 90), true);
  CHECK(road.classId == MaterialClass::Asphalt && road.source == ClassSource::Signal && road.rule == SignalRule::DrivableSurface && road.confidence == ruleConfidence(SignalRule::DrivableSurface));
  CHECK(mergeClass({}, std::nullopt, true).classId == MaterialClass::Asphalt);
  CHECK(mergeClass(facade, label(MaterialClass::Concrete, 90), true).classId == MaterialClass::Asphalt);
  CHECK(mergeClass(signalOf(SignalRule::SkyMesh, 0.95f), std::nullopt, true).classId == MaterialClass::Sky);
  CHECK(mergeClass({}, label(MaterialClass::RoadPaint, 80), true).classId == MaterialClass::RoadPaint);
  CHECK(mergeClass({}, label(MaterialClass::RoadPaint, 79), true).classId == MaterialClass::Asphalt);   // (a markings atlas at 0.65 is the road itself)
  CHECK(mergeClass({}, label(MaterialClass::RoadPaint, 65), false).classId == MaterialClass::RoadPaint);   // not drivable: the label as before
  CHECK(isExclusiveRule(SignalRule::DrivableSurface) && ruleName(SignalRule::DrivableSurface) == "drivable_surface" && ruleClass(SignalRule::DrivableSurface) == MaterialClass::Asphalt);
  // 3. No signal: the label; neither: the fallback.
  const TextureClass labelled = mergeClass({}, label(MaterialClass::Asphalt, 45));
  CHECK(labelled.classId == MaterialClass::Asphalt && labelled.source == ClassSource::Label && labelled.confidence == 0.45f);
  const TextureClass none = mergeClass({}, std::nullopt);
  CHECK(none.source == ClassSource::Fallback && none.classId == MaterialClass::Mixed && none.confidence == 0.0f);
  // The tiers are the enum's order.
  CHECK(isExclusiveRule(SignalRule::SkyMesh) && isExclusiveRule(SignalRule::BlinkStrip) && !isExclusiveRule(SignalRule::EnvMapped) && !isExclusiveRule(SignalRule::Conflict) && !isExclusiveRule(SignalRule::None));
}

// A scene of two textures and a material per texture, plus one untextured material; the "cars" name the textures by roles that no label holds.
void testBuildAndFallback() {
  Scene scene;
  scene.textures.resize(3);   // 0 and 1: car pool pictures; 2: an animated variant of picture 0
  Material a, b, c, bare;
  a.texture = TextureId{0};
  b.texture = TextureId{1};
  c.texture = TextureId{2};
  bare.texture = kNoTexture;
  scene.materials = {a, b, c, bare};
  scene.animation.materials.push_back({MaterialId{0}, AnimatedPatch::Small, 0});
  scene.animation.variants.assign(variantCount(AnimatedPatch::Small), MaterialId{2});

  assets::RenderAssets assets;
  assets.carTextures.resize(2);
  assets::RenderCar car;
  car.model = 7;
  car.levels[0].resize(1);
  assets::geometry::TextureKey key;
  key.base = 0x1234;
  car.levels[0][0].textures[key] = 0;   // picture 1 has no user
  assets.cars.push_back(car);

  const MaterialTable table = buildMaterialTable(scene, assets, 3);
  CHECK(table.textures.size() == 3 && table.courseKeys == 0 && table.carTextures == 2);
  CHECK(table.textures[0].source == ClassSource::Fallback && table.textures[2] == table.textures[0]);   // the variant takes its base's entry
  CHECK(table.unclassifiedCourse.empty() && table.unclassifiedCar.size() == 2);
  CHECK(table.unclassifiedCar.size() == 2 && table.unclassifiedCar[0].find("car m7.l0.s0.b1234") == 0 && table.unclassifiedCar[1] == "car carpool1 (no user)");
  CHECK(table.ofMaterial(scene, MaterialId{3}).source == ClassSource::Fallback);   // no texture: the fallback, no crash
  CHECK(table.ofMaterial(scene, MaterialId{99}).source == ClassSource::Fallback);
  CHECK(carRoleText(7, 0, 2, key).rfind("m7.l0.s2.b1234.", 0) == 0);
  const TableCounts counts = countTable(table, 0, 3);
  CHECK(counts.total == 3 && counts.bySource[static_cast<std::size_t>(ClassSource::Fallback)] == 3);
}

// ---- the compiled-in labels against the TSVs ----

std::vector<std::vector<std::string>> readTsv(const std::string& path) {
  std::ifstream in(path, std::ios::binary);
  std::vector<std::vector<std::string>> rows;
  std::string line;
  bool first = true;
  while (std::getline(in, line)) {
    if (first) { first = false; continue; }
    if (!line.empty() && line.back() == '\r') line.pop_back();
    std::vector<std::string> fields;
    std::stringstream ss(line);
    std::string f;
    while (std::getline(ss, f, '\t')) fields.push_back(f);
    rows.push_back(fields);
  }
  return rows;
}

MaterialClass classNamed(const std::string& name) {
  for (std::size_t k = 0; k < kMaterialClasses; ++k)
    if (className(static_cast<MaterialClass>(k)) == name) return static_cast<MaterialClass>(k);
  CHECK(false && "unknown class name in a TSV");
  return MaterialClass::Mixed;
}

std::uint8_t percentOf(const std::string& text) { return static_cast<std::uint8_t>(std::stod(text) * 100.0 + 0.5); }

// Every TSV row is the compiled row, and the compiled tables hold no other (the CTest `material_labels_current` checks the file's bytes with the generator; this is the second, independent reader).
void testCompiledLabels() {
  const std::string dir = KAMATA_MATERIALS_DIR;
  const auto labels = readTsv(dir + "/labels.tsv");
  const auto roles = readTsv(dir + "/car_roles.tsv");
  if (labels.empty()) {
    std::printf("skip: %s/labels.tsv is not there (a source tree without the docs)\n", dir.c_str());
    return;
  }
  std::set<std::pair<std::size_t, std::string>> seen;
  std::size_t courseRows = 0;
  for (const auto& f : labels) {
    CHECK(f.size() == 5);
    if (f.size() != 5 || f[0] == "car") continue;
    ++courseRows;
    CHECK(seen.insert({std::stoul(f[0]), f[1]}).second);   // no (course, key) twice
    const auto hit = courseLabel(std::stoul(f[0]), f[1]);
    CHECK(hit && hit->classId == classNamed(f[2]) && hit->percent == percentOf(f[3]));
  }
  CHECK(courseRows == courseLabelCount());
  std::set<std::string> seenRoles;
  for (const auto& f : roles) {
    CHECK(f.size() == 3);
    if (f.size() != 3) continue;
    CHECK(seenRoles.insert(f[0]).second);
    const auto hit = carRoleLabel(f[0]);
    CHECK(hit && hit->classId == classNamed(f[1]) && hit->percent == percentOf(f[2]));
  }
  CHECK(roles.size() == carRoleLabelCount());
  const auto drivable = readTsv(dir + "/drivable.tsv");
  std::set<std::pair<std::size_t, std::string>> seenDrivable;
  for (const auto& f : drivable) {
    CHECK(f.size() == 4);
    if (f.size() != 4) continue;
    CHECK(seenDrivable.insert({std::stoul(f[0]), f[1]}).second);
    CHECK(isDrivable(std::stoul(f[0]), f[1]));
  }
  CHECK(!drivable.empty() && !isDrivable(0, "no such key") && !isDrivable(255, "x"));
  std::size_t compiledDrivable = 0;
  for (std::size_t course = 0; course < 15; ++course)
    for (const auto& f : drivable) compiledDrivable += f[0] == std::to_string(course);
  CHECK(compiledDrivable == drivable.size() && drivableCount() == drivable.size());
  CHECK(!courseLabel(0, "no such key") && !carRoleLabel("no such role") && !courseLabel(255, "x"));
  CHECK(percentOf("0.45") == 45 && percentOf("0.6") == 60 && percentOf("1") == 100);
}

// The Classes view's palette: a class's colour packed as RGBA8 (R in the low byte), the unclassified colour for a fallback texture, the untextured colour for a material with no texture.
void testPalette() {
  Scene scene;
  scene.textures.resize(2);
  Material asphalt, unknown, bare;
  asphalt.texture = TextureId{0};
  unknown.texture = TextureId{1};
  bare.texture = kNoTexture;
  scene.materials = {asphalt, unknown, bare};
  MaterialTable table;
  table.textures = {TextureClass{MaterialClass::Asphalt, ClassSource::Label, SignalRule::None, 0.5f}, TextureClass{}};
  const std::vector<std::uint32_t> palette = rtMaterialPalette(scene, table);
  CHECK(palette.size() == 3);
  CHECK(palette.size() == 3 && palette[0] == 0xFF5A5050u);   // 0x50505A: R 0x50, G 0x50, B 0x5A
  CHECK(palette.size() == 3 && palette[1] == 0xFFFF00FFu);   // unclassified: magenta
  CHECK(palette.size() == 3 && palette[2] == 0xFF1E1E3Cu);   // untextured: 0x3C1E1E
  CHECK(rtMaterialLegend().find("#50505A asphalt") != std::string::npos && rtMaterialLegend().find("unclassified") != std::string::npos);
}

void testValues() {
  for (std::size_t k = 0; k < kMaterialClasses; ++k) {
    const MaterialValues v = valuesOf(static_cast<MaterialClass>(k));
    CHECK(v.roughness >= 0.0f && v.roughness <= 1.0f && v.metalness >= 0.0f && v.metalness <= 1.0f && v.f0 >= 0.0f && v.f0 <= 0.2f && v.emissive >= 0.0f);
  }
  const MaterialValues concrete = valuesOf(MaterialClass::Concrete), mixed = valuesOf(MaterialClass::Mixed);
  CHECK(mixed.roughness == concrete.roughness && mixed.metalness == concrete.metalness && mixed.f0 == concrete.f0 && mixed.emissive == concrete.emissive && mixed.casts == concrete.casts && mixed.receives == concrete.receives);
  CHECK(kFallbackValues.roughness == concrete.roughness);
  CHECK(valuesOf(MaterialClass::MetalBare).metalness == 1.0f && valuesOf(MaterialClass::Emissive).emissive > 0.0f && !valuesOf(MaterialClass::Glass).casts && !valuesOf(MaterialClass::Sky).receives);
  CHECK(valuesOf(MaterialClass::Asphalt).emissive == 0.0f && valuesOf(MaterialClass::MetalPainted).albedo == AlbedoSource::TextureTimesTint);
}

}  // namespace

int main() {
  testPrecedence();
  testBuildAndFallback();
  testCompiledLabels();
  testPalette();
  testValues();
  if (g_failures != 0) {
    std::printf("%d check(s) failed\n", g_failures);
    return 1;
  }
  std::printf("material_table: ok\n");
  return 0;
}
