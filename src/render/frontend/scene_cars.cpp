#include <algorithm>
#include <cassert>
#include <cmath>
#include <map>
#include <optional>
#include <string>

#include "assets/geometry/car_draw_parts.h"
#include "render/frontend/detail/car_environment.h"
#include "render/frontend/detail/part_meshes.h"
#include "render/frontend/detail/scene_parts.h"
#include "render/frontend/detail/shadow_world.h"

namespace kamata::render::detail {

namespace {

namespace geo = assets::geometry;

// A pseudo-angle of (x, z) about a centre that grows with the angle and uses only + - * / (so every compiler orders the points alike): 0 to 4.
float pseudoAngle(float x, float z) {
  const float p = x / ((x < 0.0f ? 0.0f - x : x) + (z < 0.0f ? 0.0f - z : z) + 1e-20f);
  return z < 0.0f ? 3.0f + p : 1.0f - p;
}

// The volume of the shadow: each footprint piece is a prism, its points sorted around their centre (the stored order is not a strip order) as the cap at y = 0 and the same points
// `kShadowExtrusion` lower as the end, closed by one wall per edge. Every triangle winds outward (the cap's normal points to -y, up), so that a pass can count the faces that face the
// camera and the ones that face away.
SceneMesh shadowMesh(const std::vector<geo::ShadowPiece>& pieces) {
  SceneMesh mesh;
  for (const geo::ShadowPiece& piece : pieces) {
    if (piece.points.size() < 3) continue;
    float cx = 0.0f, cz = 0.0f;
    for (const auto& p : piece.points) {
      cx += p[0];
      cz += p[2];
    }
    cx /= static_cast<float>(piece.points.size());
    cz /= static_cast<float>(piece.points.size());
    std::vector<std::size_t> order(piece.points.size());
    for (std::size_t i = 0; i < order.size(); ++i) order[i] = i;
    std::stable_sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) {
      return pseudoAngle(piece.points[a][0] - cx, piece.points[a][2] - cz) < pseudoAngle(piece.points[b][0] - cx, piece.points[b][2] - cz);
    });
    const auto count = static_cast<std::uint32_t>(order.size());
    const auto cap = static_cast<std::uint32_t>(mesh.vertices.size());  // the cap's vertices, then the end's: vertex i of the end is cap + count + i
    for (const float y : {0.0f, kShadowExtrusion}) {
      for (const std::size_t i : order) {
        SceneVertex vertex;
        vertex.position[0] = piece.points[i][0];
        vertex.position[1] = y;
        vertex.position[2] = piece.points[i][2];
        mesh.vertices.push_back(vertex);
      }
    }
    const auto triangle = [&](std::uint32_t a, std::uint32_t b, std::uint32_t c) { mesh.indices.insert(mesh.indices.end(), {a, b, c}); };
    for (std::uint32_t k = 2; k < count; ++k) {
      triangle(cap, cap + k - 1, cap + k);                              // the cap faces up (-y)
      triangle(cap + count, cap + count + k, cap + count + k - 1);      // the end faces down
    }
    for (std::uint32_t i = 0; i < count; ++i) {
      const std::uint32_t j = (i + 1) % count;
      triangle(cap + i, cap + count + i, cap + j);
      triangle(cap + j, cap + count + i, cap + count + j);
    }
  }
  return mesh;
}

// How far the model's first wheel part reaches from the wheel's axle (the wheel spins about x): the road is this far below the wheel's centre.
float wheelRadiusOf(const geo::CarModel& model) {
  float radius = 0.0f;
  if (model.wheels.empty()) return radius;
  for (const geo::CarVertex& v : model.wheels[0].mesh.vertices) radius = std::max(radius, std::sqrt(v.position[1] * v.position[1] + v.position[2] * v.position[2]));
  return radius;
}

// The meshes of one model, made once and used by every car of it: a mesh per part of both sets, and the shadow volume's.
struct ModelMeshes {
  std::vector<MeshId> body;
  std::vector<MeshId> wheels;
  MeshDraws shadow;
  float wheelRadius = 0.0f;
};

ModelMeshes addModel(SceneBuilder& builder, const geo::CarModel& model, MaterialId shadowMaterial) {
  ModelMeshes out;
  for (const geo::CarPart& part : model.body) out.body.push_back(addPartMesh(builder, part));
  for (const geo::CarPart& part : model.wheels) out.wheels.push_back(addPartMesh(builder, part));
  SceneMesh volume = shadowMesh(model.shadow);
  const auto count = static_cast<std::uint32_t>(volume.indices.size());
  out.shadow.mesh = builder.addMesh(std::move(volume));
  out.shadow.items.push_back({0, count, shadowMaterial});
  out.wheelRadius = wheelRadiusOf(model);
  return out;
}

