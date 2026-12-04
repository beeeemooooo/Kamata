// RT lighting L2a's CPU side (docs/status/rt/l2a.md, src/render/frontend/rt_course_normals.h and its neighbours), disc-free and with no device: the course's normals on synthetic meshes whose strips alternate their winding.
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

#include "check.h"
#include "render/frontend/command_stream.h"
#include "render/frontend/rt_course_normals.h"
#include "render/frontend/rt_lighting.h"
#include "render/frontend/rt_lighting_values.h"
#include "render/frontend/rt_probe_set.h"
#include "render/frontend/rt_shadows.h"

using namespace kamata;
using namespace kamata::render;
using LightFacts = kamata::view::LightFacts;

int g_failures = 0;

namespace {

using P3 = std::array<float, 3>;

float dotOf(const P3& a, const P3& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }

// A strip of `quads` quads along x over the plane through the origin spanned by (1, 0, 0) and `side` (a unit vector across), as the game stores one: 2 (quads + 1) vertices, the triangles in strip order, so that the
// winding alternates (triangle k is (k, k + 1, k + 2) whatever its sign).
struct Strip {
  std::vector<P3> positions;
  std::vector<std::uint32_t> triangles;
};
Strip stripOf(int quads, const P3& origin, const P3& side, float length = 10.0f) {
  Strip s;
  for (int i = 0; i <= quads; ++i) {
    const float x = static_cast<float>(i) * length;
    s.positions.push_back({origin[0] + x, origin[1], origin[2]});
    s.positions.push_back({origin[0] + x + side[0] * length, origin[1] + side[1] * length, origin[2] + side[2] * length});
  }
  for (std::uint32_t k = 0; k + 2 < s.positions.size(); ++k) {
    s.triangles.push_back(k);
    s.triangles.push_back(k + 1);
    s.triangles.push_back(k + 2);
  }
  return s;
}

void testAlternatingWinding() {
  // A flat strip: every triangle's own normal alternates up and down, yet every vertex's normal is the plane's, as a line (+-y), and unit.
  const Strip flat = stripOf(6, {0, 0, 0}, {0, 0, 1});
  CourseNormalStats stats;
  const auto normals = weldedVertexNormals(flat.positions, flat.triangles, kRtCreaseCosine, &stats);
  CHECK(normals.size() == flat.positions.size());
  for (const P3& n : normals) {
    CHECK(std::fabs(std::fabs(n[0]) + std::fabs(n[2])) < 1e-5f);
    CHECK(std::fabs(std::fabs(n[1]) - 1.0f) < 1e-5f);
  }
  CHECK(stats.splitPositions == 0);
  CHECK(stats.straddlingVertices == 0);
  CHECK(stats.degenerateTriangles == 0);
  // The same strip with every triangle's winding reversed gives the same lines (the sign of the stored normal is arbitrary, the bake is two-sided).
  Strip flipped = flat;
  for (std::size_t t = 0; t < flipped.triangles.size(); t += 3) std::swap(flipped.triangles[t + 1], flipped.triangles[t + 2]);
  const auto other = weldedVertexNormals(flipped.positions, flipped.triangles, kRtCreaseCosine);
  for (std::size_t v = 0; v < normals.size(); ++v) CHECK(std::fabs(std::fabs(dotOf(normals[v], other[v])) - 1.0f) < 1e-5f);
  // Run twice: the same bits.
  const auto again = weldedVertexNormals(flat.positions, flat.triangles, kRtCreaseCosine);
  CHECK(again == normals);
}

void testCrease() {
  // A floor strip and a wall strip meeting at a right angle along z = 0 / y = 0; two separate meshes' vertices at the seam (the lifter's own blocks), welded by position: each keeps its own surface's normal.
  const Strip floor = stripOf(3, {0, 0, 0}, {0, 0, 1});
  const Strip wall = stripOf(3, {0, 0, 0}, {0, 1, 0});
  std::vector<P3> positions = floor.positions;
  positions.insert(positions.end(), wall.positions.begin(), wall.positions.end());
  std::vector<std::uint32_t> triangles = floor.triangles;
  const auto base = static_cast<std::uint32_t>(floor.positions.size());
  for (std::uint32_t i : wall.triangles) triangles.push_back(base + i);
  CourseNormalStats stats;
  const auto normals = weldedVertexNormals(positions, triangles, kRtCreaseCosine, &stats);
  for (std::size_t v = 0; v < floor.positions.size(); ++v) CHECK(std::fabs(std::fabs(normals[v][1]) - 1.0f) < 1e-5f);
  for (std::size_t v = floor.positions.size(); v < positions.size(); ++v) CHECK(std::fabs(std::fabs(normals[v][2]) - 1.0f) < 1e-5f);
  CHECK(stats.splitPositions == 4);            // the four seam positions (x = 0, 10, 20, 30 at the shared edge)
  CHECK(stats.straddlingVertices == 0);        // each vertex's own faces are one surface

  // One mesh whose seam vertices are shared by both surfaces (a vertex of two faces at a right angle): one normal, the larger face's; counted as straddling.
  std::vector<P3> shared = {{0, 0, 0}, {10, 0, 0}, {0, 0, 10}, {0, 10, 0}, {10, 10, 0}};
  // floor: (0, 1, 2) with area 50; wall: (0, 1, 3) and (1, 4, 3) with 100 together, sharing the vertices 0 and 1.
  const std::vector<std::uint32_t> mixed = {0, 1, 2, 0, 1, 3, 1, 4, 3};
  CourseNormalStats stats2;
  const auto n2 = weldedVertexNormals(shared, mixed, kRtCreaseCosine, &stats2);
  CHECK(stats2.straddlingVertices == 2);
  CHECK(std::fabs(std::fabs(n2[1][2]) - 1.0f) < 1e-5f);   // vertex 1: the wall (area 100 against 50) is the bigger
}

void testSmoothAndDegenerate() {
  // Two planes 20 degrees apart (inside the crease) are one group at the shared position: the normal is between them.
  const float a = 20.0f * 3.14159265f / 180.0f;
  std::vector<P3> positions = {{0, 0, 0}, {10, 0, 0}, {0, 0, 10}, {10, 0, 0}, {0, 0, 0}, {0, -10.0f * std::sin(a), -10.0f * std::cos(a)}};
  const std::vector<std::uint32_t> tris = {0, 1, 2, 3, 4, 5};
  CourseNormalStats stats;
  const auto n = weldedVertexNormals(positions, tris, kRtCreaseCosine, &stats);
  CHECK(stats.splitPositions == 0);
  CHECK(std::fabs(std::fabs(n[0][1]) - 1.0f) > 1e-3f);   // not the plane's own normal: smoothed
  // A degenerate triangle gives its vertices nothing, and is counted.
  const std::vector<P3> line = {{0, 0, 0}, {1, 0, 0}, {2, 0, 0}};
  CourseNormalStats stats3;
  const auto n3 = weldedVertexNormals(line, std::vector<std::uint32_t>{0, 1, 2}, kRtCreaseCosine, &stats3);
  CHECK(stats3.degenerateTriangles == 1);
  for (const P3& v : n3) CHECK(v[0] == 0.0f && v[1] == 0.0f && v[2] == 0.0f);
}

void testSceneNormals() {
  // A scene's course mesh gets the normals; a billboard item's vertices keep their corner offsets.
  Scene scene;
  Material solid, billboard;
  billboard.billboard = true;
  scene.materials = {solid, billboard};
  SceneMesh mesh;
  const Strip s = stripOf(2, {0, 0, 0}, {0, 0, 1});
  for (const P3& p : s.positions) {
    SceneVertex v;
    v.position[0] = p[0];
    v.position[1] = p[1];
    v.position[2] = p[2];
    mesh.vertices.push_back(v);
  }
  for (int k = 0; k < 4; ++k) {   // four billboard corners (their normal is an offset)
    SceneVertex v;
    v.position[0] = 100.0f;
    v.normal[0] = 5.0f;
    v.normal[1] = static_cast<float>(k);
    mesh.vertices.push_back(v);
  }
  mesh.indices = s.triangles;
  const auto first = static_cast<std::uint32_t>(s.positions.size());
  for (std::uint32_t i : {0u, 1u, 2u, 0u, 2u, 3u}) mesh.indices.push_back(first + i);
  scene.meshes.push_back(mesh);
  MeshDraws draws;
  draws.mesh = MeshId{0};
  MeshItem road;
  road.firstIndex = 0;
  road.indexCount = static_cast<std::uint32_t>(s.triangles.size());
  road.material = MaterialId{0};
  MeshItem tree;
  tree.firstIndex = road.indexCount;
  tree.indexCount = 6;
  tree.material = MaterialId{1};
  draws.items = {road, tree};
  scene.courseBlocks.push_back({draws, MeshDraws{}});
  const CourseNormalStats stats = addCourseNormals(scene, kRtCreaseCosine);
  CHECK(stats.triangles == s.triangles.size() / 3);
  for (std::size_t v = 0; v < s.positions.size(); ++v) CHECK(std::fabs(std::fabs(scene.meshes[0].vertices[v].normal[1]) - 1.0f) < 1e-5f);
  for (std::size_t k = 0; k < 4; ++k) {
    CHECK(scene.meshes[0].vertices[s.positions.size() + k].normal[0] == 5.0f);
    CHECK(scene.meshes[0].vertices[s.positions.size() + k].normal[1] == static_cast<float>(k));
  }
}

void testLampGrid() {
  // Pseudo-random lamps over a course-sized box: every lamp within a cell's width of a point is among the lamps its 27 cells give; none is given twice.
  std::vector<RtBakeLamp> lamps;
  std::uint32_t state = 12345u;
  const auto next = [&state]() {
    state = state * 1664525u + 1013904223u;
    return static_cast<float>(state >> 8) / 16777216.0f;
  };
  for (int i = 0; i < 400; ++i) {
    RtBakeLamp l;
    l.position[0] = next() * 40000.0f - 20000.0f;
    l.position[1] = next() * 600.0f;
    l.position[2] = next() * 30000.0f;
    lamps.push_back(l);
  }
  const RtLampGrid grid = buildLampGrid(lamps, kRtLampGridCell);
  CHECK(grid.cellStart.back() == lamps.size());
  std::vector<std::uint32_t> found;
  for (int probe = 0; probe < 300; ++probe) {
    const float p[3] = {next() * 44000.0f - 22000.0f, next() * 700.0f - 50.0f, next() * 34000.0f - 2000.0f};
    found.clear();
    lampsAround(grid, p, found);
    std::vector<bool> given(lamps.size(), false);
    for (std::uint32_t i : found) {
      CHECK(!given[i]);
      given[i] = true;
    }
    for (std::uint32_t i = 0; i < lamps.size(); ++i) {
      const float dx = lamps[i].position[0] - p[0], dy = lamps[i].position[1] - p[1], dz = lamps[i].position[2] - p[2];
      if (std::sqrt(dx * dx + dy * dy + dz * dz) <= kRtLampRange) CHECK(given[i]);
    }
  }
  // An empty grid finds nothing.
  found.clear();
  const float origin[3] = {0, 0, 0};
  lampsAround(buildLampGrid({}, kRtLampGridCell), origin, found);
  CHECK(found.empty());
  // A lamp listed in two blocks is one lamp; a different colour at the same place is another.
  Scene scene;
  SceneLamp a;
  a.position[0] = 1.0f;
  a.position[1] = 2.0f;
  a.position[2] = 3.0f;
  a.colour[0] = 255;
  a.colour[3] = 128;
  SceneLamp b = a;
  b.colour[1] = 10;
  scene.courseLamps.resize(2);
  scene.courseLamps[0].lamps = {a, b};
  scene.courseLamps[1].lamps = {a};
  std::size_t raw = 0;
  const std::vector<RtBakeLamp> unique = collectStreetLamps(scene, &raw);
  CHECK(raw == 3);
  CHECK(unique.size() == 2);
  const float lum = 0.2126f;   // (a pure red lamp: its luminance is the grey it moves towards)
  CHECK(std::fabs(unique[0].colour[0] - (1.0f + (lum - 1.0f) * kRtLampDesaturation) * kRtLampStrength) < 1e-6f);
}

LightFacts lightFactsOfThree() {
  LightFacts light;
  light.count = 3;
  light.directional[0] = {{0.0f, 0.0f, 0.0f, 0.0f}, {5.0f, 5.0f, 5.0f}};   // no direction: skipped however strong
  light.directional[1] = {{0.0f, -1.0f, 0.0f, 0.0f}, {0.5f, 0.5f, 0.5f}};
  light.directional[2] = {{0.0f, -3.0f, 4.0f, 0.0f}, {0.9f, 0.8f, 0.7f}};   // the most colour with a direction
  return light;
}

void testSunAtLoad() {
  // The sun at load is what the per-frame rule chooses from the frame the same light makes: equal direction and colour.
  const LightFacts light = lightFactsOfThree();
  core::Vec4 sun, colour;
  CHECK(chooseRtSunOfLight(light, sun, &colour));
  CHECK(std::fabs(sun.y + 0.6f) < 1e-6f && std::fabs(sun.z - 0.8f) < 1e-6f);
  CHECK(colour.x == 0.9f && colour.y == 0.8f && colour.z == 0.7f);
  CommandStream stream;
  stream.frame.lightCount = light.count;
  for (unsigned i = 0; i < light.count; ++i) {
    stream.frame.lightDirection[i] = light.directional[i].direction;
    stream.frame.lightColour[i] = {light.directional[i].colour.red, light.directional[i].colour.green, light.directional[i].colour.blue, 0.0f};
  }
  core::Vec4 perFrame;
  CHECK(chooseRtSun(stream, perFrame));
  CHECK(perFrame.x == sun.x && perFrame.y == sun.y && perFrame.z == sun.z);
  // Lights with no direction at all: no sun. A light with none of its own: the frame's default light (a sun from above and the side).
  LightFacts none;
  none.count = 1;
  none.directional[0] = {{0.0f, 0.0f, 0.0f, 0.0f}, {1.0f, 1.0f, 1.0f}};
  CHECK(!chooseRtSunOfLight(none, sun));
  CHECK(chooseRtSunOfLight(LightFacts{}, sun));
  CHECK(sun.y < 0.0f);
}

void testLightingBake() {
  // The bake's input: a factor above 0 exactly for the textured, non-decal, non-billboard materials; the course's meshes once each; the sun seeded into the frames' state with the load's choice.
  Scene scene;
  Material lit, decal, billboard, plain;
  lit.texture = TextureId{0};
  decal.texture = TextureId{0};
  decal.state.shade.function = TextureFunction::Decal;
  billboard.texture = TextureId{0};
  billboard.billboard = true;
  scene.materials = {lit, decal, billboard, plain};
  scene.textures.resize(1);
  SceneMesh mesh;
  mesh.vertices.resize(3);
  mesh.indices = {0, 1, 2};
  scene.meshes.push_back(mesh);
  MeshDraws draws;
  draws.mesh = MeshId{0};
  scene.courseBlocks.push_back({draws, draws});   // (the same mesh named twice)
  RtSceneState state;
  const LightFacts light = lightFactsOfThree();
  const std::shared_ptr<const RtLightingBake> bake = makeLightingBake(scene, &light, state);
  CHECK(bake->albedoFactor.size() == 4);
  CHECK(bake->albedoFactor[0] > 0.0f && bake->albedoFactor[1] == 0.0f && bake->albedoFactor[2] == 0.0f && bake->albedoFactor[3] == 0.0f);
  CHECK(bake->meshes.size() == 1 && bake->meshVertices[0] == 3);
  CHECK(bake->sunOn && state.sunSeeded && state.sunChosen && state.sun.y == bake->sun.y);
  const float sunLum = 0.2126f * 0.9f + 0.7152f * 0.8f + 0.0722f * 0.7f;   // (the game's colour moves towards its luminance by `kRtSunDesaturation`, then times the strength and the warmth)
  CHECK(std::fabs(bake->sunColour[0] - (0.9f + (sunLum - 0.9f) * kRtSunDesaturation) * kRtSunStrength * kRtSunWarmth[0]) < 1e-5f);
  CHECK(std::fabs(bake->sunColour[2] - (0.7f + (sunLum - 0.7f) * kRtSunDesaturation) * kRtSunStrength * kRtSunWarmth[2]) < 1e-5f);
  // A sun steeper than the limit is lowered (unit length, azimuth kept), in the bake and in the frames' state (L3: one sun); the state keeps the game's as `gameSun`.
  LightFacts steep;
  steep.count = 1;
  steep.directional[0] = {{-0.1f, -0.98f, -0.05f, 0.0f}, {0.3f, 0.3f, 0.3f}};
  RtSceneState steepState;
  const std::shared_ptr<const RtLightingBake> lowered = makeLightingBake(scene, &steep, steepState);
  CHECK(std::fabs(-lowered->sun.y - kRtSunMaxElevationSin) < 1e-6f);
  CHECK(std::fabs(lowered->sun.x * lowered->sun.x + lowered->sun.y * lowered->sun.y + lowered->sun.z * lowered->sun.z - 1.0f) < 1e-3f);
  CHECK(lowered->sun.x < 0.0f && lowered->sun.z < 0.0f && steepState.gameSun.y < -0.97f);
  CHECK(steepState.sun.x == lowered->sun.x && steepState.sun.y == lowered->sun.y && steepState.sun.z == lowered->sun.z);
  RtSceneState lit_;
  lit_.litCourse = true;   // a lit (night) course has no sun
  CHECK(!makeLightingBake(scene, &light, lit_)->sunOn && !lit_.sunSeeded);
}

void testEmittersAndMeans() {
  // A texture's mean colour: alpha-weighted, from a coarse sample; a clear texel does not count.
  SceneTexture texture;
  SceneTextureLevel level;
  level.width = level.height = 2;
  level.texels = {0xFF0000FFu, 0xFF0000FFu, 0xFF00FF00u, 0x000000FFu};   // red, red, green, and a clear red one
  texture.levels.push_back(level);
  const std::array<float, 3> mean = meanColourOf(texture);
  CHECK(std::fabs(mean[0] - 2.0f / 3.0f) < 1e-5f && std::fabs(mean[1] - 1.0f / 3.0f) < 1e-5f && mean[2] == 0.0f);
  CHECK(meanColourOf(texture) == mean);
  // The strips become emitters: one per triangle, the picture's mean colour times the strength, the triangles in the grid's order (a centroid's cell holds it), and the same set every time.
  Scene scene;
  Material strip;
  strip.texture = TextureId{0};
  scene.materials = {strip};
  scene.textures = {texture};
  SceneBlinkStrips strips;
  strips.material = MaterialId{0};
  for (int i = 0; i < 4; ++i) {
    SceneVertex v;
    v.position[0] = static_cast<float>(i) * 4000.0f;   // far apart: different cells
    strips.vertices.push_back(v);
  }
  strips.indices = {0, 1, 2, 3, 2, 1};
  scene.courseLamps.resize(1);
  scene.courseLamps[0].strips = {strips};
  const RtEmitterSet set = collectStripEmitters(scene);
  CHECK(set.grid.lamps.size() == 2 && set.triangles.size() == 2 * 16);
  CHECK(std::fabs(set.triangles[12] - mean[0] * kRtEmitterStrength) < 1e-5f);
  for (std::size_t slot = 0; slot < set.grid.lamps.size(); ++slot) {   // the stored triangle is the grid's emitter `slot`: its corners average to the grid's point
    float centroidX = (set.triangles[slot * 16] + set.triangles[slot * 16 + 4] + set.triangles[slot * 16 + 8]) / 3.0f;
    CHECK(std::fabs(centroidX - set.grid.lamps[slot].position[0]) < 1e-3f);
    CHECK(set.grid.lampOfCell[slot] == slot);
  }
  const RtEmitterSet again = collectStripEmitters(scene);
  CHECK(again.triangles == set.triangles && again.grid.cellStart == set.grid.cellStart);
}

// L3: the probe's direction set and its reduction.
void testProbeSet() {
  const std::vector<RtProbeRay> rays = makeProbeRays(kRtProbeRays);
  CHECK(rays.size() == kRtProbeRays);
  CHECK(makeProbeRays(kRtProbeRays).size() == rays.size());
  double mean[3] = {};
  for (std::size_t i = 0; i < rays.size(); ++i) {
    const float* d = rays[i].direction;
    CHECK(std::fabs(d[0] * d[0] + d[1] * d[1] + d[2] * d[2] - 1.0f) < 1e-4f);
    for (int k = 0; k < 3; ++k) mean[k] += d[k] / static_cast<double>(rays.size());
    CHECK(std::memcmp(&rays[i], &makeProbeRays(kRtProbeRays)[i], sizeof(RtProbeRay)) == 0);   // deterministic
  }
  CHECK(std::fabs(mean[0]) < 0.08 && std::fabs(mean[1]) < 0.08 && std::fabs(mean[2]) < 0.08);   // evenly spread: the set has no side
  for (int k = 0; k < 6; ++k) {
    float total = 0.0f;
    for (const RtProbeRay& r : rays) total += r.weight[k];
    CHECK(std::fabs(total - 1.0f) < 1e-4f);
  }
  // A constant radiance is that colour on every face and for every normal.
  const std::vector<std::array<float, 3>> constant(rays.size(), {0.5f, 0.25f, 2.0f});
  const RtAmbientCube cube = reduceProbe(rays, constant);
  for (int k = 0; k < 6; ++k) CHECK(std::fabs(cube.face[k][0] - 0.5f) < 1e-4f && std::fabs(cube.face[k][2] - 2.0f) < 1e-4f);
  const float slanted[3] = {0.6f, -0.64f, 0.48f};
  const std::array<float, 3> light = probeLightFor(cube, slanted);
  CHECK(std::fabs(light[0] - 0.5f) < 1e-3f && std::fabs(light[1] - 0.25f) < 1e-3f && std::fabs(light[2] - 2.0f) < 1e-3f);
  // Light from one direction only (sky above: the world's up is -y) is on the -y face and not on the +y one, and a surface facing it takes more than one facing away.
  std::vector<std::array<float, 3>> sky(rays.size(), {0.0f, 0.0f, 0.0f});
  for (std::size_t i = 0; i < rays.size(); ++i) {
    if (rays[i].direction[1] < -0.3f) sky[i] = {1.0f, 1.0f, 1.0f};
  }
  const RtAmbientCube lobe = reduceProbe(rays, sky);
  CHECK(lobe.face[3][0] > 0.3f && lobe.face[2][0] == 0.0f);   // -y face lit, +y face dark (no ray with y < -0.3 has a positive y)
  const float up[3] = {0.0f, -1.0f, 0.0f}, down[3] = {0.0f, 1.0f, 0.0f};
  CHECK(probeLightFor(lobe, up)[0] > probeLightFor(lobe, down)[0]);
  for (int k = 0; k < 6; ++k) CHECK(lobe.face[k][0] >= 0.0f);   // a cube is never negative
  CHECK(probeTable(rays).size() == rays.size() * 12);
}

// L3: the objects' lit constants are the one sun, with no other light.
void testObjectLight() {
  CommandStream stream;
  stream.rayTracing.on = true;
  stream.rayTracing.sunOn = true;
  stream.rayTracing.sun = {0.6f, -0.707f, 0.38f, 0.0f};
  LitConstants car;
  car.lightCount = 3;
  car.lightColour[2] = {9.0f, 9.0f, 9.0f, 0.0f};
  car.ambient = {0.45f, 0.45f, 0.45f, 0.0f};
  car.rtOwner = rtOwnerOf(RtKind::Scenery, 1, 0);
  stream.constants.push_back(car);   // [0]: a scenery part
  car.rtOwner = rtOwnerOf(RtKind::Car, 1, 0);
  stream.constants.push_back(car);   // [1]: a car
  RtOptions options;
  options.rtLighting = true;
  auto bake = std::make_shared<RtLightingBake>();
  bake->sunColour[0] = 0.5f;
  bake->sunColour[1] = 0.4f;
  bake->sunColour[2] = 0.3f;
  addRtObjectLight(stream, options);
  CHECK(stream.constants[0].lightCount == 3);   // no bake: nothing changes
  options.bake = bake;
  addRtObjectLight(stream, options);
  for (std::size_t k = 0; k < stream.constants.size(); ++k) {
    const LitConstants& lit = stream.constants[k];
    const float sunScale = k == 1 ? kRtCarSunScale : 1.0f;   // (a car's sun and reflection weight are the car scales; a scenery part keeps the object's)
    CHECK(lit.lightCount == 1 && lit.lightDirection[0].x == 0.6f && lit.lightDirection[1].x == 0.0f && lit.lightColour[2].x == 0.0f);
    CHECK(std::fabs(lit.lightColour[0].x - 0.5f * kRtBakeExposure * sunScale) < 1e-6f && std::fabs(lit.ambient.x - kRtObjectHitAmbient) < 1e-6f);
    CHECK(lit.ambient.w == (k == 1 ? kRtCarReflectionScale : kRtObjectReflectionScale));
  }
  stream.rayTracing.sunOn = false;   // a tunnel or a lit course: no sun
  addRtObjectLight(stream, options);
  CHECK(stream.constants[0].lightCount == 0 && stream.constants[0].lightColour[0].x == 0.0f);
}

// L4: "the objects are lit" is one decision of the frontend: `addRtObjectLight` sets `RayTracingFrame::objectsLit` (and only with RT lighting and a bake), the record hashes it only when set (a frame of the other look hashes
// as it did), and the cars' lights are made only for such a frame.
void testObjectsLitDecision() {
  CommandStream plain, lit;
  plain.rayTracing.on = lit.rayTracing.on = true;
  plain.constants.resize(1);
  lit.constants.resize(1);
  RtOptions options;
  options.enabled = options.shadows = options.rtLighting = true;
  addRtObjectLight(plain, options);   // (no bake: not decided)
  CHECK(!plain.rayTracing.objectsLit);
  options.bake = std::make_shared<RtLightingBake>();
  addRtObjectLight(lit, options);
  CHECK(lit.rayTracing.objectsLit);
  CHECK(hashCommandStream(lit) != hashCommandStream(plain));
  lit.rayTracing.objectsLit = false;
  lit.constants = plain.constants;   // (the lit constants the decision rewrote)
  CHECK(hashCommandStream(lit) == hashCommandStream(plain));   // (not set: hashed as before)
}

// The tunnel weights of the course's vertices (RT lighting, tunnels): the nearest course node's, the nodes' 0 and 1 box-averaged along the ring, none beyond the reach, the lower node on a tie, and nothing on a course with no
// sun or with no tunnel node.
void testTunnelWeights() {
  Scene scene;
  Material lit;
  lit.texture = TextureId{0};
  scene.materials = {lit};
  scene.textures.resize(1);
  SceneMesh mesh;
  mesh.vertices.resize(5);
  const float places[5][3] = {{1900.0f, 0.0f, 5.0f},      // beside node 19, inside a run of tunnel nodes
                              {1000.0f, 0.0f, 0.0f},      // at node 10, the run's first: the mouth
                              {1000.0f, 0.0f, 5000.0f},   // farther than the reach from every node
                              {450.0f, 0.0f, 0.0f},       // as far from node 4 as from node 5
                              {3900.0f, 0.0f, 0.0f}};     // node 39: the ring wraps to node 0
  for (std::size_t v = 0; v < 5; ++v)
    for (int k = 0; k < 3; ++k) mesh.vertices[v].position[k] = places[v][static_cast<std::size_t>(k)];
  mesh.indices = {0, 1, 2, 2, 3, 4};
  scene.meshes.push_back(mesh);
  MeshDraws draws;
  draws.mesh = MeshId{0};
  scene.courseBlocks.push_back({draws, draws});
  std::vector<RtTunnelNode> nodes(40);   // a ring of 40 nodes 100 apart on the x axis, the tunnel from node 10 to node 29
  for (std::size_t i = 0; i < nodes.size(); ++i) {
    nodes[i].position[0] = 100.0f * static_cast<float>(i);
    nodes[i].tunnel = i >= 10 && i <= 29;
  }
  const LightFacts light = lightFactsOfThree();
  RtSceneState state;
  const std::shared_ptr<const RtLightingBake> bake = makeLightingBake(scene, &light, state, nullptr, &nodes);
  CHECK(bake->tunnelOfMesh.size() == 1 && bake->tunnelOfMesh[0].size() == 5);
  const std::vector<float>& w = bake->tunnelOfMesh[0];
  const float window = static_cast<float>(2 * kRtTunnelBlurNodes + 1);
  CHECK(w[0] == 1.0f);                                                                 // the whole window is tunnel
  CHECK(std::fabs(w[1] - static_cast<float>(kRtTunnelBlurNodes + 1) / window) < 1e-6f);   // the mouth: the window's tunnel nodes over its size
  CHECK(w[2] == 0.0f);                                                                 // beyond the reach
  CHECK(std::fabs(w[3] - 1.0f / window) < 1e-6f);                                      // the tie goes to node 4 (one tunnel node in its window: node 10), not node 5 (two)
  CHECK(w[4] == 0.0f);                                                                 // node 39: its window wraps to nodes 33 to 45 = 5: no tunnel
  // No sun at load (a lit course), or no tunnel node: nothing is made.
  LightFacts none;
  none.count = 1;
  none.directional[0] = {{0.0f, 0.0f, 0.0f, 0.0f}, {1.0f, 1.0f, 1.0f}};
  RtSceneState noSunState;
  CHECK(makeLightingBake(scene, &none, noSunState, nullptr, &nodes)->tunnelOfMesh.empty());
  std::vector<RtTunnelNode> open = nodes;
  for (RtTunnelNode& n : open) n.tunnel = false;
  RtSceneState openState;
  CHECK(makeLightingBake(scene, &light, openState, nullptr, &open)->tunnelOfMesh.empty());
  RtSceneState noNodesState;
  CHECK(makeLightingBake(scene, &light, noNodesState)->tunnelOfMesh.empty());
}

}  // namespace

int main() {
  testProbeSet();
  testObjectLight();
  testObjectsLitDecision();
  testTunnelWeights();
  testEmittersAndMeans();
  testLightingBake();
  testLampGrid();
  testSunAtLoad();
  testAlternatingWinding();
  testCrease();
  testSmoothAndDegenerate();
  testSceneNormals();
  if (g_failures != 0) {
    std::printf("%d check(s) failed\n", g_failures);
    return 1;
  }
  std::printf("rt_lighting: ok\n");
  return 0;
}
