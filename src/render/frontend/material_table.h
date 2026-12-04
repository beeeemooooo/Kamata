#pragma once
// The runtime table of material classes (RT plan, piece M3, docs/status/rt/m3.md): for every texture of a prepared scene, the class Kamata gives it and where the class came from. It merges M0's signals (computed
// here, from the scene, `classifyScene`) with M2's labels (compiled in: `material_labels.inc`, made from docs/materials/labels.tsv and car_roles.tsv by scripts/gen_material_labels.py; RT plan rule M-3). Plain data in and out,
// no graphics API, no logging (the caller reports `unclassified` once per course), built under the frontend's float rules (a confidence is an integer percent in the label rows, so no threshold depends on a float).
//
// Names (rule M-2, never a digest, D55): a course texture is (course number, texture key text: `assets::geometry::textureKeyText`). A car texture has no stable index (`carpoolN` is the index in a race's own pool of
// pictures, and the pool depends on the race's cars and paints), so it is named by the role of one of its users: (car model, level of detail, cache state, key), "m3.l0.s2.b1A80....". A picture the race's cars name by
// several roles takes the first role, in the cars', levels', states' and keys' order, that has a label.
//
// Precedence (fixed; `mergeClass`):
//   1. A signal of tier A (an exclusive context: sky, glass, a billboard tree, a glare, a blinking strip) beats a label.
//   2. A label beats a signal of tier B (a hint: the environment pass, a window redraw's base, an additive blend, a cut-out alpha) only when it names a single class with a confidence of `kLabelOverridesSignal`
//      percent or more. A `Mixed` label never overrides a signal, so a car's `env_mapped` paint stays `metal_painted`; a tier-B `Mixed` (a facade, a conflict, a cut-out) stays `Mixed` under a weaker label.
//   2b. A key drawn on the drivable surface (`isDrivable`) is `Asphalt` at tier A, except under an exclusive signal or a `RoadPaint` label of `kRoadPaintKeeps` percent or more.
//   3. With no signal, the label. With neither, the class is `Mixed` from the fallback (`ClassSource::Fallback`), which takes Kamata's concrete-like values (render/raytrace/material_values.h).
//   Animated variants take the final entry of their base's texture.
#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "assets/render_assets.h"
#include "render/frontend/material_signals.h"
#include "render/frontend/scene.h"

namespace kamata::render {

enum class ClassSource : std::uint8_t { Fallback, Signal, Label };

// The percent of confidence a single-class label needs to beat a tier-B signal.
inline constexpr std::uint8_t kLabelOverridesSignal = 60;

struct TextureClass {
  MaterialClass classId = MaterialClass::Mixed;
  ClassSource source = ClassSource::Fallback;
  SignalRule rule = SignalRule::None;   // the rule that settled it when `source` is `Signal`
  float confidence = 0.0f;              // 0 to 1: the signal's, the label's, or 0 for the fallback
  bool operator==(const TextureClass&) const = default;
};

// A compiled-in label: its class and confidence in percent.
struct LabelHit {
  MaterialClass classId = MaterialClass::Mixed;
  std::uint8_t percent = 0;
};

// The compiled-in labels. `course` is the course number (the position in the release's course list); `key` is `textureKeyText` of the course texture's key. `nullopt`: the key is not labelled.
std::optional<LabelHit> courseLabel(std::size_t course, const std::string& key);
// A car texture's role label ("m<model>.l<level>.s<state>.<key text>").
std::optional<LabelHit> carRoleLabel(const std::string& role);
// How many rows the compiled tables hold (the tests compare them with the TSV files).
std::size_t courseLabelCount();
std::size_t carRoleLabelCount();

// The percent of confidence a `RoadPaint` label needs to keep a drivable key `RoadPaint` (a key whose sampled region is mostly lane markings): below it the road is `Asphalt`.
inline constexpr std::uint8_t kRoadPaintKeeps = 80;

// Whether a course key is drawn on the drivable surface (the compiled-in rows `material_drivable.inc`, M5).
bool isDrivable(std::size_t course, const std::string& key);
std::size_t drivableCount();   // how many rows the compiled table holds (the tests compare it with the TSV)

// The merge of one texture's signal, label and drivable fact by the precedence above. `signal` may be unsettled. A drivable key is `Asphalt` (rule `DrivableSurface`, tier A: it beats a label and a tier-B signal) unless
// an exclusive signal settled it (sky, glass, a billboard...) or its label is `RoadPaint` at `kRoadPaintKeeps` percent or more.
TextureClass mergeClass(const MaterialSignal& signal, std::optional<LabelHit> label, bool drivable = false);

// Whether a signal's rule is of tier A (an exclusive context).
bool isExclusiveRule(SignalRule rule);

// The role of a car texture's user, "m<model>.l<level>.s<state>.<key text>".
std::string carRoleText(std::int32_t model, std::size_t level, std::size_t state, const assets::geometry::TextureKey& key);

struct MaterialTable {
  std::vector<TextureClass> textures;               // by TextureId: the size of `scene.textures`
  std::vector<std::string> unclassifiedCourse;      // the course textures that fell back: "course N key K"
  std::vector<std::string> unclassifiedOther;       // the textures past the two ranges (scenery objects' and props' own, no key or role to label them) that no signal reached and no animated base gave a class: "texture N"
  std::vector<std::string> unclassifiedCar;         // the car textures that fell back: "car <first role>" or "car carpoolN (no user)"
  std::size_t course = 0;                           // the course number the table was made for
  std::size_t courseKeys = 0;                       // the scene's first `courseKeys` textures are the course's, then `carTextures` the cars', then the variants
  std::size_t carTextures = 0;
  std::size_t courseLabelOverSignal = 0, carLabelOverSignal = 0;   // textures where a label replaced a tier-B signal (precedence 2): course keys, car textures

  // The class of a material's texture; a material with no texture (the vertex colour alone) is the fallback.
  TextureClass ofMaterial(const Scene& scene, MaterialId material) const;
};

// The table of `scene`, made from `assets` (the course's keys and the cars' roles name the textures) as prepared for course number `course`. A texture with no label and no signal is listed in `unclassifiedCourse` or `unclassifiedCar`. The scene's textures are the course's keys, then the car pool, then the animated variants (scene.h).
MaterialTable buildMaterialTable(const Scene& scene, const assets::RenderAssets& assets, std::size_t course);

// Counts for the report: the textures of each class, and of each source.
struct TableCounts {
  std::array<std::size_t, kMaterialClasses> byClass{};
  std::array<std::size_t, 3> bySource{};   // by ClassSource
  std::size_t total = 0;
};
TableCounts countTable(const MaterialTable& table, std::size_t firstTexture, std::size_t endTexture);

std::string_view sourceName(ClassSource source);

}  // namespace kamata::render