// Where a part goes: its frame and the index in it (the wheel, or the hinge), and whether it is a wheel's tyre or hub face (the frame chooses between them) or the environment piece (the frame draws it
// for a car with a reflection map).
struct CarPlace {
  CarFrame frame = CarFrame::Car;
  std::uint8_t frameIndex = 0;
  SceneCarPartKind kind = SceneCarPartKind::Plain;
};

static_assert(kCarHinges == assets::kCarExtraPiecesMost, "a scene car has room for every hinged piece a model can have");

CarHingeTurn hingeTurnOf(assets::CarExtraTurn turn) {
  switch (turn) {
    case assets::CarExtraTurn::Lamp: return CarHingeTurn::Lamp;
    case assets::CarExtraTurn::Steering: return CarHingeTurn::Steering;
  }
  assert(false && "a turn the switch lacks");
  return CarHingeTurn::Lamp;
}

// Where an extra piece goes: at its hinge. A piece the game sends with no matrix set for it (model 17's second, sent right after the steering piece) is drawn with the matrix last set,
// the nearest hinge before it hinge (the oracle's builder starts from the steering piece's matrix for it: docs/behaviour/car-draw-passes.md 10.5, D963). Without a hinge before it the piece stays in the car's frame.
CarPlace extraPiecePlace(unsigned number, const std::array<SceneCarHinge, kCarHinges>& hinges) {
  for (unsigned hinge = std::min<unsigned>(number + 1, static_cast<unsigned>(hinges.size())); hinge-- > 0;) {
    if (hinges[hinge].present) return CarPlace{CarFrame::ExtraPiece, static_cast<std::uint8_t>(hinge)};
  }
  return CarPlace{CarFrame::Car, 0};
}

CarPlace placeOf(const assets::CarDrawnPart& drawn, const std::array<SceneCarHinge, kCarHinges>& hinges) {
  const auto index = static_cast<std::uint8_t>(drawn.frameIndex);
  switch (drawn.role) {
    case assets::CarPartRole::SpinningWheel: return CarPlace{CarFrame::SpinningWheel, index, SceneCarPartKind::Wheel};
    case assets::CarPartRole::HubFace: return CarPlace{CarFrame::SpinningWheel, index, SceneCarPartKind::HubFace};
    case assets::CarPartRole::FixedPiece: return CarPlace{CarFrame::FixedWheel, index};
    case assets::CarPartRole::ExtraPiece: return extraPiecePlace(drawn.frameIndex, hinges);
    case assets::CarPartRole::Shell:
    case assets::CarPartRole::Underbody: return CarPlace{CarFrame::Car, 0};
    case assets::CarPartRole::EnvironmentPiece: return CarPlace{CarFrame::Car, 0, SceneCarPartKind::EnvironmentPiece};
  }
  assert(false && "a role the switch lacks");
  return CarPlace{};
}

std::string describe(std::size_t carIndex, const assets::RenderCar& car, unsigned level, const assets::CarDrawnPart& drawn) {
  return "car " + std::to_string(carIndex) + " (model " + std::to_string(car.model) + ") at level " + std::to_string(level) + ": part " + std::to_string(drawn.part) + " of the " +
         (drawn.set == assets::CarPartSet::Body ? "body" : "wheel") + " set";
}

// The scene's texture of each range of `part` for this car at this level: the pool's texture the car's state of the part holds for the range's key (resolved once here, never
// per frame), or none for an untextured range. Fails for a key the state lacks.
core::Outcome<std::vector<TextureId>> resolveTextures(const assets::RenderCar& car, unsigned level, const assets::CarDrawnPart& drawn, const geo::CarPart& part, std::size_t firstCarTexture,
                                                      const std::string& where) {
  using Result = core::Outcome<std::vector<TextureId>>;
  std::vector<TextureId> textures;
  for (const geo::CarRange& range : part.mesh.ranges) {
    if (!range.draw.material.primitive.textured) {
      textures.push_back(kNoTexture);
      continue;
    }
    const geo::TextureKey& key = range.draw.material.texture;
    const std::optional<std::uint32_t> pool = assets::carTextureIndex(car, level, drawn.chainsPlayed, key);
    if (!pool) return Result::failure(where + " names a texture (texels at block " + std::to_string(key.base) + ") that its draw's state of the texture cache (" + std::to_string(drawn.chainsPlayed) + " chains played) does not hold");
    textures.push_back(TextureId{static_cast<std::uint32_t>(firstCarTexture + *pool)});
  }
  return Result::success(std::move(textures));
}

// The pass of the scene a listing's own draws go to: the window glass proper has its own.
SceneCarPartPass scenePassOf(const assets::CarDrawnPart& drawn) { return drawn.glassProper ? SceneCarPartPass::Glass : SceneCarPartPass::Bodies; }

