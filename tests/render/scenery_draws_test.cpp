// The scenery objects in the frontend (docs/behaviour/scenery-objects.md 6): the scene's parts and pictures made from the assets (`detail::addScenery`) and the draws a frame makes from the facts
// (`detail::addSceneryDraws`): the two passes, the order, the transforms with their motion, the constants of each part (its light, the sky as the map, the environment matrix of its own place) and the refusals.
// Made-up data only; the real parts are lifted from the disc and compared with the original's capture by `tools/study/scenery_compare.py`.
#include <cmath>
#include <cstdio>

#include "assets/render_assets.h"
#include "check.h"
#include "core/rotation.h"
#include "render/frontend/command_stream.h"
#include "render/frontend/detail/draw_builders.h"
#include "render/frontend/detail/scene_builder.h"
#include "render/frontend/detail/scene_parts.h"
#include "render/frontend/pass_behaviour.h"
#include "render/frontend/prepare_scene.h"

using namespace kamata;
using namespace kamata::render;
namespace geo = kamata::assets::geometry;

namespace {

constexpr geo::TextureKey kKey = {0x1A80, 8, geo::TexelFormat::Indexed4, 9, 10, 0x1E80, geo::PaletteFormat::Rgba32, false, 0};

geo::CarVertex vertex(float x, float y, float z) {
  geo::CarVertex v{};
  v.position[0] = x;
  v.position[1] = y;
  v.position[2] = z;
  v.colour[0] = v.colour[1] = v.colour[2] = v.colour[3] = 1.0f;
  return v;
}

// A part of triangles, one range for each block type given: the ranges are three indices each, the first (type 4) textured with `kKey` and fogged, the others untextured.
geo::CarPart partOf(std::initializer_list<std::uint8_t> blockTypes) {
  geo::CarPart part;
  for (int i = 0; i < 3 * static_cast<int>(blockTypes.size()); ++i) part.mesh.vertices.push_back(vertex(static_cast<float>(i), 1.0f, 0.0f));
  std::uint32_t first = 0;
  for (const std::uint8_t type : blockTypes) {
    geo::CarRange range;
    range.blockType = type;
    range.draw.firstIndex = first;
    range.draw.indexCount = 3;
    range.draw.material.primitive.textured = type == 4;
    range.draw.material.primitive.fogged = type == 4;
    if (type == 4) range.draw.material.texture = kKey;
    for (std::uint32_t k = 0; k < 3; ++k) part.mesh.indices.push_back(first + k);
    part.mesh.ranges.push_back(range);
    first += 3;
  }
  return part;
}

assets::RenderTexture pictureOf(std::uint32_t texel) {
  assets::RenderTexture texture;
  texture.width = texture.height = 1;
  texture.levels.push_back({texel});
  return texture;
}

assets::RenderScenery sceneryOf() {
  assets::RenderScenery scenery;
  scenery.parts = {partOf({4, 6}), partOf({1}), partOf({4}), partOf({1})};
  assets::RenderSceneryType helicopter;   // type 0: two parts, drawn again with the environment pass
  helicopter.type = 0;
  helicopter.firstPart = 0;
  helicopter.parts = 2;
  helicopter.environment = true;
  helicopter.textures.add(kKey, pictureOf(0xFF0000FFu));
  assets::RenderSceneryType bird;   // type 2: one part, no environment pass
  bird.type = 2;
  bird.firstPart = 2;
  bird.parts = 1;
  bird.environment = false;
  bird.textures.add(kKey, pictureOf(0xFF00FF00u));
  scenery.types = {helicopter, bird};
  return scenery;
}

core::Mat4 placed(float x, float y, float z) {
  core::Mat4 m = core::identity();
  m.row[3] = {x, y, z, 1.0f};
  return m;
}

view::ViewFacts factsOf() {
  view::ViewFacts facts;
  facts.camera.pose = core::identity();
  facts.scenery.count = 2;
  view::SceneryObjectFacts& first = facts.scenery.objects[0];
  first.slot = 3;
  first.type = 0;
  first.partCount = 2;
  first.generation = 4;
  first.light.count = 1;
  first.light.directional[0] = {{0.0f, 1.0f, 0.0f, 0.0f}, {0.25f, 0.5f, 0.75f}};
  first.light.ambient = {0.1f, 0.2f, 0.3f};
  first.parts[0] = placed(0.0f, 0.0f, 100.0f);
  first.parts[1] = placed(5.0f, 0.0f, 100.0f);
  view::SceneryObjectFacts& second = facts.scenery.objects[1];
  second.slot = 5;
  second.type = 2;
  second.partCount = 1;
  second.generation = 1;
  second.parts[0] = placed(0.0f, 0.0f, 300.0f);
  return facts;
}

Scene sceneOf(const assets::RenderScenery& scenery) {
  detail::SceneBuilder builder;
  CHECK(detail::addScenery(builder, scenery).ok());
  Scene scene = builder.take();
  scene.reflection.sky = TextureId{7};
  return scene;
}

const std::vector<Draw>& draws(const CommandStream& stream, PassKind pass) { return stream.draws[static_cast<std::size_t>(pass)]; }

void sceneHoldsTheParts() {
  const Scene scene = sceneOf(sceneryOf());
  CHECK(scene.scenery.types.size() == 0x14 && scene.scenery.types[0].present && scene.scenery.types[2].present && !scene.scenery.types[1].present);
  const SceneSceneryType& helicopter = scene.scenery.types[0];
  CHECK(helicopter.parts.size() == 2 && scene.scenery.types[2].parts.size() == 1);
  CHECK(helicopter.parts[0].draws.items.size() == 2 && helicopter.parts[0].environment.items.size() == 1);   // the type 6 range draws again; the type 4 one does not
  CHECK(helicopter.parts[1].draws.items.size() == 1 && helicopter.parts[1].environment.items.empty());       // a block of type 1 has no normal to reflect
  CHECK(scene.scenery.types[2].parts[0].environment.items.empty());                                          // a type with no environment pass draws none
  CHECK(scene.textures.size() == 2);                                                                         // each type has its own picture
  const Material& base = scene.materials[static_cast<std::size_t>(helicopter.parts[0].draws.items[0].material)];
  CHECK(base.texture == TextureId{0} && base.fogged && base.lit && !base.state.output.blend.enabled && !base.state.output.alphaTest.enabled);   // ALPHA 0x64 with the fixed 0x80 is no blend; TEST 0x51003 always passes
  CHECK(scene.materials[static_cast<std::size_t>(scene.scenery.types[2].parts[0].draws.items[0].material)].texture == TextureId{1});
  const Material& environment = scene.materials[static_cast<std::size_t>(helicopter.parts[0].environment.items[0].material)];
  CHECK(!environment.fogged && environment.state.output.blend.enabled && environment.state.output.blend.factor == BlendFactor::Fixed && environment.state.output.blend.fixed == 0x80);   // ALPHA 0x68: Cs + Cd
  CHECK(environment.state.output.alphaTest.enabled && environment.state.output.alphaTest.compare == Compare::Never && environment.state.output.alphaTest.onFail == AlphaFail::ColourOnly);   // TEST 0x51001
  CHECK(environment.frontOnly);                                                                                                                                             // a block of type 6 reflects only toward the map
}

void sceneRefuses() {
  {
    assets::RenderScenery bad = sceneryOf();
    bad.types[0].type = 0x14;
    detail::SceneBuilder builder;
    CHECK(!detail::addScenery(builder, bad).ok());   // the game's types are 0 to 0x13
  }
  {
    assets::RenderScenery bad = sceneryOf();
    bad.types[0].firstPart = 3;
    detail::SceneBuilder builder;
    CHECK(!detail::addScenery(builder, bad).ok());   // parts 3 and 4 of a set of 4
  }
  {
    assets::RenderScenery bad = sceneryOf();
    bad.types[1].textures = {};
    detail::SceneBuilder builder;
    const auto made = detail::addScenery(builder, bad);
    CHECK(!made.ok() && made.error.find("lack") != std::string::npos);   // a range names a key the type's pictures do not hold
  }
}

void framesDrawTheObjects() {
  const Scene scene = sceneOf(sceneryOf());
  const view::ViewFacts facts = factsOf();
  CommandStream stream;
  stream.frame.lightCount = 2;
  CHECK(detail::addSceneryDraws(stream, scene, facts, nullptr).ok());
  const std::vector<Draw>& base = draws(stream, PassKind::SceneObjects);
  const std::vector<Draw>& environment = draws(stream, PassKind::SceneObjectEnvironment);
  CHECK(base.size() == 4 && environment.size() == 1);   // the helicopter's first part (two items) and second, the bird's one; the first part's one environment item
  CHECK(stream.transforms.size() == 3 && stream.constants.size() == 3);   // a transform and the constants for each part
  if (base.size() != 4 || environment.size() != 1 || stream.constants.size() != 3) return;
  CHECK(base[0].transform == 0 && base[1].transform == 0 && base[2].transform == 1 && base[3].transform == 2);   // in the facts' order, part after part
  CHECK(base[0].constants == 0 && base[1].constants == 0 && base[2].constants == 1 && base[3].constants == 2);
  CHECK(base[0].mesh == scene.scenery.types[0].parts[0].draws.mesh && base[3].mesh == scene.scenery.types[2].parts[0].draws.mesh);
  CHECK(base[0].tint.x == 1.0f && base[0].tint.w == 1.0f);   // untinted: a scenery object takes no colour from a car's table
  CHECK(environment[0].transform == 0 && environment[0].constants == 0 && environment[0].mesh == base[0].mesh);
  CHECK(stream.transforms[1].world.row[3].x == 5.0f && stream.transforms[2].world.row[3].z == 300.0f);
  CHECK(stream.transforms[0].previousWorld.row[3].z == 100.0f);   // no earlier facts: the motion is none

  // The constants of a part: the object's light (the frame's for the bird, which carries none), the sky picture alone as the map, and the environment matrix made from the part's own place.
  const LitConstants& first = stream.constants[0];
  CHECK(first.lightCount == 1 && first.lightColour[0].y == 0.5f && first.ambient.z == 0.3f);
  CHECK(stream.constants[2].lightCount == 2);
  for (const LitConstants& constants : stream.constants) {
    CHECK(constants.mode == kSceneryEnvironmentMode && constants.skyTexture == 7 && constants.map.y == 1.0f && constants.decal == 0);
    CHECK(std::fabs(constants.row1.z - 1.0f) < 1e-6f && std::fabs(constants.row0.z) < 1e-6f);   // a part straight ahead of the camera: M610 is a quarter turn about x
  }
  {
    view::ViewFacts aside = facts;   // the part's own place turns the matrix: far to the camera's right, the yaw is a quarter turn
    aside.scenery.objects[1].parts[0] = placed(300.0f, 0.0f, 0.001f);
    CommandStream sideways;
    CHECK(detail::addSceneryDraws(sideways, scene, aside, nullptr).ok());
    CHECK(sideways.constants[2].row0.x != stream.constants[2].row0.x || sideways.constants[2].row0.y != stream.constants[2].row0.y || sideways.constants[2].row0.z != stream.constants[2].row0.z);
  }

  // The motion: an object that was in the last frame with the same generation has its matrices there as the last frame's; another generation has none.
  view::ViewFacts earlier = facts;
  earlier.scenery.objects[0].parts[1] = placed(4.0f, 0.0f, 100.0f);
  earlier.scenery.objects[1].generation = 2;
  CommandStream moving;
  CHECK(detail::addSceneryDraws(moving, scene, facts, &earlier).ok());
  CHECK(moving.transforms[1].previousWorld.row[3].x == 4.0f && moving.transforms[1].world.row[3].x == 5.0f);
  CHECK(moving.transforms[2].previousWorld.row[3].z == moving.transforms[2].world.row[3].z);
}

void framesRefuse() {
  const Scene scene = sceneOf(sceneryOf());
  view::ViewFacts missing = factsOf();
  missing.scenery.objects[1].type = 7;   // a type the scene does not hold
  CommandStream a;
  CHECK(!detail::addSceneryDraws(a, scene, missing, nullptr).ok());
  view::ViewFacts parts = factsOf();
  parts.scenery.objects[0].partCount = 1;   // the scene's type draws two
  CommandStream b;
  CHECK(!detail::addSceneryDraws(b, scene, parts, nullptr).ok());
  view::ViewFacts none = factsOf();
  none.scenery.count = 0;
  CommandStream c;
  CHECK(detail::addSceneryDraws(c, scene, none, nullptr).ok() && draws(c, PassKind::SceneObjects).empty() && c.constants.empty());
}

void passesFollowTheGame() {
  // The scenery objects go before the cars and their environment pass after the cars' own, before the light trails (observed in the original's capture, docs/behaviour/scenery-objects.md 6).
  static_assert(PassKind::Props < PassKind::SceneObjects && PassKind::SceneObjects < PassKind::CarBodies && PassKind::CarEnvironment < PassKind::SceneObjectEnvironment && PassKind::SceneObjectEnvironment < PassKind::LightTrails);
  CHECK(kPassInfo[static_cast<std::size_t>(PassKind::SceneObjects)].shading == PassShading::Car && kPassInfo[static_cast<std::size_t>(PassKind::SceneObjects)].readsLitConstants);
  CHECK(kPassInfo[static_cast<std::size_t>(PassKind::SceneObjectEnvironment)].shading == PassShading::Reflection && kPassInfo[static_cast<std::size_t>(PassKind::SceneObjectEnvironment)].readsLitConstants);
}

// The car select's engines (K8 R1 part 4): `prepareScene` holds each engine's parts and pictures after the scenery's (each part's range finds its picture), the scene's hash moves only with engines, and
// `addMenuModelDraws` draws every part of the engine at the frame's one matrix with the frame's one light, in the scenery's base pass, and its blocks of types 6 to 9 again in the scenery's environment pass with the menus'
// engines' map and the menus' matrix (docs/formats/MENU_REFLECTION.md), refusing a slot the scene lacks and a scene without the menus' maps.
void menuEnginesInTheScene() {
  assets::RenderAssets none;
  none.smoke.mask = none.smoke.layerOne = none.smoke.layerTwo = assets::RenderTexture{1, 1, {{0u}}};
  none.reflection.sky = none.smoke.mask;
  none.reflection.strips.fill(none.smoke.mask);
  const auto plain = prepareScene(none);
  CHECK(plain.ok() && plain.value.menus.models.empty() && !plain.value.reflection.hasMenu);
  assets::RenderMenuModel engine;
  engine.parts = {partOf({4, 6}), partOf({4})};
  engine.parts[0].reflectionStrength = 0x40;
  engine.textures.add(kKey, pictureOf(0xFF0000FFu));
  {   // a model whose host named no base state is refused, with its slot
    assets::RenderAssets unset = none;
    unset.menuModels = {engine};
    unset.menuReflection = {pictureOf(0xFF111111u), pictureOf(0xFF222222u)};
    const auto refused = prepareScene(unset);
    CHECK(!refused.ok() && refused.error.find("menu model 0") != std::string::npos);
  }
  engine.base = assets::MenuModelBase::Blended;
  assets::RenderAssets with = none;
  with.menuModels = {engine, engine};
  with.menuReflection = {pictureOf(0xFF111111u), pictureOf(0xFF222222u)};
  assets::RenderAssets single = with;
  single.menuModels = {engine};
  assets::RenderAssets mapless = with;
  mapless.menuReflection = {};
  const auto made = prepareScene(with);
  const auto alone = prepareScene(single);
  CHECK(made.ok() && alone.ok());
  if (!plain.ok() || !made.ok() || !alone.ok()) return;
  const Scene& scene = made.value;
  CHECK(scene.menus.models.size() == 2 && scene.menus.models[0].parts.size() == 2 && scene.menus.models[1].parts.size() == 2);
  CHECK(scene.menus.models[0].parts[0].draws.items.size() == 2 && scene.menus.models[0].parts[1].draws.items.size() == 1);
  CHECK(scene.textures.size() == plain.value.textures.size() + 4);   // each engine has its own picture, and the menus' two maps
  CHECK(scene.reflection.hasMenu && scene.reflection.menuCar != scene.reflection.menuEngine && scene.textures[static_cast<std::size_t>(scene.reflection.menuEngine)].levels[0].texels[0] == 0xFF222222u);
  CHECK(scene.menus.models[0].parts[0].environment.items.size() == 1 && scene.menus.models[0].parts[1].environment.items.empty());   // the type 6 block alone
  if (!scene.menus.models[0].parts[0].environment.items.empty()) {   // added with the part's strength (its part set word's top byte) as the fixed alpha
    const BlendState& blend = scene.materials[static_cast<std::size_t>(scene.menus.models[0].parts[0].environment.items[0].material)].state.output.blend;
    CHECK(blend.enabled && blend.factor == BlendFactor::Fixed && blend.fixed == 0x40 && blend.a == BlendTerm::Source && blend.b == BlendTerm::Zero && blend.d == BlendTerm::Destination);
  }
  {   // the base draw takes the state its host chose: `Blended` the menus' (source over, the race's test), `Replace` the scenery's (no blend, the test always passing)
    const auto baseState = [](const Scene& s, std::size_t slot) { return s.materials[static_cast<std::size_t>(s.menus.models[slot].parts[0].draws.items[0].material)].state.output; };
    const OutputState blended = baseState(scene, 0);
    CHECK(blended.blend == behaviour::kSourceOver && blended.alphaTest == behaviour::kRaceTest);
    assets::RenderAssets replaced = with;
    replaced.menuModels[1].base = assets::MenuModelBase::Replace;
    const auto made1 = prepareScene(replaced);
    CHECK(made1.ok());
    if (made1.ok()) {
      const OutputState replace = baseState(made1.value, 1);
      CHECK(!replace.blend.enabled && replace.alphaTest == behaviour::kSceneryBaseTest && baseState(made1.value, 0).blend == behaviour::kSourceOver);
      CHECK(hashScene(made1.value) != hashScene(scene));
    }
  }
  {
    assets::RenderAssets dull = with;   // a strength of 0 draws nothing again
    dull.menuModels[0].parts[0].reflectionStrength = 0;
    const auto made0 = prepareScene(dull);
    CHECK(made0.ok() && made0.value.menus.models[0].parts[0].environment.items.empty());
  }
  const auto pictureOfPart = [&](std::size_t slot, std::size_t part) { return scene.materials[static_cast<std::size_t>(scene.menus.models[slot].parts[part].draws.items[0].material)].texture; };
  CHECK(pictureOfPart(0, 0) == pictureOfPart(0, 1) && pictureOfPart(0, 0) != pictureOfPart(1, 0));
  CHECK(hashScene(scene) != hashScene(plain.value) && hashScene(alone.value) != hashScene(plain.value) && hashScene(alone.value) != hashScene(scene));   // the hash moves with the engines and their count

  view::CameraFacts camera;
  camera.pose = core::identity();
  MenuFloorFrame floor;
  floor.models.resize(1);
  floor.models[0].slot = 1;
  floor.models[0].world = placed(1.0f, 2.0f, 30.0f);
  floor.models[0].light.count = 1;
  floor.models[0].light.ambient = {0.1f, 0.2f, 0.3f};
  CommandStream stream;
  CHECK(detail::addMenuModelDraws(stream, scene, camera, floor).ok());
  const std::vector<Draw>& base = draws(stream, PassKind::SceneObjects);
  CHECK(base.size() == 3 && stream.transforms.size() == 1 && stream.constants.size() == 1);   // one matrix and one light for the engine's three ranges
  if (base.size() != 3 || stream.constants.empty()) return;
  CHECK(base[0].transform == 0 && base[1].transform == 0 && base[2].transform == 0 && base[0].constants == 0 && base[2].constants == 0);
  CHECK(base[0].mesh == scene.menus.models[1].parts[0].draws.mesh && base[2].mesh == scene.menus.models[1].parts[1].draws.mesh);
  CHECK(stream.transforms[0].world.row[3].z == 30.0f && stream.constants[0].ambient.z == 0.3f);
  const std::vector<Draw>& environment = draws(stream, PassKind::SceneObjectEnvironment);
  CHECK(environment.size() == 1 && environment[0].transform == 0 && environment[0].mesh == scene.menus.models[1].parts[0].environment.mesh);
  // The map is the engines' picture, read as it is; the matrix is the view matrix alone (`0x2227A0`): with the identity camera the identity, whatever the engine's place (off the camera's axis here, at (1, 2, 30)).
  const LitConstants& c = stream.constants[0];
  CHECK(c.mode == kSceneryEnvironmentMode && c.skyTexture == static_cast<std::uint32_t>(scene.reflection.menuEngine) && c.map.y == 1.0f);
  CHECK(c.row0.x == 1.0f && c.row0.y == 0.0f && c.row0.z == 0.0f && c.row1.y == 1.0f && c.row1.x == 0.0f && c.row1.z == 0.0f && c.row2.z == 1.0f && c.row2.x == 0.0f && c.row2.y == 0.0f);
  {
    view::CameraFacts turned;   // a camera turned about y: the rows are its rotation transposed (world to camera)
    turned.pose = core::rotateRows(core::rotationY(0.5f), core::identity());
    CommandStream s;
    CHECK(detail::addMenuModelDraws(s, scene, turned, floor).ok() && !s.constants.empty());
    if (!s.constants.empty()) CHECK(s.constants[0].row0.z == turned.pose.row[2].x && s.constants[0].row2.x == turned.pose.row[0].z);
    // The engine turned as the game turns it (about y by -pi/2): the rows are still the view's, because they act on the world-space normal (the model's rotation is in the normal already).
    MenuFloorFrame rotated = floor;
    rotated.models[0].world = core::rotateRows(core::rotationY(-1.5708f), placed(1.0f, 2.0f, 30.0f));
    CommandStream r;
    CHECK(detail::addMenuModelDraws(r, scene, turned, rotated).ok() && !r.constants.empty());
    if (!r.constants.empty() && !s.constants.empty()) CHECK(r.constants[0].row0.x == s.constants[0].row0.x && r.constants[0].row0.z == s.constants[0].row0.z && r.constants[0].row2.z == s.constants[0].row2.z);
  }
  {
    // Playtest 4: an award (a trophy or a medal) is the same draw with the awards' map (entry 748): refused while the scene has none, read when it has.
    MenuFloorFrame award = floor;
    award.models[0].map = MenuModelMap::Award;
    CommandStream refusedAward;
    CHECK(!scene.reflection.hasMenuAward && !detail::addMenuModelDraws(refusedAward, scene, camera, award).ok());
    assets::RenderAssets awarded = with;
    awarded.menuReflection.award = pictureOf(0xFF333333u);
    const auto withAward = prepareScene(awarded);
    CHECK(withAward.ok());
    if (withAward.ok()) {
      const Scene& a = withAward.value;
      CHECK(a.reflection.hasMenuAward && a.textures[static_cast<std::size_t>(a.reflection.menuAward)].levels[0].texels[0] == 0xFF333333u && hashScene(a) != hashScene(scene));
      CommandStream drawnAward, drawnEngine;
      CHECK(detail::addMenuModelDraws(drawnAward, a, camera, award).ok() && detail::addMenuModelDraws(drawnEngine, a, camera, floor).ok());
      if (!drawnAward.constants.empty() && !drawnEngine.constants.empty()) {
        CHECK(drawnAward.constants[0].skyTexture == static_cast<std::uint32_t>(a.reflection.menuAward));
        CHECK(drawnEngine.constants[0].skyTexture == static_cast<std::uint32_t>(a.reflection.menuEngine));
      }
    }
  }
  const auto maplessScene = prepareScene(mapless);
  CommandStream noMap;
  CHECK(maplessScene.ok() && !detail::addMenuModelDraws(noMap, maplessScene.value, camera, floor).ok());   // an engine needs the menus' maps

  CommandStream nothing;
  CHECK(detail::addMenuModelDraws(nothing, scene, camera, MenuFloorFrame{}).ok() && draws(nothing, PassKind::SceneObjects).empty() && nothing.constants.empty());
  floor.models[0].slot = 2;   // the scene holds two
  CommandStream refused;
  CHECK(!detail::addMenuModelDraws(refused, scene, camera, floor).ok());
  assets::RenderAssets lacking = with;
  lacking.menuModels[1].textures = {};   // a range names a key the engine's pictures do not hold
  CHECK(!prepareScene(lacking).ok());
}

}  // namespace

// One suite of a merged test executable: its runner's main calls it (tests/suite_runner.h).
int runSceneryDrawsUnit() {
  sceneHoldsTheParts();
  sceneRefuses();
  framesDrawTheObjects();
  framesRefuse();
  passesFollowTheGame();
  menuEnginesInTheScene();
  if (g_failures == 0) std::printf("scenery draws tests passed\n");
  return g_failures == 0 ? 0 : 1;
}
