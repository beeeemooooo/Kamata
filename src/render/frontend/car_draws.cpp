#include <algorithm>
#include <array>
#include <string>

#include "core/rotation.h"
#include "render/frontend/detail/car_environment.h"
#include "render/frontend/detail/car_frames.h"
#include "render/frontend/detail/car_slots.h"
#include "render/frontend/detail/draw_append.h"
#include "render/frontend/detail/draw_builders.h"
#include "render/frontend/detail/matrix.h"
#include "render/frontend/detail/wheel_facing.h"

namespace kamata::render::detail {

namespace {

// The menus' mirror (`0x266F40`'s reflection of the list car): the screen matrix turned by an identity with y scale -1 and y translation -1, that is `y' = -y - 1` applied after the car's own world matrix (K8 R1 part 2).
const core::Mat4 kMenuMirror = {{{1.0f, 0.0f, 0.0f, 0.0f}, {0.0f, -1.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f, 0.0f}, {0.0f, -1.0f, 0.0f, 1.0f}}};

// The cars' parts are textured by the car's own paint (the scene's materials name the textures), so they are drawn untinted, but for the blocks of types 10 to 16, which take
// their colour from the car's table: the tint is that colour in the shader's unit (the byte over 128 for a textured surface, over 255 for an untextured one: the original's vertex
// colour units, docs/behaviour/car-draw-passes.md 2) and its alpha over 128.
core::Vec4 tintOf(const Scene& scene, const view::CarFacts& car, const MeshItem& item) {
  if (item.tableType == 0) return kUntinted;
  const view::TableColour& colour = car.tableColours[item.tableType - view::kFirstTableType];
  const float unit = tableColourUnit(scene, item);
  return {static_cast<float>(colour.red) / unit, static_cast<float>(colour.green) / unit, static_cast<float>(colour.blue) / unit, static_cast<float>(colour.alpha) / 128.0f};
}

void addItems(CommandStream& stream, PassKind pass, const MeshDraws& mesh, std::uint32_t transform, const core::Vec4& tint, std::uint32_t constants = 0) {
  for (const MeshItem& item : mesh.items) appendDraw(stream, pass, mesh, item, transform, tint, constants);
}

// The part's own draws, each with the tint its blocks take, in the pass the part names.
void addCarItems(CommandStream& stream, const Scene& scene, const view::CarFacts& car, const SceneCarPart& part, std::uint32_t transform, std::uint32_t carIndex) {
  const PassKind pass = part.pass == SceneCarPartPass::Glass ? PassKind::CarGlass : PassKind::CarBodies;
  for (const MeshItem& item : part.draws.items) appendDraw(stream, pass, part.draws, item, transform, tintOf(scene, car, item), carIndex);
}

core::Status addCar(CommandStream& stream, const Scene& scene, const view::CameraFacts& camera, const view::CarFacts& car, const view::CarFacts& before, unsigned index, bool mirrored = false) {
  if (index >= scene.cars.size()) return core::failed("car " + std::to_string(index) + " is in the race, and the scene has " + std::to_string(scene.cars.size()) + " cars");
  const SceneCar& sceneCar = scene.cars[index];
  if (car.model != sceneCar.model) {
    return core::failed("car " + std::to_string(index) + " is model " + std::to_string(car.model) + ", and the scene's car " + std::to_string(index) + " is model " + std::to_string(sceneCar.model));
  }
  const unsigned level = std::min<unsigned>(car.detail, assets::geometry::kCarLodLevels - 1);
  // One transform per distinct frame the car uses, made on first use.
  std::array<std::uint32_t, kCarFrames> transformOf;
  transformOf.fill(0xFFFFFFFFu);
  // Which wheels show their hub face instead of the tyre: the original decides it per wheel from the picture when the car is drawn at a level with hub faces (`0x227298`
  // with its side flag set, which the race's car draw (`0x226EB0`, the selection of the level) always passes: assumed for every car the race draws).
  const std::vector<SceneCarPart>& parts = sceneCar.levels[level];
  // The car's side flag (`CarFacts::wheelFacingTest`): the menus' selected list car, the garage, the engine page and the factory are drawn by `0x201540` with a force of 0 or more, which calls `0x227298` with
  // side flag 0 (every wheel the whole wheel part); the list's other cars (force -1) and the race's cars go through `0x226EB0`, which passes 1. The reflection of a list car turns the test round
  // (`showsHubFace`'s `turnedRound`): without it the mirror's flipped winding picked the bare tread for the wheel that faces the eye (playtest 6: a flat disc in the floor's reflection).
  const bool hasHubFaces = car.wheelFacingTest && std::any_of(parts.begin(), parts.end(), [](const SceneCarPart& part) { return part.kind == SceneCarPartKind::HubFace; });
  // A mirrored car (a menu's reflection) takes its world matrices turned by the mirror, here and in every part's transform.
  const auto placed = [&](const core::Mat4& world) { return mirrored ? concat(world, kMenuMirror) : world; };
  std::array<bool, 4> hubFace{};
  if (hasHubFaces) {
    for (unsigned wheel = 0; wheel < 4; ++wheel) hubFace[wheel] = showsHubFace(scene.wheelFacing, wheel, placed(frameWorld(car, CarFrame::SpinningWheel, wheel)), stream.frame.unjitteredViewProjection, mirrored);
  }
  // The environment pass reflects the car's map in the blocks that carry normals of the kinds it uses (types 6 to 9): its constants are made once for the car, the draws repeat the part's.
  const bool reflects = car.reflection.mode != view::ReflectionMode::None;
  if (car.reflection.mode == view::ReflectionMode::Menu && !scene.reflection.hasMenu) return core::failed("car " + std::to_string(index) + " reflects the menus' map, and the scene holds none");
  // The map's matrix is made from the pose the car is drawn at (`0x222890` takes each part's matrix): a mirrored car's is the mirrored one.
  stream.constants.push_back(carConstantsOf(camera, car, placed(car.pose), scene.reflection, stream.frame));
  if (!mirrored) stream.constants.back().rtOwner = rtOwnerOf(RtKind::Car, static_cast<std::uint16_t>(index), 0);   // (K9 RT3:a ray from this car's paint skips the car; not hashed)
  const auto carIndex = static_cast<std::uint32_t>(stream.constants.size() - 1);
  for (const SceneCarPart& part : parts) {
    if (part.kind == SceneCarPartKind::Wheel && hasHubFaces && hubFace[part.frameIndex]) continue;
    if (part.kind == SceneCarPartKind::HubFace && !hubFace[part.frameIndex]) continue;
    if (part.kind == SceneCarPartKind::EnvironmentPiece && !reflects) continue;   // part 14 goes with the draw record's flag that makes the map; the map's mode is its proxy (mode None draws no map)
    const std::size_t slot = transformSlot(part.frame, part.frameIndex);
    if (transformOf[slot] == 0xFFFFFFFFu) transformOf[slot] = pushTransform(stream, placed(partWorld(car, sceneCar, part)), placed(partWorld(before, sceneCar, part)));
    addCarItems(stream, scene, car, part, transformOf[slot], carIndex);
    if (reflects) addItems(stream, PassKind::CarEnvironment, part.environment, transformOf[slot], kUntinted, carIndex);
  }
  if (mirrored) return core::done();   // (a reflection casts no shadow)
  // The shadow's volume (`shadowWorld`: a race's car in the game's frame, the cap in the plane of the wheels' contact, so a body that rolls or pitches on its springs keeps its shadow on the road; playtest 6).
  // The executor draws it in three steps.
  if (!castsShadow(car)) return core::done();
  const std::uint32_t shadowTransform = pushTransform(stream, shadowWorld(car, sceneCar.wheelRadius), shadowWorld(before, sceneCar.wheelRadius));
  addItems(stream, PassKind::Shadows, sceneCar.shadow, shadowTransform, kShadowTint, carIndex);
  return core::done();
}

}  // namespace

core::Status addCarDraws(CommandStream& stream, const Scene& scene, const view::ViewFacts& drawn, const view::ViewFacts* before, float widening) {
  for (unsigned i = 0; i < drawn.carCount; ++i) {
    const view::CarFacts& car = drawn.cars[i];
    if (!view::carDrawn(car, widening)) continue;
    const bool hasBefore = before != nullptr && i < before->carCount && view::carDrawn(before->cars[i], widening) && before->cars[i].cut == car.cut;
    if (auto s = addCar(stream, scene, drawn.camera, car, hasBefore ? before->cars[i] : car, i); !s.ok()) return s;
  }
  return core::done();
}

core::Status addTurntableSweepDraws(CommandStream& stream, const Scene& scene, const view::ViewFacts& drawn, const view::ViewFacts* before, const MenuFloorFrame& floor, const core::Mat4& second) {
  const SceneTurntableSweep& sweep = scene.menus.sweep;
  if (!sweep.present) return core::failed("a turntable sweep is asked for, and the scene holds none");
  stream.constants.push_back(turntableSweepConstants(second));
  const auto constants = static_cast<std::uint32_t>(stream.constants.size() - 1);
  const auto add = [&](const MeshDraws& draws, std::uint32_t transform) {
    for (const MeshItem& item : draws.items) appendDraw(stream, PassKind::TurntableSweep, draws, item, transform, kUntinted, constants);
  };
  for (unsigned i = 0; i < drawn.carCount; ++i) {
    const view::CarFacts& car = drawn.cars[i];
    if (!car.visible) continue;   // a menu's car is never side-hidden (`visible`, not `carDrawn`)
    if (i >= scene.cars.size() || i >= sweep.cars.size()) return core::failed("a turntable sweep is asked for car " + std::to_string(i) + ", which the scene's sweep does not hold");
    // The last frame's place as the car's own draws take it (`addCarDraws`): the sweep writes the same motion vectors as the surface under it.
    const bool hasBefore = before != nullptr && i < before->carCount && before->cars[i].visible && before->cars[i].cut == car.cut;
    const view::CarFacts& last = hasBefore ? before->cars[i] : car;
    for (const SceneSweepPart& part : sweep.cars[i]) {
      add(part.draws, pushTransform(stream, partWorld(car, scene.cars[i], part.frame, part.frameIndex), partWorld(last, scene.cars[i], part.frame, part.frameIndex)));
    }
  }
  for (const MenuModelFrame& model : floor.models) {
    if (model.slot >= sweep.models.size()) return core::failed("a turntable sweep is asked for menu model " + std::to_string(model.slot) + ", which the scene's sweep does not hold");
    const std::uint32_t transform = pushTransform(stream, model.world, model.world);   // the model's one matrix (`0x22A0D0`)
    for (const MeshDraws& part : sweep.models[model.slot]) add(part, transform);
  }
  return core::done();
}

core::Status addMirroredCarDraws(CommandStream& stream, const Scene& scene, const view::ViewFacts& drawn, const MenuFloorFrame& floor) {
  for (const MenuMirroredCar& mirrored : floor.mirrored) {
    if (mirrored.slot >= drawn.carCount || !drawn.cars[mirrored.slot].visible) continue;   // `visible`, not `carDrawn`: a menu's car is never side-hidden
    view::CarFacts car = drawn.cars[mirrored.slot];
    car.light = mirrored.light;   // the map stays: the game's environment run covers the mirrored car too (Fukami's capture of the list, docs/status/k8/playtest-3-sheen.md)
    if (auto s = addCar(stream, scene, drawn.camera, car, car, mirrored.slot, true); !s.ok()) return s;
  }
  return core::done();
}

}  // namespace kamata::render::detail