// The pass a listing is drawn in (assets/texture/car_lod_rule.h).
ModelPass passOf(assets::CarDrawPass pass) {
  switch (pass) {
    case assets::CarDrawPass::Ordinary: return ModelPass::Ordinary;
    case assets::CarDrawPass::Colour: return ModelPass::Colour;
    case assets::CarDrawPass::AlphaOnly: return ModelPass::AlphaOnly;
  }
  return ModelPass::Ordinary;
}

// One level of a car: every part the game can send is checked (the model has it, its textures resolve), the ones that are drawn are made.
core::Status addLevel(SceneBuilder& builder, const assets::RenderAssets& assets, std::size_t index, unsigned level, const ModelMeshes& meshes, std::size_t firstCarTexture, SceneCar& out) {
  const assets::RenderCar& car = assets.cars[index];
  const geo::CarModel& geometry = assets.carModels.at(car.model);
  const std::vector<assets::CarDrawnPart> listed = assets::carDrawnParts(assets.carLod, static_cast<unsigned>(car.model), level);
  for (std::size_t at = 0; at < listed.size(); ++at) {
    const assets::CarDrawnPart& drawn = listed[at];
    const bool body = drawn.set == assets::CarPartSet::Body;
    // A placement the list names twice (the shell and the extras, and each wheel at levels with two hub-face chains: the game's buffer is called twice; a part shared by two wheels is two placements) is built once, so its environment
    // pass is drawn once (the capture's field 4806 holds each part's environment strips once, and one layer of the reflection explains the oracle's pixels): with the last listing.
    const bool lastListing = std::none_of(listed.begin() + static_cast<std::ptrdiff_t>(at) + 1, listed.end(), [&](const assets::CarDrawnPart& later) { return later.set == drawn.set && later.part == drawn.part && later.frameIndex == drawn.frameIndex; });
    const std::vector<geo::CarPart>& parts = body ? geometry.body : geometry.wheels;
    const std::string where = describe(index, car, level, drawn);
    if (drawn.part >= parts.size()) return core::failed(where + ", which the model lacks (it has " + std::to_string(parts.size()) + ")");
    const auto textures = resolveTextures(car, level, drawn, parts[drawn.part], firstCarTexture, where);
    if (!textures.ok()) return core::failed(textures.error);
    const CarPlace place = placeOf(drawn, out.hinges);
    const MeshId mesh = (body ? meshes.body : meshes.wheels)[drawn.part];
    auto base = partDraws(builder, mesh, parts[drawn.part], textures.value, passOf(drawn.pass));
    if (!base.ok()) return core::failed(where + ": " + base.error);
    MeshDraws environment;
    if (lastListing) {
      auto reflected = environmentDraws(builder, mesh, parts[drawn.part], carEnvironmentPass(body, level));
      if (!reflected.ok()) return core::failed(where + ": " + reflected.error);
      environment = std::move(reflected.value);
    }
    out.levels[level].push_back({place.frame, place.frameIndex, std::move(base.value), place.kind, scenePassOf(drawn), std::move(environment)});
  }
  return core::done();
}

// The sweep's parts of one car (`assets::turntableSweepParts`), at their frames. Fails for a part the model's sets lack.
core::Outcome<std::vector<SceneSweepPart>> sweepPartsOf(const geo::CarModel& geometry, std::int32_t model, const ModelMeshes& meshes, const SceneCar& car, MaterialId material) {
  using Result = core::Outcome<std::vector<SceneSweepPart>>;
  std::vector<SceneSweepPart> out;
  for (const assets::CarDrawnPart& swept : assets::turntableSweepParts(static_cast<unsigned>(model))) {
    const bool body = swept.set == assets::CarPartSet::Body;
    const std::vector<geo::CarPart>& parts = body ? geometry.body : geometry.wheels;
    if (swept.part >= parts.size()) return Result::failure("model " + std::to_string(model) + "'s turntable sweep names part " + std::to_string(swept.part) + " of the " + (body ? "body" : "wheel") + " set, which has " + std::to_string(parts.size()));
    const CarPlace place = placeOf(swept, car.hinges);
    out.push_back({place.frame, place.frameIndex, sweepDraws((body ? meshes.body : meshes.wheels)[swept.part], parts[swept.part], material)});
  }
  return Result::success(std::move(out));
}

// The cars' textures after the scene's current ones, in the pool's order; returns the id of the first.
std::size_t appendCarTextures(Scene& scene, const std::vector<assets::RenderTexture>& pool) {
  const std::size_t first = scene.textures.size();
  for (const assets::RenderTexture& texture : pool) scene.textures.push_back(toSceneTexture(texture));
  return first;
}

}  // namespace

