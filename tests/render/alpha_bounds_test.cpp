// The bounds of an item's alpha (src/render/execute/alpha_bounds.h; K13 performance round 6): from its vertices and the texels its coordinates can reach, through the material's wraps, levels and crop. No device.
#include <algorithm>
#include <array>
#include <cstdint>
#include <initializer_list>
#include <cstdio>
#include <optional>
#include <vector>

#include "check.h"
#include "render/execute/alpha_bounds.h"
#include "render/execute/car_split.h"
#include "render/execute/item_geometry.h"

using namespace kamata::render;

int g_failures = 0;

namespace {

constexpr std::uint32_t kOpaque = 0xFF336699u, kGlass = 0x40336699u, kClear = 0x00336699u;

// A 16 x 16 texture, opaque but for the texels of [8, 16) x [8, 16) (`corner`), with a second level (8 x 8) that is opaque but for its texel (7, 7).
SceneTexture pictureOf(std::uint32_t corner) {
  SceneTexture t;
  t.levels.push_back({16, 16, std::vector<std::uint32_t>(256, kOpaque)});
  for (std::uint32_t y = 8; y < 16; ++y)
    for (std::uint32_t x = 8; x < 16; ++x) t.levels[0].texels[y * 16 + x] = corner;
  t.levels.push_back({8, 8, std::vector<std::uint32_t>(64, kOpaque)});
  t.levels[1].texels[7 * 8 + 7] = corner;
  return t;
}

// A scene of one mesh with one quad whose coordinates span [u0, u1] x [v0, v1] and whose vertex alphas are `alpha0` (three corners) and `alpha1` (the fourth), drawn with `material`.
struct Quad {
  Scene scene;
  MeshItem item;
};
Quad quadOf(const Material& material, const SceneTexture& texture, float u0, float u1, float v0, float v1, float alpha0 = 1.0f, float alpha1 = 1.0f) {
  Quad q;
  q.scene.materials.push_back(material);
  q.scene.textures.push_back(texture);
  SceneMesh mesh;
  const float uv[4][2] = {{u0, v0}, {u1, v0}, {u0, v1}, {u1, v1}};
  for (int k = 0; k < 4; ++k) {
    SceneVertex v;
    v.colour[3] = k == 3 ? alpha1 : alpha0;
    v.uv[0] = uv[k][0];
    v.uv[1] = uv[k][1];
    mesh.vertices.push_back(v);
  }
  mesh.indices = {0, 1, 2, 1, 2, 3};
  q.scene.meshes.push_back(mesh);
  q.item = {0, 6, MaterialId{0}};
  return q;
}
AlphaBounds boundsOf(const Quad& q) { return itemAlphaBounds(q.scene, q.scene.meshes[0], q.item); }

Material texturedMaterial(Wrap wrap = Wrap::Clamp) {
  Material m;
  m.texture = TextureId{0};
  m.state.shade.textureAlpha = true;
  m.wrapU = m.wrapV = wrap;
  return m;
}

void theTexelsAnItemReachesBoundItsAlpha() {
  const SceneTexture picture = pictureOf(kGlass);
  const Material clamped = texturedMaterial();
  CHECK(boundsOf(quadOf(clamped, picture, 0.0f, 0.25f, 0.0f, 0.25f)) == (AlphaBounds{1.0f, 1.0f}));                   // the opaque corner: one everywhere
  const AlphaBounds across = boundsOf(quadOf(clamped, picture, 0.0f, 1.0f, 0.0f, 1.0f));
  CHECK(across.lo == 64.0f / 255.0f && across.hi == 1.0f);                                                             // the whole picture: the glass texels too
  CHECK(boundsOf(quadOf(clamped, picture, 0.75f, 0.9f, 0.75f, 0.9f)).hi == 64.0f / 255.0f);                            // inside the glass corner: below one everywhere
  // The bilinear read's neighbour: coordinates that end within a texel and a half of the glass reach it.
  CHECK(boundsOf(quadOf(clamped, picture, 0.0f, 6.0f / 16.0f, 0.0f, 0.25f)).lo == 1.0f);
  CHECK(boundsOf(quadOf(clamped, picture, 0.0f, 7.0f / 16.0f, 0.0f, 0.25f)).lo == 1.0f);                               // (the glass is beyond v's reach)
  CHECK(boundsOf(quadOf(clamped, picture, 0.0f, 7.0f / 16.0f, 0.0f, 7.0f / 16.0f)).lo == 64.0f / 255.0f);
  // A mip-mapped material reads the second level too, whose glass texel a box of first-level texels [0, 5] reaches only through the level's own neighbours: [0, 2.5 + 1.5] stays clear of texel 7.
  Material mipped = clamped;
  mipped.mipmapped = true;
  mipped.maxMipLevel = 1;
  CHECK(boundsOf(quadOf(mipped, picture, 0.0f, 5.0f / 16.0f, 0.0f, 5.0f / 16.0f)).lo == 1.0f);
  CHECK(boundsOf(quadOf(mipped, picture, 0.0f, 0.25f, 0.0f, 0.25f)).lo == 1.0f);
  SceneTexture coarse = picture;
  for (std::uint32_t& texel : coarse.levels[1].texels) texel = kGlass;   // a second level that is glass all over: only the mip-mapped material sees it
  CHECK(boundsOf(quadOf(mipped, coarse, 0.0f, 0.25f, 0.0f, 0.25f)).lo == 64.0f / 255.0f && boundsOf(quadOf(clamped, coarse, 0.0f, 0.25f, 0.0f, 0.25f)).lo == 1.0f);
}

void theWrapsDecideWhatIsReached() {
  const SceneTexture picture = pictureOf(kClear);
  // A repeat that stays clear of the edges reads its box; one that touches an edge, or goes past it, reads the whole axis (the read wraps round).
  CHECK(boundsOf(quadOf(texturedMaterial(Wrap::Repeat), picture, 0.2f, 0.3f, 0.2f, 0.3f)).lo == 1.0f);
  CHECK(boundsOf(quadOf(texturedMaterial(Wrap::Repeat), picture, 0.0f, 0.3f, 0.0f, 0.3f)).lo == 0.0f);
  CHECK(boundsOf(quadOf(texturedMaterial(Wrap::Repeat), picture, 1.2f, 1.3f, 1.2f, 1.3f)).lo == 0.0f);
  // A clamp clips coordinates past the edge to it.
  CHECK(boundsOf(quadOf(texturedMaterial(Wrap::Clamp), picture, -3.0f, 0.2f, -3.0f, 0.2f)).lo == 1.0f);
  // A region clamp reads its region whatever the coordinates; a region repeat is not bounded.
  Material region = texturedMaterial(Wrap::RegionClamp);
  region.regionMinU = region.regionMinV = 1;
  region.regionMaxU = region.regionMaxV = 4;
  CHECK(boundsOf(quadOf(region, picture, 0.0f, 9.0f, 0.0f, 9.0f)).lo == 1.0f);
  CHECK(boundsOf(quadOf(texturedMaterial(Wrap::RegionRepeat), picture, 0.2f, 0.3f, 0.2f, 0.3f)).lo == 0.0f);
  // A window glass's redraw (coordinates shifted each frame) reads the whole picture.
  Quad glass = quadOf(texturedMaterial(Wrap::Clamp), picture, 0.0f, 0.25f, 0.0f, 0.25f);
  glass.item.glass = true;
  CHECK(boundsOf(glass).lo == 0.0f && boundsOf(glass).hi == 1.0f);
}

void theCropMovesTheBox() {
  // The picture cut to its lower right quarter (the glass corner), as `cropTexture` leaves it: level 0 holds [8, 16) x [8, 16), level 1 [4, 8) x [4, 8).
  SceneTexture cut;
  cut.crop = {8, 8, 16, 16};
  cut.levels.push_back({8, 8, std::vector<std::uint32_t>(64, kGlass)});
  cut.levels.push_back({4, 4, std::vector<std::uint32_t>(16, kGlass)});
  cut.levels[0].texels[0] = kOpaque;   // the whole picture's texel (8, 8)
  const Material clamped = texturedMaterial();
  CHECK(boundsOf(quadOf(clamped, cut, 12.0f / 16.0f, 14.0f / 16.0f, 12.0f / 16.0f, 14.0f / 16.0f)) == (AlphaBounds{64.0f / 255.0f, 64.0f / 255.0f}));   // texels [10, 15] of the whole: none is (8, 8)
  CHECK(boundsOf(quadOf(clamped, cut, 9.0f / 16.0f, 14.0f / 16.0f, 9.0f / 16.0f, 14.0f / 16.0f)).hi == 1.0f);                                          // reaches (8, 8)
}

void theVertexAlphaAndTheTextureFunction() {
  const SceneTexture picture = pictureOf(kGlass);
  Material untextured;
  CHECK(boundsOf(quadOf(untextured, picture, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, 1.0f)) == (AlphaBounds{1.0f, 1.0f}));     // no texture: the vertices' alpha
  CHECK(boundsOf(quadOf(untextured, picture, 0.0f, 1.0f, 0.0f, 1.0f, 0.5f, 1.5f)) == (AlphaBounds{0.5f, 1.0f}));     // held at one
  Material noTextureAlpha = texturedMaterial();
  noTextureAlpha.state.shade.textureAlpha = false;
  CHECK(boundsOf(quadOf(noTextureAlpha, picture, 0.0f, 1.0f, 0.0f, 1.0f, 0.25f, 0.5f)) == (AlphaBounds{0.25f, 0.5f}));   // the texture's alpha is not read
  const Material modulate = texturedMaterial();
  const AlphaBounds product = boundsOf(quadOf(modulate, picture, 0.0f, 1.0f, 0.0f, 1.0f, 0.5f, 2.0f));
  CHECK(product.lo == 64.0f / 255.0f * 0.5f && product.hi == 1.0f);                                                   // the texel's times the vertex's, held at one
  Material decal = modulate;
  decal.state.shade.function = TextureFunction::Decal;
  CHECK(boundsOf(quadOf(decal, picture, 0.75f, 0.9f, 0.75f, 0.9f, 0.5f, 0.5f)) == (AlphaBounds{64.0f / 255.0f, 64.0f / 255.0f}));   // a decal: the texel's alone
}

void whatCannotBeBoundedSaysNothing() {
  const SceneTexture picture = pictureOf(kGlass);
  Quad q = quadOf(texturedMaterial(), picture, 0.0f, 0.25f, 0.0f, 0.25f);
  Quad noMaterial = q, pastIndices = q, badIndex = q, noTexels = q, noTexture = q;
  noMaterial.item.material = MaterialId{7};
  pastIndices.item.indexCount = 9;
  badIndex.scene.meshes[0].indices[2] = 40;
  noTexels.scene.textures[0].levels[0].texels.clear();
  noTexture.scene.materials[0].texture = TextureId{3};
  for (const Quad* bad : {&noMaterial, &pastIndices, &badIndex, &noTexels, &noTexture}) CHECK(boundsOf(*bad) == AlphaBounds{});
  CHECK(boundsOf(q) == (AlphaBounds{1.0f, 1.0f}));
}

// A mesh of triangles given by their corners, and the item that is all of it.
struct Triangles {
  SceneMesh mesh;
  MeshItem item;
};
Triangles trianglesOf(std::initializer_list<std::array<float, 9>> corners) {
  Triangles t;
  for (const std::array<float, 9>& c : corners) {
    for (int k = 0; k < 3; ++k) {
      SceneVertex v;
      for (int a = 0; a < 3; ++a) v.position[a] = c[static_cast<std::size_t>(3 * k + a)];
      t.mesh.indices.push_back(static_cast<std::uint32_t>(t.mesh.vertices.size()));
      t.mesh.vertices.push_back(v);
    }
  }
  t.item = {0, static_cast<std::uint32_t>(t.mesh.indices.size()), MaterialId{0}};
  return t;
}
bool overlaps(const Triangles& t) { return itemOverlapsItselfInPlane(t.mesh, t.item); }

void trianglesThatShareAPartOfAPlaneAreFound() {
  // A wall at x 100 to 110 (far from the origin, as a course's is), y 0 to 10, in the plane z = 50: two triangles that share its diagonal do not overlap, nor do two walls that share an edge or a corner.
  const std::array<float, 9> lower{100, 0, 50, 110, 0, 50, 100, 10, 50}, upper{110, 0, 50, 110, 10, 50, 100, 10, 50};
  const std::array<float, 9> beside{110, 0, 50, 120, 0, 50, 110, 10, 50}, atCorner{110, 10, 50, 120, 10, 50, 110, 20, 50};
  CHECK(!overlaps(trianglesOf({lower})));
  CHECK(!overlaps(trianglesOf({lower, upper})));
  CHECK(!overlaps(trianglesOf({lower, upper, beside, atCorner})));
  // The same triangle twice, one inside another, and two that cross (a common part that is neither's corner) do; so does one a hair off the plane (0.001 at a reach of 120: within a ten-thousandth).
  CHECK(overlaps(trianglesOf({lower, lower})));
  CHECK(overlaps(trianglesOf({lower, {101, 1, 50, 103, 1, 50, 101, 3, 50}})));
  CHECK(overlaps(trianglesOf({lower, upper, {104, 4, 50, 114, 4, 50, 104, 14, 50}})));
  CHECK(overlaps(trianglesOf({lower, {101, 1, 50.001f, 103, 1, 50.001f, 101, 3, 50.001f}})));
  // A neighbour whose edge comes 0.00005 into the wall (a T-junction that is not one; less than a millionth of the reach, which once passed for a shared edge) overlaps; so does one of 0.01 at a reach of 10000 (a few pixels wide near the camera).
  CHECK(overlaps(trianglesOf({lower, upper, {109.99995f, 0, 50, 120, 0, 50, 109.99995f, 10, 50}})));
  CHECK(overlaps(trianglesOf({{10000, 0, 0, 10010, 0, 0, 10000, 10, 0}, {10010, 0, 0, 10010, 10, 0, 10000, 10, 0}, {10009.99f, 0, 0, 10020, 0, 0, 10009.99f, 10, 0}})));
  // A plane 0.02 off (past the ten-thousandth of the reach of 120, 0.012) is another plane.
  CHECK(!overlaps(trianglesOf({lower, {101, 1, 50.02f, 103, 1, 50.02f, 101, 3, 50.02f}})));
  // In front of the plane, or in a plane that crosses it (a line in common, no area), they do not; a slanted plane is read as any other.
  CHECK(!overlaps(trianglesOf({lower, {101, 1, 51, 103, 1, 51, 101, 3, 51}})));
  CHECK(!overlaps(trianglesOf({lower, {105, 0, 45, 105, 10, 45, 105, 5, 55}})));
  CHECK(overlaps(trianglesOf({{0, 0, 0, 10, 0, 10, 0, 10, 0}, {1, 1, 1, 3, 1, 3, 1, 3, 1}})));
  CHECK(!overlaps(trianglesOf({{0, 0, 0, 10, 0, 10, 0, 10, 0}, {10, 0, 10, 10, 10, 10, 0, 10, 0}})));
  // A triangle with no area covers nothing; an item that cannot be read is taken as overlapping.
  CHECK(!overlaps(trianglesOf({lower, {101, 1, 50, 103, 3, 50, 102, 2, 50}})));
  Triangles past = trianglesOf({lower, upper}), badIndex = past;
  past.item.indexCount = 9;
  badIndex.mesh.indices[4] = 77;
  CHECK(overlaps(past) && overlaps(badIndex));
  // An item of more triangles than are looked at is taken as overlapping, though these are a row of separate ones; one fewer is looked at.
  Triangles row;
  for (std::size_t i = 0; i <= kMostOverlapTriangles; ++i) {
    const float x = 2.0f * static_cast<float>(i);
    for (const auto& c : {std::array<float, 3>{x, 0, 0}, std::array<float, 3>{x + 1, 0, 0}, std::array<float, 3>{x, 1, 0}}) {
      SceneVertex v;
      std::copy(c.begin(), c.end(), v.position);
      row.mesh.indices.push_back(static_cast<std::uint32_t>(row.mesh.vertices.size()));
      row.mesh.vertices.push_back(v);
    }
  }
  row.item = {0, static_cast<std::uint32_t>(row.mesh.indices.size()), MaterialId{0}};
  CHECK(overlaps(row));
  row.item.indexCount -= 3;
  CHECK(!overlaps(row));
}

// The split of a car item by triangle (car_split.h): each triangle by its own bounds, short solid runs joined to the runs around them, nothing when no run is solid.
void aCarItemSplitsIntoRunsByTriangle() {
  const auto sceneOf = [](std::initializer_list<float> alphas) {   // an untextured material: a triangle's alpha is its vertices'
    Scene scene;
    scene.materials.push_back(Material{});
    SceneMesh mesh;
    for (const float alpha : alphas) {
      for (int k = 0; k < 3; ++k) {
        SceneVertex v;
        v.colour[3] = alpha;
        mesh.indices.push_back(static_cast<std::uint32_t>(mesh.vertices.size()));
        mesh.vertices.push_back(v);
      }
    }
    scene.meshes.push_back(mesh);
    return scene;
  };
  // 10 solid, 3 translucent, 3 solid (too short alone), 2 translucent, 12 solid: triangles [0, 10) solid, [10, 18) with the material's steps, [18, 30) solid.
  std::initializer_list<float> alphas = {1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0.5f, 0.5f, 0.5f, 1, 1, 1, 0.5f, 0.5f, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1};
  const Scene scene = sceneOf(alphas);
  const MeshItem item{0, 90, MaterialId{0}};
  const std::vector<TriangleRun> runs = splitCarItem(scene, scene.meshes[0], item);
  CHECK(runs.size() == 3);
  if (runs.size() == 3) {
    CHECK((runs[0] == TriangleRun{0, 30, true}) && (runs[1] == TriangleRun{30, 24, false}) && (runs[2] == TriangleRun{54, 36, true}));
  }
  const std::vector<TriangleRun> fine = splitCarItem(scene, scene.meshes[0], item, 3);   // a shorter least run keeps the short one
  CHECK(fine.size() == 5 && fine[2] == (TriangleRun{39, 9, true}));
  const MeshItem part{30, 18, MaterialId{0}};   // an item from the middle: indices of the mesh
  CHECK(splitCarItem(scene, scene.meshes[0], part).empty());   // no solid run of eight
  CHECK(splitCarItem(scene, scene.meshes[0], MeshItem{0, 89, MaterialId{0}}).empty());   // not whole triangles
  const Scene translucent = sceneOf({0.9f, 0.9f, 0.9f, 0.9f, 0.9f, 0.9f, 0.9f, 0.9f, 0.9f});
  CHECK(splitCarItem(translucent, translucent.meshes[0], MeshItem{0, 27, MaterialId{0}}).empty());
  const Scene solid = sceneOf({1, 1, 1, 1, 1, 1, 1, 1, 1});
  const std::vector<TriangleRun> whole = splitCarItem(solid, solid.meshes[0], MeshItem{0, 27, MaterialId{0}});
  CHECK(whole.size() == 1 && whole[0] == (TriangleRun{0, 27, true}));
}

// The split's step (`carSolidStep`): the race's car body (source over, the race test, the alpha written) keeps its pixels of alpha one in the passing high band's step alone, the first, with or without the reference from
// the shader, and draws them alone as one step that takes every pixel with the high band's reference. A test whose pixels of alpha one fail it keeps them in the failing high band, the third step. Not split: a
// paint colour, a blend that is not source over, a state that leaves the picture's alpha alone (source over or unblended), one whose pixels of alpha one no step keeps.
void theSplitsStepIsTheOneThatKeepsAlphaOne() {
  Material body;
  body.state.output.blend = {true, BlendTerm::Source, BlendTerm::Destination, BlendFactor::SourceAlpha, BlendTerm::Destination, 0};
  body.state.output.alphaTest = {true, Compare::Greater, 0x40, AlphaFail::ColourOnly};
  for (const bool fromShader : {false, true}) {
    const std::optional<CarSolidStep> step = carSolidStep(body, fromShader);
    CHECK(step.has_value());
    if (!step) continue;
    const StepPlan plan = planSteps(body.state.output, fromShader);
    CHECK(step->oneStep == 0 && plan.count == (fromShader ? 2u : 3u));
    CHECK(step->solid.side == StepSide::Passing && takesEveryPixel(step->solid) && !step->solid.markOnly && step->solid.stencilRef == 0x80);
    CHECK(fromShader ? plan.step[0].stencilFromShader : (plan.step[0].pixels & PASS_VARIANT_BAND_HIGH) != 0 && plan.step[0].stencilRef == 0x80);
  }
  Material unblended = body;
  unblended.state.output.blend.enabled = false;
  CHECK(carSolidStep(unblended, false).has_value());
  Material failing = body;   // alpha one fails `alpha < 0x40` and writes its colour and alpha: the failing side's high band, after the passing side's pair
  failing.state.output.alphaTest = {true, Compare::Less, 0x40, AlphaFail::ColourOnly};
  const std::optional<CarSolidStep> fails = carSolidStep(failing, false);
  CHECK(fails.has_value() && fails->oneStep == 2 && fails->solid.side == StepSide::Failing);
  Material painted = body;
  painted.paintColour = true;
  CHECK(!carSolidStep(painted, false));
  Material added = body;
  added.state.output.blend = {true, BlendTerm::Source, BlendTerm::Zero, BlendFactor::SourceAlpha, BlendTerm::Destination, 0};
  CHECK(!carSolidStep(added, false));
  Material leavesAlpha = body;   // the solid pipeline would write an alpha of 1.0 the game's draw does not, under no mark
  leavesAlpha.state.output.write.alpha = false;
  CHECK(!carSolidStep(leavesAlpha, false) && !carSolidStep(leavesAlpha, true));
  leavesAlpha.state.output.blend.enabled = false;
  CHECK(!carSolidStep(leavesAlpha, false));
  Material keepsNone = body;   // every pixel fails and is not drawn
  keepsNone.state.output.alphaTest = {true, Compare::Never, 0x40, AlphaFail::Keep};
  CHECK(!carSolidStep(keepsNone, false));
}

// The order a split item is drawn in (`forEachSplitDraw`): the steps in order, the runs in index order in each, a solid run only in the step that keeps alpha one.
void aSplitItemIsDrawnInTheStepsOrder() {
  const std::vector<TriangleRun> runs = {{0, 24, true}, {24, 6, false}, {30, 30, true}};
  std::vector<std::array<unsigned, 3>> order;
  forEachSplitDraw(3, 1, runs, [&](unsigned step, std::size_t run, bool solid) { order.push_back({step, static_cast<unsigned>(run), solid ? 1u : 0u}); });
  const std::vector<std::array<unsigned, 3>> want = {{0, 1, 0}, {1, 0, 1}, {1, 1, 0}, {1, 2, 1}, {2, 1, 0}};
  CHECK(order == want);
  order.clear();
  forEachSplitDraw(1, 0, runs, [&](unsigned step, std::size_t run, bool solid) { order.push_back({step, static_cast<unsigned>(run), solid ? 1u : 0u}); });
  CHECK((order == std::vector<std::array<unsigned, 3>>{{0, 0, 1}, {0, 1, 0}, {0, 2, 1}}));
}

// An anisotropic read (`Material::aniso`) takes taps up to half the anisotropy either side along its major axis: the box widens by them, in each level's texels, over the levels the material holds (`maxMipLevel`).
void theAnisotropicTapsWidenTheReach() {
  const SceneTexture picture = pictureOf(kGlass);   // 16 x 16, the glass in [8, 16)^2 of the first level
  const Material plain = texturedMaterial();
  Material aniso = plain;
  aniso.aniso = true;
  aniso.maxMipLevel = 1;
  const Quad cornerOnly = quadOf(plain, picture, 0.0f, 0.125f, 0.0f, 0.125f);   // texels [0, 2]: nine texels of the glass away
  CHECK(boundsOf(cornerOnly) == (AlphaBounds{1.0f, 1.0f}));
  CHECK(boundsOf(quadOf(aniso, picture, 0.0f, 0.125f, 0.0f, 0.125f)).lo == 64.0f / 255.0f);   // the taps reach it
  // A level the material does not hold stays out: with one level the second level's glass texel is not read.
  SceneTexture oneLevel = picture;
  oneLevel.levels.resize(1);
  oneLevel.levels[0].texels.assign(256, kOpaque);
  aniso.maxMipLevel = 0;
  CHECK(boundsOf(quadOf(aniso, oneLevel, 0.0f, 0.125f, 0.0f, 0.125f)) == (AlphaBounds{1.0f, 1.0f}));
  // A crop whose corner a coarser level truncates: the corner 33 of a texture 128 wide is 16.5 texels along at the second level, held from 16. The box [0, 20] of the first level's texels reaches, with the taps' 8 texels and
  // the bilinear 1.5, the second level's held texel 3 at best; the clear texel 4 is in reach only through the one texel more the truncation needs (a margin of 8 alone misses it).
  SceneTexture cropped;
  cropped.crop = {33, 33, 128, 128};
  cropped.levels.push_back({32, 32, std::vector<std::uint32_t>(32 * 32, kOpaque)});
  cropped.levels.push_back({16, 16, std::vector<std::uint32_t>(16 * 16, kOpaque)});
  cropped.levels[1].texels[2 * 16 + 4] = kClear;
  aniso.maxMipLevel = 1;
  CHECK(boundsOf(quadOf(aniso, cropped, 0.0f, 20.0f / 128.0f, 0.0f, 20.0f / 128.0f)).lo == 0.0f);
  CHECK(boundsOf(quadOf(plain, cropped, 0.0f, 20.0f / 128.0f, 0.0f, 20.0f / 128.0f)).lo == 1.0f);   // (no taps, no second level read: opaque)
}

}  // namespace

int main() {
  aCarItemSplitsIntoRunsByTriangle();
  theSplitsStepIsTheOneThatKeepsAlphaOne();
  aSplitItemIsDrawnInTheStepsOrder();
  theTexelsAnItemReachesBoundItsAlpha();
  theWrapsDecideWhatIsReached();
  theCropMovesTheBox();
  theAnisotropicTapsWidenTheReach();
  theVertexAlphaAndTheTextureFunction();
  whatCannotBeBoundedSaysNothing();
  trianglesThatShareAPartOfAPlaneAreFound();
  if (g_failures != 0) std::printf("%d check(s) failed\n", g_failures);
  return g_failures == 0 ? 0 : 1;
}
