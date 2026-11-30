#include <algorithm>
#include <array>

#include "render/frontend/detail/car_slots.h"
#include "render/frontend/rt_frame.h"

namespace kamata::render {

namespace {

constexpr std::uint64_t keyOf(RtKind kind, std::uint16_t object, std::uint16_t part, std::uint8_t level) {
  return (std::uint64_t{static_cast<std::uint8_t>(kind)} << 56) | (std::uint64_t{level} << 48) | (std::uint64_t{object} << 32) | part;
}

enum class Use : std::uint8_t { Skip, Opaque, AlphaTested };

// What a ray tracer does with a draw item: the hardware tests it as opaque, or the ray query decides (an alpha test), or it is not geometry of the world (a billboard is expanded in the vertex shader from its anchor, the glass is a
// redraw, a blended surface of the course is no occluder). `model`: a car's, a prop's or a scenery part's item carries the stream's source-over blend as its state although its picture is solid, so it counts as solid.
Use useOf(const Scene& scene, const MeshItem& item, bool model) {
  if (item.indexCount < 3 || item.glass) return Use::Skip;
  const Material& m = scene.materials[static_cast<std::size_t>(item.material)];
  if (m.billboard) return Use::Skip;
  if (m.state.output.blend.enabled && !model) return Use::Skip;
  return m.state.output.alphaTest.enabled && !m.state.output.blend.enabled ? Use::AlphaTested : Use::Opaque;
}

using GeometryKey = std::vector<std::array<std::uint32_t, 5>>;

}  // namespace

// Fills a table from a scene (the table's friend).
class RtTableBuilder {
 public:
  RtTableBuilder(const Scene& s, RtGeometryTable& t) : scene_(s), table_(t) {}

  // The variant of `key` made of the items of `draws`, in the order given; none when no item is geometry.
  void add(std::uint64_t key, const std::vector<const MeshDraws*>& draws, bool model) {
    std::vector<RtGeometry> geometries;
    std::vector<RtRow> rows;
    for (const MeshDraws* d : draws) {
      const auto mesh = static_cast<std::size_t>(d->mesh);
      if (mesh >= scene_.meshes.size()) continue;
      for (const MeshItem& item : d->items) {
        const Use use = useOf(scene_, item, model);
        if (use == Use::Skip) continue;
        geometries.push_back({d->mesh, item.firstIndex, item.indexCount, static_cast<std::uint32_t>(scene_.meshes[mesh].vertices.size()), use == Use::Opaque});
        rows.push_back({d->mesh, item.firstIndex, item.material, item.tableType});
      }
    }
    if (geometries.empty()) return;
    GeometryKey structureKey;
    for (const RtGeometry& g : geometries) structureKey.push_back({static_cast<std::uint32_t>(g.mesh), g.firstIndex, g.indexCount, g.vertexCount, g.opaque ? 1u : 0u});
    auto found = structures_.find(structureKey);
    if (found == structures_.end()) {
      found = structures_.emplace(std::move(structureKey), static_cast<std::uint32_t>(table_.structures.size())).first;
      table_.structures.push_back({std::move(geometries)});
    }
    table_.variantByKey_.emplace(key, static_cast<std::uint32_t>(table_.variants.size()));
    table_.variants.push_back({found->second, static_cast<std::uint32_t>(table_.rows.size())});
    table_.rows.insert(table_.rows.end(), rows.begin(), rows.end());
  }

 private:
  const Scene& scene_;
  RtGeometryTable& table_;
  std::map<GeometryKey, std::uint32_t> structures_;
};

namespace {

using Maker = RtTableBuilder;

void addCourse(Maker& maker,const Scene& scene) {
  std::vector<const MeshDraws*> draws;
  for (const std::array<MeshDraws, 2>& block : scene.courseBlocks) {
    for (const MeshDraws& pass : block) draws.push_back(&pass);
  }
  maker.add(keyOf(RtKind::Course, 0, 0, 0), draws, false);
}

// A car's frames at each level: the parts of each frame slot are one structure (one instance, one transform).
std::uint32_t addCars(Maker& maker, const Scene& scene, unsigned levels) {
  std::uint32_t mostSlots = 0;
  for (std::size_t c = 0; c < scene.cars.size(); ++c) {
    std::uint32_t slotsOfCar = 0;
    for (unsigned level = 0; level < levels; ++level) {
      std::array<std::vector<const MeshDraws*>, detail::kCarFrames> bySlot;
      for (const SceneCarPart& part : scene.cars[c].levels[level]) {
        if (rtIncludesCarPart(part)) bySlot[detail::transformSlot(part.frame, part.frameIndex)].push_back(&part.draws);
      }
      std::uint32_t slots = 0;
      for (std::size_t slot = 0; slot < bySlot.size(); ++slot) {
        if (bySlot[slot].empty()) continue;
        maker.add(keyOf(RtKind::Car, static_cast<std::uint16_t>(c), static_cast<std::uint16_t>(slot), static_cast<std::uint8_t>(level)), bySlot[slot], true);
        ++slots;
      }
      slotsOfCar = std::max(slotsOfCar, slots);
    }
    mostSlots += slotsOfCar;
  }
  return mostSlots;
}

void addScenery(Maker& maker, const Scene& scene) {
  for (std::size_t t = 0; t < scene.scenery.types.size(); ++t) {
    const SceneSceneryType& type = scene.scenery.types[t];
    if (!type.present) continue;
    for (std::size_t p = 0; p < type.parts.size(); ++p) maker.add(keyOf(RtKind::Scenery, static_cast<std::uint16_t>(t), static_cast<std::uint16_t>(p), 0), {&type.parts[p].draws}, true);
  }
}

}  // namespace

std::optional<std::uint32_t> RtGeometryTable::variantOf(RtKind kind, std::uint16_t object, std::uint16_t part, std::uint8_t level) const {
  const auto found = variantByKey_.find(keyOf(kind, object, part, level));
  if (found == variantByKey_.end()) return std::nullopt;
  return found->second;
}

RtGeometryTable buildRtGeometry(const Scene& scene, unsigned carLevels) {
  RtGeometryTable table;
  Maker maker(scene, table);
  const unsigned levels = std::clamp(carLevels, 1u, static_cast<unsigned>(assets::geometry::kCarLodLevels));
  addCourse(maker, scene);
  const std::uint32_t carInstances = addCars(maker, scene, levels);
  for (std::size_t p = 0; p < scene.props.parts.size(); ++p) maker.add(keyOf(RtKind::Prop, static_cast<std::uint16_t>(p), 0, 0), {&scene.props.parts[p]}, true);
  addScenery(maker, scene);
  const bool scenery = std::any_of(scene.scenery.types.begin(), scene.scenery.types.end(), [](const SceneSceneryType& t) { return t.present; });
  table.maxInstances = 1 + carInstances + static_cast<std::uint32_t>(scene.props.places.size()) + (scenery ? static_cast<std::uint32_t>(view::kMaxSceneryObjects * view::kMaxSceneryParts) : 0u);
  return table;
}

}  // namespace kamata::render