std::optional<MaterialId> addTurntableSweepMaterial(SceneBuilder& builder, const assets::RenderAssets& assets) {
  if (assets.turntableSweep.levels.empty()) return std::nullopt;
  Scene& scene = builder.scene();
  scene.menus.sweep.present = true;
  scene.menus.sweep.picture = TextureId{static_cast<std::uint32_t>(scene.textures.size())};
  scene.textures.push_back(toSceneTexture(assets.turntableSweep));
  scene.menus.sweep.material = builder.addMaterial(turntableSweepMaterial(scene.menus.sweep.picture));
  return scene.menus.sweep.material;
}

core::Status addCars(SceneBuilder& builder, const assets::RenderAssets& assets, std::optional<MaterialId> sweep) {
  Scene& scene = builder.scene();
  scene.shadowMaterial = builder.addMaterial(Material{});
  scene.wheelFacing.points = assets.wheelFacing.points;
  const std::size_t firstCarTexture = appendCarTextures(scene, assets.carTextures);
  static_assert(std::tuple_size_v<decltype(scene.reflection.strips)> == assets::kReflectionStripEntries);
  scene.reflection.sky = TextureId{static_cast<std::uint32_t>(scene.textures.size())};
  scene.textures.push_back(toSceneTexture(assets.reflection.sky));
  for (std::size_t mode = 1; mode < assets::kReflectionStripEntries; ++mode) {   // (entry 0 of the game's table is no picture)
    scene.reflection.strips[mode] = TextureId{static_cast<std::uint32_t>(scene.textures.size())};
    scene.textures.push_back(toSceneTexture(assets.reflection.strips[mode]));
  }
  if (!assets.menuReflection.car.levels.empty() || !assets.menuReflection.engine.levels.empty()) {   // a menu set's (the two come together: `addRenderMenuReflection`)
    if (assets.menuReflection.car.levels.empty() || assets.menuReflection.engine.levels.empty()) return core::failed("the menus' reflection maps: one of the cars' and the engines' pictures is missing");
    scene.reflection.hasMenu = true;
    scene.reflection.menuCar = TextureId{static_cast<std::uint32_t>(scene.textures.size())};
    scene.textures.push_back(toSceneTexture(assets.menuReflection.car));
    scene.reflection.menuEngine = TextureId{static_cast<std::uint32_t>(scene.textures.size())};
    scene.textures.push_back(toSceneTexture(assets.menuReflection.engine));
    if (!assets.menuReflection.award.levels.empty()) {   // playtest 4: the trophies' and medals' map
      scene.reflection.hasMenuAward = true;
      scene.reflection.menuAward = TextureId{static_cast<std::uint32_t>(scene.textures.size())};
      scene.textures.push_back(toSceneTexture(assets.menuReflection.award));
    }
  }
  std::map<std::int32_t, ModelMeshes> models;  // the models of the cars, in ascending order
  for (const assets::RenderCar& car : assets.cars) {
    if (car.model < 0 || car.model > 255) return core::failed("a car of the race is model " + std::to_string(car.model) + ", outside 0 to 255 (the view's model number is a byte)");
    if (models.count(car.model) != 0) continue;
    const auto geometry = assets.carModels.find(car.model);
    if (geometry == assets.carModels.end()) return core::failed("a car of the race is model " + std::to_string(car.model) + ", whose geometry the assets do not hold");
    models.emplace(car.model, addModel(builder, geometry->second, scene.shadowMaterial));
  }
  for (std::size_t index = 0; index < assets.cars.size(); ++index) {
    const std::int32_t model = assets.cars[index].model;
    SceneCar car;
    car.model = static_cast<std::uint8_t>(model);
    car.shadow = models.at(model).shadow;
    car.wheelRadius = models.at(model).wheelRadius;
    for (const assets::CarExtraHinge& hinge : assets.carExtraHinges) {
      if (hinge.model == model) car.hinges[hinge.piece] = {true, hingeTurnOf(hinge.turn), hinge.hinge, hinge.hasFixedTurn, hinge.fixedTurn};
    }
    for (const geo::TrailRecord& record : assets.carModels.at(model).trails) car.trails.push_back({record.channel, record.a, record.b, record.colourA, record.colourB});
    for (unsigned level = 0; level < geo::kCarLodLevels; ++level) {
      if (auto s = addLevel(builder, assets, index, level, models.at(model), firstCarTexture, car); !s.ok()) return s;
    }
    if (sweep) {
      auto swept = sweepPartsOf(assets.carModels.at(model), model, models.at(model), car, *sweep);
      if (!swept.ok()) return core::failed(swept.error);
      scene.menus.sweep.cars.push_back(std::move(swept.value));
    }
    scene.cars.push_back(std::move(car));
  }
  return core::done();
}

}  // namespace kamata::render::detail
