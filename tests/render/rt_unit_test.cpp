// The ray-traced world's CPU side (K9 RT1, src/render/frontend/rt_frame.h, src/render/raytrace/rt_instance_list.h), disc-free and with no device: what of a scene is geometry of a structure (the course's opaque
// surfaces, a car's body frames, the props), the frame's instances from the scene's facts in a fixed order (one per object, not per draw; every car, seen or not), the padding up to the structure's capacity, and the
// record's place in the stream's hash (only when on).
#include <cmath>
#include <cstdio>

#include "check.h"
#include "render/frontend/command_stream.h"
#include "render/frontend/rt_frame.h"
#include "render/frontend/texture_filtering.h"
#include "render/frontend/rt_lighting_values.h"
#include "render/frontend/rt_lights.h"
#include "render/frontend/rt_occluder.h"
#include "render/frontend/rt_shadows.h"
#include "render/raytrace/rt_instance_list.h"

using namespace kamata;
using namespace kamata::render;

int g_failures = 0;

namespace {

constexpr MaterialId kSolid{0}, kBillboard{1}, kBlended{2}, kOtherPaint{3};

MeshItem item(std::uint32_t first, MaterialId material) {
  MeshItem i;
  i.firstIndex = first;
  i.indexCount = 3;
  i.material = material;
  return i;
}

MeshDraws draws(std::uint32_t mesh, std::initializer_list<MeshItem> items) {
  MeshDraws d;
  d.mesh = MeshId{mesh};
  d.items = items;
  return d;
}

SceneCarPart part(CarFrame frame, std::uint8_t frameIndex, SceneCarPartKind kind, SceneCarPartPass pass, MeshDraws d) {
  SceneCarPart p;
  p.frame = frame;
  p.frameIndex = frameIndex;
  p.kind = kind;
  p.pass = pass;
  p.draws = std::move(d);
  return p;
}

// A course of two blocks (each: a solid item, a billboard and a blended one), two cars of one model (the body in two parts and a wheel, a hub-face stand-in, an environment piece and a glass part, which are not
// geometry), and a prop part drawn by the kinds 0 (green lamps) only.
Scene sceneOf() {
  Scene scene;
  for (int m = 0; m < 4; ++m) {
    SceneMesh mesh;
    mesh.vertices.resize(12);
    mesh.indices.resize(12);
    scene.meshes.push_back(mesh);
  }
  scene.materials.resize(4);
  scene.materials[1].billboard = true;
  scene.materials[2].state.output.blend.enabled = true;
  for (std::uint32_t b = 0; b < 2; ++b) scene.courseBlocks.push_back({draws(0, {item(b * 6, kSolid), item(b * 6 + 3, kBillboard)}), draws(0, {item(9, kBlended)})});
  for (unsigned c = 0; c < 2; ++c) {
    SceneCar car;
    const MaterialId paint = c == 0 ? kSolid : kOtherPaint;
    auto& level = car.levels[0];
    level.push_back(part(CarFrame::Car, 0, SceneCarPartKind::Plain, SceneCarPartPass::Bodies, draws(1, {item(0, paint)})));
    level.push_back(part(CarFrame::Car, 0, SceneCarPartKind::Plain, SceneCarPartPass::Bodies, draws(1, {item(3, paint)})));
    level.push_back(part(CarFrame::SpinningWheel, 0, SceneCarPartKind::Wheel, SceneCarPartPass::Bodies, draws(2, {item(0, paint)})));
    level.push_back(part(CarFrame::SpinningWheel, 0, SceneCarPartKind::HubFace, SceneCarPartPass::Bodies, draws(2, {item(3, paint)})));
    level.push_back(part(CarFrame::Car, 0, SceneCarPartKind::EnvironmentPiece, SceneCarPartPass::Bodies, draws(2, {item(6, paint)})));
    level.push_back(part(CarFrame::Car, 0, SceneCarPartKind::Plain, SceneCarPartPass::Glass, draws(2, {item(9, paint)})));
    scene.cars.push_back(car);
  }
  scene.props.parts.push_back(draws(3, {item(0, kSolid)}));
  ScenePropPlace green, red;
  green.kind = 0;
  green.pose = core::identity();
  green.pose.row[3] = {5.0f, 6.0f, 7.0f, 1.0f};
  red.kind = 1;
  red.pose = core::identity();
  scene.props.places = {green, red};
  return scene;
}

view::ViewFacts factsOf() {
  view::ViewFacts facts{};
  facts.carCount = 2;
  for (int i = 0; i < 2; ++i) {
    facts.cars[static_cast<std::size_t>(i)].pose = core::identity();
    facts.cars[static_cast<std::size_t>(i)].pose.row[3] = {static_cast<float>(10 * i), 0.0f, 0.0f, 1.0f};
    facts.cars[static_cast<std::size_t>(i)].visible = i == 0;   // the second car is off the screen: it is in the list all the same
  }
  facts.props.greenFade = 1;
  facts.props.redFade = 0;
  return facts;
}

void testTable(const Scene& scene) {
  const RtGeometryTable table = buildRtGeometry(scene, 1);
  // structures: the course, the cars' two frames (shared by both cars of the model), the prop part
  CHECK(table.structures.size() == 4);
  CHECK(table.structures[0].geometries.size() == 2);   // the solid items of the two blocks; the billboard and the blended one are left out
  CHECK(table.variants.size() == 6 && table.rows.size() == 9);
  CHECK(table.variantOf(RtKind::Course, 0, 0, 0).has_value());
  const auto bodyOf0 = table.variantOf(RtKind::Car, 0, 0, 0), bodyOf1 = table.variantOf(RtKind::Car, 1, 0, 0);
  CHECK(bodyOf0 && bodyOf1 && table.variants[*bodyOf0].structure == table.variants[*bodyOf1].structure);   // one structure for the model
  CHECK(table.rows[table.variants[*bodyOf0].firstRow].material == kSolid && table.rows[table.variants[*bodyOf1].firstRow].material == kOtherPaint);   // the car's own paint per variant
  CHECK(table.structures[table.variants[*bodyOf0].structure].geometries.size() == 2);   // the body's two parts are one structure (one instance)
  CHECK(!table.variantOf(RtKind::Car, 0, 5, 0).has_value());   // no hub-face, environment or glass frame of its own
  CHECK(table.variantOf(RtKind::Car, 0, 1, 0).has_value());    // the wheel's frame (slot 1)
  CHECK(table.maxInstances == 1 + 4 + 2);                      // the course, two frames of two cars, two prop places
}

void testInstances(const Scene& scene) {
  const view::ViewFacts facts = factsOf();
  CommandStream made;
  CHECK(addRayTracingInstances(made, scene, facts, RtOptions{true, 1}).ok());
  const RayTracingFrame frame = made.rayTracing;
  CHECK(frame.on && frame.instances.size() == 6);
  const RtKind order[] = {RtKind::Course, RtKind::Car, RtKind::Car, RtKind::Car, RtKind::Car, RtKind::Prop};
  const std::uint16_t objects[] = {0, 0, 0, 1, 1, 0}, parts[] = {0, 0, 1, 0, 1, 0};
  for (std::size_t i = 0; i < frame.instances.size() && i < 6; ++i) CHECK(frame.instances[i].kind == order[i] && frame.instances[i].object == objects[i] && frame.instances[i].part == parts[i]);
  CHECK(frame.instances[3].world.row[3].x == 10.0f);   // the unseen car is placed where its facts put it
  CHECK(frame.instances[5].world.row[3].z == 7.0f);    // the prop's place; the red lamps' place (kind 1, no red fade) is not an instance
  CommandStream againStream;
  CHECK(addRayTracingInstances(againStream, scene, facts, RtOptions{true, 1}).ok());
  const RayTracingFrame again = againStream.rayTracing;
  CHECK(hashCommandStream([&] { CommandStream s; s.rayTracing = frame; return s; }()) == hashCommandStream([&] { CommandStream s; s.rayTracing = again; return s; }()));
  view::ViewFacts bad = facts;
  bad.cars[1].model = 9;
  CommandStream refused;
  CHECK(!addRayTracingInstances(refused, scene, bad, RtOptions{true, 1}).ok());   // a car of another model than the scene's, as the draws refuse it
}

void testFill(const Scene& scene) {
  const RtGeometryTable table = buildRtGeometry(scene, 1);
  CommandStream made;
  CHECK(addRayTracingInstances(made, scene, factsOf(), RtOptions{true, 1}).ok());
  const RayTracingFrame& frame = made.rayTracing;
  const std::vector<std::uint64_t> address = {100, 101, 102, 103};
  std::vector<rhi::AccelInstance> instances(table.maxInstances);
  std::vector<RtInstanceInfo> info(table.maxInstances);
  const RtInstanceFill fill = fillRtInstances(table, address, 100, frame, instances, info);
  CHECK(fill.used == 6 && fill.dropped == 0);
  CHECK((instances[0].idAndMask >> 24) == 1 && (instances[1].idAndMask >> 24) == 2 && (instances[5].idAndMask >> 24) == 4);   // a mask bit per kind
  CHECK(instances[6].idAndMask == 0 && instances[6].blas == 100);                                                           // the padding: mask 0, a valid address
  CHECK(instances[0].blas == 100 && (instances[0].idAndMask & 0xFFFFFFu) == table.variants[*table.variantOf(RtKind::Course, 0, 0, 0)].firstRow);
  CHECK(instances[5].transform[3] == 5.0f && instances[5].transform[7] == 6.0f && instances[5].transform[11] == 7.0f && instances[5].transform[0] == 1.0f);   // the translation is the last column
  CHECK(info[3].kind == 1 && info[3].object == 1 && info[3].part == 0);
  // A turned object: the game's row matrix (a point is a row) becomes the column-vector 3 x 4: the matrix's columns are the rows, its fourth row the last column. The turn takes (1,0,0) to (0,1,0).
  RtInstance turned;
  turned.kind = RtKind::Prop;
  turned.world = {{{0.0f, 1.0f, 0.0f, 0.0f}, {-1.0f, 0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f, 0.0f}, {1.0f, 2.0f, 3.0f, 1.0f}}};
  RayTracingFrame turnedFrame;
  turnedFrame.instances.push_back(turned);
  std::vector<rhi::AccelInstance> one(table.maxInstances);
  std::vector<RtInstanceInfo> oneInfo(table.maxInstances);
  CHECK(fillRtInstances(table, address, 100, turnedFrame, one, oneInfo).used == 1);
  const float expected[12] = {0.0f, -1.0f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, 2.0f, 0.0f, 0.0f, 1.0f, 3.0f};
  CHECK(std::memcmp(one[0].transform, expected, sizeof expected) == 0);
  // The same record twice fills the same bytes.
  std::vector<rhi::AccelInstance> second(table.maxInstances);
  std::vector<RtInstanceInfo> secondInfo(table.maxInstances);
  fillRtInstances(table, address, 100, frame, second, secondInfo);
  CHECK(std::memcmp(instances.data(), second.data(), instances.size() * sizeof(rhi::AccelInstance)) == 0);
}

// The one decision per scene load: on only when asked, with a course and on a device that ray queries; a menu's scene (no course) and a device without the capability degrade to off, the latter with a line.
void testChoice(Scene& scene) {
  Settings asked;
  asked.rayShadows = true;
  const RtChoice on = chooseRayTracing(asked, scene, true);
  CHECK(on.options.enabled && on.options.shadows && !on.options.reflections && on.downgrade == nullptr);
  const RtChoice noCaps = chooseRayTracing(asked, scene, false);
  CHECK(!noCaps.options.enabled && noCaps.downgrade != nullptr);   // the player asked and the device cannot: off, and one line saying why
  Scene menu;   // no course block
  const RtChoice none = chooseRayTracing(asked, menu, true);
  CHECK(!none.options.enabled && none.downgrade == nullptr);       // nothing to trace: off, silently
  CHECK(!chooseRayTracing(Settings{}, scene, true).options.enabled);
  // RT piece S: the ray-traced lighting implies the shadows and is the decision's `rtLighting`; without ray queries it falls back to the game's lighting (no options) with a line; the game's lighting changes nothing.
  Settings lit;
  lit.lighting = Lighting::Rt;
  const RtChoice litOn = chooseRayTracing(lit, scene, true);
  CHECK(litOn.options.enabled && litOn.options.shadows && !litOn.options.reflections && litOn.options.rtLighting && litOn.downgrade == nullptr);
  const RtChoice litNoCaps = chooseRayTracing(lit, scene, false);
  CHECK(!litNoCaps.options.enabled && !litNoCaps.options.rtLighting && litNoCaps.downgrade != nullptr);
  CHECK(!chooseRayTracing(asked, scene, true).options.rtLighting && !rtOptionsOf(Settings{}).rtLighting && !rtOptionsOf(Settings{}).enabled);
  // The decision also makes the reflections' mip levels (one decision for everything that follows it), and only when it is on with reflections: shadows alone and a device without ray queries leave the pictures as they were.
  std::size_t levelsBefore = 0;
  for (const SceneTexture& t : scene.textures) levelsBefore += t.levels.size();
  CHECK(on.mipBytes == 0 && noCaps.mipBytes == 0);
  Settings reflections;
  reflections.rayReflections = true;
  CHECK(chooseRayTracing(reflections, scene, false).mipBytes == 0);
  const RtChoice mips = chooseRayTracing(reflections, scene, true);
  std::size_t levelsAfter = 0;
  for (const SceneTexture& t : scene.textures) levelsAfter += t.levels.size();
  CHECK(mips.options.reflections && (mips.mipBytes != 0) == (levelsAfter > levelsBefore));
}

void testHash() {
  CommandStream off, on;
  const std::uint64_t base = hashCommandStream(off);
  off.rayTracing.instances.push_back({});   // (instances without `on`: not hashed, so the stream is what it was)
  CHECK(hashCommandStream(off) == base);
  on.rayTracing.on = true;
  CHECK(hashCommandStream(on) != base);   // asked for with nothing in it is a different stream from one that did not ask
}

// RT2: a course of one quad 100 units above the origin (the world's y is down: -100 is up), a car under it and a car beside it; the sun straight up. The course blocks the sun for the first car (its volume stays), not for
// the second (its volume is replaced by the ray-traced shadow); a frame with no sun, or in a tunnel, or with shadows off, keeps every volume.
void testSunShadows() {
  Scene scene;
  SceneMesh mesh;
  const float corners[4][3] = {{-50, -100, -50}, {50, -100, -50}, {50, -100, 50}, {-50, -100, 50}};
  for (const auto& c : corners) {
    SceneVertex v;
    for (int k = 0; k < 3; ++k) v.position[k] = c[k];
    mesh.vertices.push_back(v);
  }
  mesh.indices = {0, 1, 2, 0, 2, 3};
  scene.meshes.push_back(mesh);
  scene.materials.resize(1);
  MeshItem all;
  all.indexCount = 6;
  scene.courseBlocks.push_back({draws(0, {all}), MeshDraws{}});
  const RtGeometryTable table = buildRtGeometry(scene, 1);
  const auto occluder = RtCourseOccluder::make(scene, table);
  CHECK(occluder && occluder->triangleCount() == 2);
  const float up[3] = {0, -1, 0}, origin[3] = {0, 0, 0}, beside[3] = {200, 0, 0}, above[3] = {0, -200, 0};
  CHECK(occluder->blocked(origin, up, 1000.0f));
  CHECK(!occluder->blocked(origin, up, 50.0f));      // too short to reach it
  CHECK(!occluder->blocked(beside, up, 1000.0f));
  CHECK(!occluder->blocked(above, up, 1000.0f));     // the quad is behind the ray

  const RtOptions options{true, 1, true, false};
  const auto freshState = [&] {
    RtSceneState s;
    s.occluder = occluder;
    return s;
  };
  const auto streamOf = [&] {
    CommandStream stream;
    stream.rayTracing.on = true;
    stream.frame.lightCount = 1;
    stream.frame.lightDirection[0] = {0.0f, -2.0f, 0.0f, 0.0f};   // (not unit length: the pass normalises)
    stream.frame.lightColour[0] = {1.0f, 1.0f, 1.0f, 0.0f};
    for (const float x : {0.0f, 200.0f}) {
      ObjectTransform t;
      t.world = core::identity();
      t.world.row[3] = {x, 0.0f, 0.0f, 1.0f};
      stream.transforms.push_back(t);
      Draw d;
      d.transform = static_cast<std::uint32_t>(stream.transforms.size() - 1);
      stream.draws[static_cast<std::size_t>(PassKind::Shadows)].push_back(d);
    }
    return stream;
  };
  CommandStream stream = streamOf();
  RtSceneState state = freshState();
  addRaySunShadows(stream, options, &state);
  const std::vector<Draw>& kept = stream.draws[static_cast<std::size_t>(PassKind::Shadows)];
  CHECK(stream.rayTracing.sunOn && stream.rayTracing.sun.y == -1.0f);
  CHECK(kept.size() == 1 && kept[0].transform == 0);   // the car under the course keeps the game's volume
  CommandStream shadowsOff = streamOf();
  RtSceneState offState = freshState();
  addRaySunShadows(shadowsOff, RtOptions{true, 1, false, true}, &offState);
  CHECK(!shadowsOff.rayTracing.sunOn && shadowsOff.draws[static_cast<std::size_t>(PassKind::Shadows)].size() == 2);
  CommandStream noSun = streamOf();
  noSun.frame.lightDirection[0] = {};   // a zone whose lights are zero
  RtSceneState noSunState = freshState();
  addRaySunShadows(noSun, options, &noSunState);
  CHECK(!noSun.rayTracing.sunOn && noSun.draws[static_cast<std::size_t>(PassKind::Shadows)].size() == 2);
  CommandStream tunnel = streamOf();
  LitConstants lit;
  lit.mode = kTunnelEnvironmentMode;
  tunnel.constants.push_back(lit);
  tunnel.draws[static_cast<std::size_t>(PassKind::CarBodies)].push_back(Draw{});
  RtSceneState tunnelState = freshState();
  addRaySunShadows(tunnel, options, &tunnelState);
  CHECK(!tunnel.rayTracing.sunOn && tunnel.draws[static_cast<std::size_t>(PassKind::Shadows)].size() == 2);
  // The sun is fixed for the race: the first frame with one chose it, a later frame with another light keeps it; a lit course (a night variant) has none; a tunnel frame chooses nothing.
  CHECK(!tunnelState.sunChosen && state.sunChosen);
  CommandStream later = streamOf();
  later.frame.lightDirection[0] = {1.0f, 0.0f, 0.0f, 0.0f};
  addRaySunShadows(later, options, &state);
  CHECK(later.rayTracing.sunOn && later.rayTracing.sun.y == -1.0f && later.rayTracing.sun.x == 0.0f);
  CommandStream litCourse = streamOf();
  RtSceneState litState = freshState();
  litState.litCourse = true;
  addRaySunShadows(litCourse, options, &litState);
  CHECK(!litCourse.rayTracing.sunOn && !litState.sunChosen && litCourse.draws[static_cast<std::size_t>(PassKind::Shadows)].size() == 2);
  // the sun alone changes the hash, and a sun that is off is not hashed
  CommandStream withSun, withoutSun;
  withSun.rayTracing.on = withoutSun.rayTracing.on = true;
  withSun.rayTracing.sunOn = true;
  withSun.rayTracing.sun = {0.0f, -1.0f, 0.0f, 0.0f};
  CHECK(hashCommandStream(withSun) != hashCommandStream(withoutSun));
  const std::uint64_t quiet = hashCommandStream(withoutSun);
  withoutSun.rayTracing.sun = {0.0f, -1.0f, 0.0f, 0.0f};
  CHECK(hashCommandStream(withoutSun) == quiet);
}

// RT2 part 2, L4: the lights are made only where the game's data says a lamp is on: a car's headlights from its glow (level above 0), its rear lights from its trail ribbons of channels 1 and 2 (level above 0, not
// finished); an off lamp makes none, the street lamps are never made (they are baked at load), and the record's hash holds them. The colours are in the baked light's units (strength x level x the bake's exposure).
void testLights() {
  Scene scene;
  scene.cars.resize(1);
  SceneTrailRibbon front, rear, centre;
  front.channel = 0;
  rear.channel = 1;
  rear.a = {-10.0f, 0.0f, -12.0f};
  rear.b = {-6.0f, 0.0f, -12.0f};
  rear.colourA = {255, 0, 0};
  centre.channel = 2;
  scene.cars[0].trails = {front, rear, centre};
  scene.courseLamps.resize(1);
  for (int i = 0; i < 40; ++i) {
    SceneLamp lamp;
    lamp.position[0] = static_cast<float>(100 * (40 - i));
    lamp.colour[0] = lamp.colour[1] = lamp.colour[2] = 255;
    scene.courseLamps[0].lamps.push_back(lamp);   // (a lit course's lamps are in the scene and no light is made of them)
  }
  view::ViewFacts facts{};
  facts.carCount = 1;
  view::CarFacts& car = facts.cars[0];
  car.visible = true;
  car.pose = core::identity();
  car.glow.lamps = 2;
  car.glow.level = 255;
  car.glow.point = {8.0f, -4.0f, 54.0f};
  car.trail.drawn = true;
  car.trail.newest = 0;
  car.trail.level[0][1] = 200;
  car.trail.level[0][2] = 0;   // the centre lamp is off
  facts.camera.verticalFieldOfView = 1.0f;
  facts.course.blockCount = 1;
  facts.course.blocks[0].block = 0;
  RayTracingFrame out;
  addRayLights(out, scene, facts, 1.0f);
  // two headlights (the second mirrored), one rear light, and no street lamp
  CHECK(out.lights.size() == 2 + 1);
  CHECK(out.lights[0].position[0] == 8.0f && out.lights[1].position[0] == -8.0f && out.lights[0].cosOuter == kRtHeadlightOuterCos);   // spots
  CHECK(out.lights[0].direction[2] == 1.0f && out.lights[0].colour[0] == kRtHeadlightStrength * kRtBakeExposure);
  CHECK(out.lights[2].cosOuter < -1.0f && std::fabs(out.lights[2].colour[0] - kRtRearLightStrength * (200.0f / 255.0f) * kRtBakeExposure) < 1e-5f && out.lights[2].colour[1] == 0.0f);   // a point, red
  car.glow.level = 0;
  car.trail.level[0][1] = 0;
  RayTracingFrame dark;
  addRayLights(dark, scene, facts, 1.0f);
  CHECK(dark.lights.empty());   // the car's lamps are off: no light at all
  car.glow.level = 255;
  car.trail.level[0][1] = 200;
  CHECK(hashCommandStream([&] { CommandStream s; s.rayTracing = out; s.rayTracing.on = true; return s; }()) != hashCommandStream([&] { CommandStream s; s.rayTracing = dark; s.rayTracing.on = true; return s; }()));
}

// RT3: with reflections on every instance carries the light its hit is shaded with (made from the facts, so an off-screen car has one) and its table colours, and the record hashes them; with shadows alone the stream
// gains no constants and no light index; a car's instance is flagged non-opaque (so a ray can skip its own car) only when the frame has reflections; the owner word names a car or a scenery part.
void testReflections(const Scene& scene) {
  view::ViewFacts facts = factsOf();
  facts.cars[0].tableColours[2] = {10, 20, 30, 128};
  CommandStream shadowsOnly;
  CHECK(addRayTracingInstances(shadowsOnly, scene, facts, RtOptions{true, 1, true, false}).ok());
  CHECK(shadowsOnly.constants.empty());
  for (const RtInstance& i : shadowsOnly.rayTracing.instances) CHECK(i.lit == kRtNoLit);
  CommandStream reflect;
  CHECK(addRayTracingInstances(reflect, scene, facts, RtOptions{true, 1, false, true}).ok());
  reflect.rayTracing.reflections = true;
  CHECK(reflect.constants.size() == 3);   // each of the two cars (the second is off the screen) and the props' one
  std::uint32_t seen[3] = {};
  for (const RtInstance& i : reflect.rayTracing.instances) {
    if (i.kind == RtKind::Course) CHECK(i.lit == kRtNoLit);
    else CHECK(i.lit < reflect.constants.size());
    if (i.kind == RtKind::Car) ++seen[i.lit < 3 ? i.lit : 2];
    if (i.kind == RtKind::Car && i.object == 0) CHECK(i.tints[2].x == 10.0f && i.tints[2].y == 20.0f && i.tints[2].z == 30.0f && i.tints[2].w == 128.0f);
    if (i.kind == RtKind::Prop) CHECK(i.tints[0].x == 0.0f && i.tints[1].x == 1.0f && i.tints[2].x == 0.0f && i.tints[3].x == 128.0f);   // the red, green and yellow fades; 128 (one) for the other types
  }
  CHECK(seen[0] == 2 && seen[1] == 2);   // two frames a car, both of the car's instances share its light
  CommandStream plain;
  plain.rayTracing = reflect.rayTracing;
  plain.rayTracing.reflections = false;
  CHECK(hashCommandStream(plain) != hashCommandStream(reflect));
  // The animated chains' picture: a material the frame draws as another is in the record (base, chosen), and nothing when the frame draws the default.
  Scene animated = scene;
  animated.animation.materials.push_back({kSolid, AnimatedPatch::Small, 0});
  animated.animation.variants.assign(variantCount(AnimatedPatch::Small), kOtherPaint);
  view::ViewFacts chain = facts;
  chain.props.smallFrame = 2;
  CommandStream drawn, standard;
  CHECK(addRayTracingInstances(drawn, animated, chain, RtOptions{true, 1, false, true}).ok());
  CHECK(drawn.rayTracing.animatedMaterials.size() == 1 && drawn.rayTracing.animatedMaterials[0].first == 0 && drawn.rayTracing.animatedMaterials[0].second == 3);
  CHECK(addRayTracingInstances(standard, animated, facts, RtOptions{true, 1, false, true}).ok() && standard.rayTracing.animatedMaterials.empty());
  CHECK(rtOwnerOf(RtKind::Course, 0, 0) == 0 && rtOwnerOf(RtKind::Car, 3, 0) == (1u << 30 | 3u) && rtOwnerOf(RtKind::Scenery, 5, 2) == (3u << 30 | 2u << 16 | 5u));
  const RtGeometryTable table = buildRtGeometry(scene, 1);
  const std::vector<std::uint64_t> address = {100, 101, 102, 103};
  std::vector<rhi::AccelInstance> instances(table.maxInstances);
  std::vector<RtInstanceInfo> info(table.maxInstances);
  fillRtInstances(table, address, 100, reflect.rayTracing, instances, info);
  CHECK(instances[0].hitGroupAndFlags == 0 && instances[1].hitGroupAndFlags == 0x08000000u && instances[5].hitGroupAndFlags == 0);   // only the cars
  fillRtInstances(table, address, 100, shadowsOnly.rayTracing, instances, info);
  CHECK(instances[1].hitGroupAndFlags == 0);
}

// RT3 review B2 and S1: a full pool of scenery objects (64 objects of five parts) with the race's cars makes a lit constants entry for each part again, the scenery instances are flagged non-opaque and unique
// (two objects of one type are two), and the owner of the draws' constants is in the hash.
void testSceneryPool(const Scene& scene) {
  Scene full = scene;
  SceneSceneryType type;
  type.present = true;
  for (unsigned part = 0; part < 5; ++part) {
    SceneSceneryPart p;
    p.draws = draws(1, {item(0, kSolid)});
    type.parts.push_back(p);
  }
  full.scenery.types.push_back(type);
  view::ViewFacts facts = factsOf();
  facts.scenery.count = view::kMaxSceneryObjects;
  for (int i = 0; i < view::kMaxSceneryObjects; ++i) {
    view::SceneryObjectFacts& o = facts.scenery.objects[static_cast<std::size_t>(i)];
    o.slot = static_cast<std::uint8_t>(i);
    o.type = 0;
    o.partCount = 5;
    for (core::Mat4& m : o.parts) m = core::identity();
  }
  CommandStream s;
  CHECK(addRayTracingInstances(s, full, facts, RtOptions{true, 1, false, true}).ok());
  s.rayTracing.reflections = true;
  CHECK(s.constants.size() == 2 + 1 + 320);   // the two cars, the props', every part of every object: the executor's room is twice (cars, the props, the parts) for the draws and for these
  CHECK(s.rayTracing.instances.back().kind == RtKind::Scenery && s.rayTracing.instances.back().unique == 63 && s.rayTracing.instances[s.rayTracing.instances.size() - 6].unique == 62);
  const RtGeometryTable table = buildRtGeometry(full, 1);
  const std::vector<std::uint64_t> address(table.structures.size(), 100);
  std::vector<rhi::AccelInstance> instances(table.maxInstances);
  std::vector<RtInstanceInfo> info(table.maxInstances);
  const RtInstanceFill fill = fillRtInstances(table, address, 100, s.rayTracing, instances, info);
  CHECK(fill.used == s.rayTracing.instances.size() && fill.dropped == 0);
  CHECK(instances[fill.used - 1].hitGroupAndFlags == 0x08000000u && (info[fill.used - 1].object >> 16) == 63 && (info[fill.used - 1].object & 0xFFFFu) == 0);
  CommandStream owned = s;
  const std::uint64_t before = hashCommandStream(s);
  owned.constants[0].rtOwner = rtOwnerOf(RtKind::Car, 1, 0);
  CHECK(hashCommandStream(owned) != before);   // with reflections on, the owner is hashed
  CommandStream shadowsOnly = s;
  shadowsOnly.rayTracing.reflections = false;
  const std::uint64_t plain = hashCommandStream(shadowsOnly);
  shadowsOnly.constants[0].rtOwner = rtOwnerOf(RtKind::Car, 1, 0);
  CHECK(hashCommandStream(shadowsOnly) == plain);   // and with it off it is not
}

// RT3: a texture of one level gets its chain down to one texel, the colour weighted by the alpha; one that has levels is left alone.
void testMips() {
  Scene scene;
  SceneTexture single, chained;
  single.levels.push_back({4, 2, {0xFF0000FFu, 0xFF0000FFu, 0x00000000u, 0x00000000u, 0xFF0000FFu, 0xFF0000FFu, 0x00000000u, 0x00000000u}});   // red (opaque) left, clear black right
  chained.levels.push_back({2, 2, {1, 2, 3, 4}});
  chained.levels.push_back({1, 1, {9}});
  scene.textures = {single, chained};
  CHECK(extendTextureMips(scene) == (2 * 1 + 1 * 1) * 4);
  const SceneTexture& t = scene.textures[0];
  CHECK(t.levels.size() == 3 && t.levels[1].width == 2 && t.levels[1].height == 1 && t.levels[2].width == 1 && t.levels[2].height == 1);
  CHECK(t.levels[1].texels[0] == 0xFF0000FFu);   // the opaque red keeps its colour and alpha
  CHECK(t.levels[1].texels[1] == 0x00000000u);   // the clear black stays clear
  CHECK(t.levels[2].texels[0] == (0x80000000u | 0x000000FFu));   // half covered: red, not darkened by the hidden black, alpha 128
  CHECK(scene.textures[1].levels.size() == 2 && scene.textures[1].levels[1].texels[0] == 9u);
}

}  // namespace

int main() {
  testLights();
  testSunShadows();
  Scene scene = sceneOf();
  testTable(scene);
  testInstances(scene);
  testFill(scene);
  testChoice(scene);
  testHash();
  testReflections(scene);
  testSceneryPool(scene);
  testMips();
  if (g_failures != 0) {
    std::printf("%d check(s) failed\n", g_failures);
    return 1;
  }
  std::printf("rt_unit: ok\n");
  return 0;
}
