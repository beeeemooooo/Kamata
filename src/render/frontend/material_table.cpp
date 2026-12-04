#include "render/frontend/material_table.h"

#include <algorithm>
#include <cstring>

#include "assets/geometry/texture_key_text.h"
#include "render/frontend/material_labels.h"

namespace kamata::render {

namespace {

std::optional<LabelHit> findLabel(std::uint8_t course, const std::string& key) {
  const std::span<const detail::LabelRow> rows = detail::labelRows();
  const auto less = [](const detail::LabelRow& row, const std::pair<std::uint8_t, const std::string&>& want) {
    if (row.course != want.first) return row.course < want.first;
    return std::strcmp(row.key, want.second.c_str()) < 0;
  };
  const auto it = std::lower_bound(rows.begin(), rows.end(), std::pair<std::uint8_t, const std::string&>(course, key), less);
  if (it == rows.end() || it->course != course || key != it->key) return std::nullopt;
  return LabelHit{it->classId, it->percent};
}

TextureClass fromSignal(const MaterialSignal& signal) { return {signal.classId, ClassSource::Signal, signal.rule, signal.confidence}; }
TextureClass fromLabel(const LabelHit& label) { return {label.classId, ClassSource::Label, SignalRule::None, static_cast<float>(label.percent) / 100.0f}; }

// A car texture's label: the first user of the picture, in the cars', levels', states' and keys' order, that has one. `first` is the first user's role (for the report of an unlabelled picture).
struct CarLabels {
  std::vector<std::optional<LabelHit>> labels;
  std::vector<std::string> firstRole;
};

CarLabels carLabels(const assets::RenderAssets& assets) {
  CarLabels out;
  out.labels.resize(assets.carTextures.size());
  out.firstRole.resize(assets.carTextures.size());
  for (const assets::RenderCar& car : assets.cars)
    for (std::size_t level = 0; level < car.levels.size(); ++level)
      for (std::size_t state = 0; state < car.levels[level].size(); ++state)
        for (const auto& [key, index] : car.levels[level][state].textures) {
          if (index >= out.labels.size() || out.labels[index]) continue;   // (a labelled picture is done)
          const std::string role = carRoleText(car.model, level, state, key);
          if (out.firstRole[index].empty()) out.firstRole[index] = role;
          out.labels[index] = carRoleLabel(role);
        }
  return out;
}

// An animated variant is drawn in place of its base, so its class is the base's.
void inheritVariants(const Scene& scene, std::vector<TextureClass>& classes) {
  const auto textureOf = [&](MaterialId id) { return static_cast<std::size_t>(scene.materials[static_cast<std::size_t>(id)].texture); };
  for (const SceneAnimatedMaterial& animated : scene.animation.materials) {
    const std::size_t base = textureOf(animated.base);
    if (base >= classes.size()) continue;
    for (std::uint32_t c = 0; c < variantCount(animated.patch); ++c) {
      const std::size_t variant = textureOf(scene.animation.variants[animated.first + c]);
      if (variant < classes.size() && variant != base) classes[variant] = classes[base];
    }
  }
}

}  // namespace

std::optional<LabelHit> courseLabel(std::size_t course, const std::string& key) { return course < detail::kCarCourse ? findLabel(static_cast<std::uint8_t>(course), key) : std::nullopt; }
std::optional<LabelHit> carRoleLabel(const std::string& role) { return findLabel(detail::kCarCourse, role); }

std::size_t drivableCount() { return detail::drivableRows().size(); }

bool isDrivable(std::size_t course, const std::string& key) {
  const std::span<const detail::DrivableRow> rows = detail::drivableRows();
  const auto less = [](const detail::DrivableRow& row, const std::pair<std::uint8_t, const std::string&>& want) {
    if (row.course != want.first) return row.course < want.first;
    return std::strcmp(row.key, want.second.c_str()) < 0;
  };
  if (course >= detail::kCarCourse) return false;
  const auto it = std::lower_bound(rows.begin(), rows.end(), std::pair<std::uint8_t, const std::string&>(static_cast<std::uint8_t>(course), key), less);
  return it != rows.end() && it->course == course && key == it->key;
}

std::size_t courseLabelCount() {
  std::size_t n = 0;
  for (const detail::LabelRow& row : detail::labelRows()) n += row.course != detail::kCarCourse;
  return n;
}
std::size_t carRoleLabelCount() { return detail::labelRows().size() - courseLabelCount(); }

bool isExclusiveRule(SignalRule rule) {
  switch (rule) {   // no default: a new rule is a warning here until it has a tier
    case SignalRule::SkyMesh:
    case SignalRule::GlassRedraw:
    case SignalRule::CarGlass:
    case SignalRule::BillboardTree:
    case SignalRule::GlareSprite:
    case SignalRule::BlinkStrip: return true;
    case SignalRule::None:
    case SignalRule::EnvMapped:
    case SignalRule::GlassRedrawnBase:
    case SignalRule::AdditiveBlend:
    case SignalRule::CutoutAlpha:
    case SignalRule::Conflict: return false;
    case SignalRule::DrivableSurface: return true;
  }
  return false;
}

TextureClass mergeClass(const MaterialSignal& signal, std::optional<LabelHit> label, bool drivable) {
  if (signal.settled() && isExclusiveRule(signal.rule)) return fromSignal(signal);
  if (drivable && !(label && label->classId == MaterialClass::RoadPaint && label->percent >= kRoadPaintKeeps)) return fromSignal({MaterialClass::Asphalt, SignalRule::DrivableSurface, ruleConfidence(SignalRule::DrivableSurface)});
  if (signal.settled()) {
    if (!label) return fromSignal(signal);
    // A tier-B signal (a conflict counts as tier B: every conflict M0 found is two hints). Only a single-class label the labeller was sure of beats it; a `Mixed` label never overrides a definite signal.
    if (label->classId == MaterialClass::Mixed || label->percent < kLabelOverridesSignal) return fromSignal(signal);
    return fromLabel(*label);
  }
  return label ? fromLabel(*label) : TextureClass{};
}

std::string carRoleText(std::int32_t model, std::size_t level, std::size_t state, const assets::geometry::TextureKey& key) {
  return "m" + std::to_string(model) + ".l" + std::to_string(level) + ".s" + std::to_string(state) + "." + assets::geometry::textureKeyText(key);
}

TextureClass MaterialTable::ofMaterial(const Scene& scene, MaterialId material) const {
  const std::size_t m = static_cast<std::size_t>(material);
  if (m >= scene.materials.size()) return {};
  const std::size_t t = static_cast<std::size_t>(scene.materials[m].texture);
  return t < textures.size() ? textures[t] : TextureClass{};
}

MaterialTable buildMaterialTable(const Scene& scene, const assets::RenderAssets& assets, std::size_t course) {
  MaterialTable table;
  table.course = course;
  const std::vector<MaterialSignal> signals = classifyScene(scene);
  const auto& keys = assets.courseTextures.keys();
  const CarLabels cars = carLabels(assets);
  table.courseKeys = std::min(keys.size(), scene.textures.size());
  table.carTextures = std::min(cars.labels.size(), scene.textures.size() - table.courseKeys);
  table.textures.resize(scene.textures.size());
  for (std::size_t t = 0; t < table.courseKeys + table.carTextures; ++t) {
    const bool isCourse = t < table.courseKeys;
    const std::size_t pool = isCourse ? 0 : t - table.courseKeys;
    const std::string keyText = isCourse ? assets::geometry::textureKeyText(keys[t]) : std::string();
    const std::optional<LabelHit> label = isCourse ? courseLabel(course, keyText) : cars.labels[pool];
    const TextureClass merged = mergeClass(signals[t], label, isCourse && isDrivable(course, keyText));
    if (merged.source == ClassSource::Label && signals[t].settled()) {
      (isCourse ? table.courseLabelOverSignal : table.carLabelOverSignal) += 1;
    }
    if (merged.source == ClassSource::Fallback) {
      if (isCourse) table.unclassifiedCourse.push_back("course " + std::to_string(course) + " key " + keyText);
      else table.unclassifiedCar.push_back("car " + (cars.firstRole[pool].empty() ? "carpool" + std::to_string(pool) + " (no user)" : cars.firstRole[pool]));
    }
    table.textures[t] = merged;
  }
  for (std::size_t t = table.courseKeys + table.carTextures; t < scene.textures.size(); ++t) table.textures[t] = mergeClass(signals[t], std::nullopt);   // (no name to label: the signals alone)
  inheritVariants(scene, table.textures);
  for (std::size_t t = table.courseKeys + table.carTextures; t < scene.textures.size(); ++t)
    if (table.textures[t].source == ClassSource::Fallback) table.unclassifiedOther.push_back("texture " + std::to_string(t));
  return table;
}

TableCounts countTable(const MaterialTable& table, std::size_t firstTexture, std::size_t endTexture) {
  TableCounts counts;
  for (std::size_t t = firstTexture; t < endTexture && t < table.textures.size(); ++t) {
    ++counts.byClass[static_cast<std::size_t>(table.textures[t].classId)];
    ++counts.bySource[static_cast<std::size_t>(table.textures[t].source)];
    ++counts.total;
  }
  return counts;
}

std::string_view sourceName(ClassSource source) {
  switch (source) {
    case ClassSource::Fallback: return "fallback";
    case ClassSource::Signal: return "signal";
    case ClassSource::Label: return "label";
  }
  return "fallback";
}

}  // namespace kamata::render
