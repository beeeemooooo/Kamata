#include <algorithm>
#include <array>
#include <string>

#include "render/frontend/detail/car_environment.h"
#include "render/frontend/detail/car_slots.h"
#include "render/frontend/prop_parts.h"
#include "render/frontend/rt_frame.h"
#include "render/frontend/rt_lighting.h"
#include "render/frontend/rt_occluder.h"
#include "render/frontend/texture_filtering.h"

namespace kamata::render {

namespace {

// The place and frame of the first included part of each frame slot of a car's level: one instance per slot that has any.
struct SlotPart {
  bool used = false;
  CarFrame frame = CarFrame::Car;
  std::uint8_t frameIndex = 0;
};

core::Status addCar(RayTracingFrame& out, const Scene& scene, const view::CarFacts& car, unsigned index, unsigned carLevels) {
  if (index >= scene.cars.size()) return core::failed("car " + std::to_string(index) + " is in the race, and the scene has " + std::to_string(scene.cars.size()) + " cars");
  const SceneCar& sceneCar = scene.cars[index];
  if (car.model != sceneCar.model) {
    return core::failed("car " + std::to_string(index) + " is model " + std::to_string(car.model) + ", and the scene's car " + std::to_string(index) + " is model " + std::to_string(sceneCar.model));
  }
  const unsigned level = std::min<unsigned>(car.detail, std::max(carLevels, 1u) - 1);
  std::array<SlotPart, detail::kCarFrames> slots;
  for (const SceneCarPart& part : sceneCar.levels[level]) {
    if (!rtIncludesCarPart(part)) continue;
    SlotPart& slot = slots[detail::transformSlot(part.frame, part.frameIndex)];
    if (!slot.used) slot = {true, part.frame, part.frameIndex};
  }
  for (std::size_t s = 0; s < slots.size(); ++s) {
    if (!slots[s].used) continue;
    out.instances.push_back({RtKind::Car, static_cast<std::uint16_t>(index), static_cast<std::uint16_t>(s), static_cast<std::uint8_t>(level), detail::partWorld(car, sceneCar, slots[s].frame, slots[s].frameIndex)});
  }
  return core::done();
}

core::Status addScenery(RayTracingFrame& out, const Scene& scene, const view::SceneryObjectFacts& object) {
  if (object.type >= scene.scenery.types.size() || !scene.scenery.types[object.type].present) {
    return core::failed("a scenery object of type " + std::to_string(object.type) + " is in the race, and the scene does not hold that type");
  }
  const SceneSceneryType& type = scene.scenery.types[object.type];
  if (object.partCount != type.parts.size()) {
    return core::failed("a scenery object of type " + std::to_string(object.type) + " has " + std::to_string(object.partCount) + " parts, and the scene's type has " + std::to_string(type.parts.size()));
  }
  for (std::size_t part = 0; part < type.parts.size(); ++part) out.instances.push_back({RtKind::Scenery, static_cast<std::uint16_t>(object.type), static_cast<std::uint16_t>(part), 0, object.parts[part]});
  return core::done();
}

// RT3: the light a hit on the instances made since `first` is shaded with: constants of the object's own (made again here, from the facts, because the draws make none for an object that is not drawn: a car behind the camera
// still shows in a reflection) and the table colours its blocks of types 10 to 16 take.
void shadeSince(RayTracingFrame& out, std::size_t first, std::uint32_t lit, const std::array<core::Vec4, kRtTintCount>& tints) {
  for (std::size_t i = first; i < out.instances.size(); ++i) {
    out.instances[i].lit = lit;
    out.instances[i].tints = tints;
  }
}

std::uint32_t pushLit(CommandStream& stream, const LitConstants& lit) {
  stream.constants.push_back(lit);
  return static_cast<std::uint32_t>(stream.constants.size() - 1);
}

void addAnimatedMaterials(RayTracingFrame& out, const Scene& scene, const view::PropFacts& props) {
  for (const SceneAnimatedMaterial& animated : scene.animation.materials) {
    const MaterialId chosen = scene.animation.choose(animated.base, props.smallFrame, props.bigPicture);
    if (chosen != animated.base) out.animatedMaterials.emplace_back(static_cast<std::uint32_t>(animated.base), static_cast<std::uint32_t>(chosen));
  }
}

// What the props' table types read (docs/behaviour/car-draw-passes.md 2; prop_draws.cpp `lampLevel`): the red, green and yellow lamps' fades as a grey, 128 (one) for the others.
std::array<core::Vec4, kRtTintCount> propTints(const view::PropFacts& props) {
  std::array<core::Vec4, kRtTintCount> tints;
  tints.fill({128.0f, 128.0f, 128.0f, 128.0f});
  const std::int32_t levels[3] = {props.redFade, props.greenFade, props.yellowFade};
  for (std::size_t i = 0; i < 3; ++i) tints[i] = {static_cast<float>(levels[i]), static_cast<float>(levels[i]), static_cast<float>(levels[i]), 128.0f};
  return tints;
}

}  // namespace

RtChoice chooseRayTracing(const Settings& settings, Scene& scene, bool deviceHasRayQuery, const view::LightFacts* startLight, const std::vector<MaterialClass>* textureClasses, const std::vector<RtTunnelNode>* tunnelNodes) {
  RtChoice choice;
  const RtOptions asked = rtOptionsOf(settings);
  // Nothing asked, or no course geometry to trace (a menu's or the title's scene: the executor's check refuses a course instance with no geometry): off, with no message. (The table is made once more by the scene's
  // staging; it is a few milliseconds on the loader's thread.)
  if (!asked.enabled || scene.courseBlocks.empty()) return choice;
  auto table = std::make_shared<const RtGeometryTable>(buildRtGeometry(scene, 1));
  if (!table->variantOf(RtKind::Course, 0, 0, 0)) return choice;
  if (!deviceHasRayQuery) {
    choice.downgrade = asked.rtLighting ? "lighting is game: the adapter has no ray queries (DXR 1.1), so the ray-traced lighting is off"
                                        : "ray tracing is off: the adapter has no ray queries (DXR 1.1)";
    return choice;
  }
  choice.options = asked;
  choice.table = table;
  if (asked.shadows) {   // (RT2: the CPU side of the per-car sun test, made with the load and shared by every frame, and the lit course's kind)
    choice.state.occluder = RtCourseOccluder::make(scene, *table);
    for (const SceneBlockLamps& block : scene.courseLamps) choice.state.litCourse = choice.state.litCourse || !block.lamps.empty();
  }
  if (asked.rtLighting) choice.options.bake = makeLightingBake(scene, startLight, choice.state, textureClasses, tunnelNodes);   // (L2a: the course's normals are written into the scene here and only here, before it is uploaded; it needs the lit course's kind above)
  if (asked.reflections) choice.mipBytes = extendTextureMips(scene);   // (RT3: the course's pictures get their mips here and only here, before anything is uploaded; the pass adds nothing to a scene texture filtering already extended)
  return choice;
}

core::Status addRayTracingInstances(CommandStream& stream, const Scene& scene, const view::ViewFacts& drawn, const RtOptions& options) {
  RayTracingFrame& out = stream.rayTracing;
  out.on = true;
  const bool shade = options.reflections;
  if (!scene.courseBlocks.empty()) out.instances.push_back({RtKind::Course, 0, 0, 0, core::identity()});
  for (unsigned i = 0; i < drawn.carCount; ++i) {   // every car of the race, seen or not: an unseen car still casts a shadow and shows in a reflection
    const std::size_t first = out.instances.size();
    if (auto s = addCar(out, scene, drawn.cars[i], i, options.carLevels); !s.ok()) return s;
    if (shade) {
      std::array<core::Vec4, kRtTintCount> tints;
      for (std::size_t t = 0; t < kRtTintCount; ++t) {
        const view::TableColour& c = drawn.cars[i].tableColours[t];
        tints[t] = {static_cast<float>(c.red), static_cast<float>(c.green), static_cast<float>(c.blue), static_cast<float>(c.alpha)};
      }
      const std::uint32_t carLit = pushLit(stream, detail::carConstantsOf(drawn.camera, drawn.cars[i], drawn.cars[i].pose, scene.reflection, stream.frame));
      if (carLit != kRtNoLit) stream.constants[carLit].rtOwner = rtOwnerOf(RtKind::Car, static_cast<std::uint16_t>(i), 0);   // (a mirror ray's hit on a car gets the car's sun scale like the car itself; the shader reads a surface's own owner only)
      shadeSince(out, first, carLit, tints);
    }
  }
  const std::uint32_t propLit = shade && !scene.props.places.empty() ? pushLit(stream, detail::frameLitConstants(stream.frame)) : kRtNoLit;
  if (propLit != kRtNoLit) stream.constants[propLit].padding = kLitPropMark;   // the props are lit as the course is: by the scene's light
  for (const ScenePropPlace& place : scene.props.places) {   // the game's rule for which part a place draws is not a visibility test
    if (const std::optional<std::uint32_t> part = propPartOf(place.kind, drawn.props)) out.instances.push_back({RtKind::Prop, static_cast<std::uint16_t>(*part), 0, 0, place.pose});
  }
  if (shade) {
    const std::array<core::Vec4, kRtTintCount> tints = propTints(drawn.props);
    for (RtInstance& instance : out.instances) {
      if (instance.kind != RtKind::Prop) continue;
      instance.lit = propLit;
      instance.tints = tints;
    }
    addAnimatedMaterials(out, scene, drawn.props);
  }
  for (std::size_t i = 0; i < drawn.scenery.count; ++i) {
    const std::size_t first = out.instances.size();
    if (auto s = addScenery(out, scene, drawn.scenery.objects[i]); !s.ok()) return s;
    if (shade) {   // one constants entry for each part, as the draws make them (each part's own place)
      const view::SceneryObjectFacts& object = drawn.scenery.objects[i];
      for (std::size_t part = 0; part < object.partCount; ++part) {
        const std::size_t at = first + part;
        out.instances[at].unique = object.slot;
        out.instances[at].lit = pushLit(stream, detail::sceneryConstantsOf(drawn.camera, object.light, object.parts[part], scene.reflection.sky, stream.frame, detail::EnvironmentMatrix::Race));
      }
    }
  }
  return core::done();
}

}  // namespace kamata::render
