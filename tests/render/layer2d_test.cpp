// The 2D layer's slot (src/render/frontend/layer2d.h): the value-by-value hash and the id ranges. What each check protects is stated at it.
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <initializer_list>
#include <utility>

#include "check.h"
#include "render/frontend/layer2d.h"
#include "render/frontend/texture_id.h"

using namespace kamata::render;

namespace {

Layer2d sampleLayer() {
  Layer2d layer;
  Quad2d plate;
  plate.x = 8.0f;
  plate.y = 400.0f;
  plate.width = 120.0f;
  plate.height = 32.0f;
  plate.colour = {0.0f, 0.0f, 0.0f, 0.5f};
  layer.quads.push_back(plate);
  Quad2d digit;
  digit.x = 16.0f;
  digit.y = 404.0f;
  digit.width = 16.0f;
  digit.height = 24.0f;
  digit.u0 = 0.25f;
  digit.u1 = 0.5f;
  digit.texture = TextureId{static_cast<std::uint32_t>(kFirstHudTexture) + 7u};
  digit.blend = Blend2d::Additive;
  digit.angle = 0.5f;
  digit.pivotX = 24.0f;
  digit.pivotY = 416.0f;
  digit.filter = Filter2d::Point;
  layer.quads.push_back(digit);
  Triangle2d marker;
  marker.x0 = 20.0f;
  marker.y0 = 40.0f;
  marker.x1 = 40.0f;
  marker.y1 = 40.0f;
  marker.x2 = 30.0f;
  marker.y2 = 20.0f;
  marker.colour0 = {1.0f, 0.0f, 0.0f, 1.0f};
  marker.colour1 = {0.0f, 1.0f, 0.0f, 0.5f};
  marker.colour2 = {0.0f, 0.0f, 1.0f, 1.0f};
  layer.triangles.push_back(marker);
  return layer;
}

}  // namespace

// One suite of a merged test executable: its runner's main calls it (tests/suite_runner.h).
int runLayer2dUnit() {
  // The golden hash of a fixed layer: any change to the hash's order or content, or to a field, shows here and must bump kLayer2dVersion. It is the
  // same on MSVC and clang-cl (verified before the pull request: the value was equal on both).
  constexpr std::uint64_t kGolden = 0x096cf9c0d680ce50ull;   // version 7 (the quad's alpha test; only the version moved the value; version 6's was 0xe280afb91e85f8e5); version 6 (Blend2d::Scale; only the version moved the value; version 5's was 0xaa929dda1e278262); version 5 (the bound pictures, 16,384 triangles; only the version moved the value); version 4's was 0xee359a26ae7bd40f, version 3's (the layer's width) 0x13caa5c79730ccbc, version 2's 0x361f44855627ab07
  const Layer2d layer = sampleLayer();
  const std::uint64_t hash = hashLayer2d(layer);
  std::printf("layer2d hash %016llx\n", static_cast<unsigned long long>(hash));
  CHECK(hash == kGolden);

  // The width is part of the value (version 3): the same quads on a wider layer hash differently, and the width test shared by the producer and the pass.
  Layer2d wide = sampleLayer();
  wide.width = 853.0f;
  CHECK(hashLayer2d(wide) != hash);
  CHECK(validLayer2dWidth(640.0f) && validLayer2dWidth(853.3f) && validLayer2dWidth(kLayer2dMaxWidth) && !validLayer2dWidth(639.0f) && !validLayer2dWidth(kLayer2dMaxWidth + 1.0f) && !validLayer2dWidth(std::nanf("")));

  // The count is hashed, not the capacity: the same quads in a vector with spare room hash the same.
  Layer2d roomy = sampleLayer();
  roomy.quads.reserve(4096);
  CHECK(hashLayer2d(roomy) == hash);

  // The order is part of the value: the layer is drawn back to front.
  Layer2d swapped = sampleLayer();
  std::swap(swapped.quads[0], swapped.quads[1]);
  CHECK(hashLayer2d(swapped) != hash);

  // Every field counts (one change each, a member the hasher forgot is also stopped at build time by its structured binding).
  const auto changed = [&](auto edit) {
    Layer2d other = sampleLayer();
    edit(other.quads[1]);
    return hashLayer2d(other) != hash;
  };
  CHECK(changed([](Quad2d& q) { q.x += 1.0f; }));
  CHECK(changed([](Quad2d& q) { q.v1 = 0.5f; }));
  CHECK(changed([](Quad2d& q) { q.colour.green = 0.5f; }));
  CHECK(changed([](Quad2d& q) { q.blend = Blend2d::Alpha; }));
  CHECK(changed([](Quad2d& q) { q.angle = 0.25f; }));
  CHECK(changed([](Quad2d& q) { q.pivotX = 0.0f; }));
  CHECK(changed([](Quad2d& q) { q.pivotY = 0.0f; }));
  CHECK(changed([](Quad2d& q) { q.filter = Filter2d::Linear; }));
  CHECK(changed([](Quad2d& q) { q.texture = kNoTexture; }));
  // Version 7's alpha test: on it is part of the value, its reference with it; off, the reference is not read and not hashed (a layer without the test hashes as before but for the version).
  CHECK(changed([](Quad2d& q) { q.alphaTest = AlphaTest2d::LessEqual; }));
  {
    Layer2d tested = sampleLayer();
    tested.quads[1].alphaTest = AlphaTest2d::LessEqual;
    tested.quads[1].alphaRef = 0x3A;
    Layer2d other = tested;
    other.quads[1].alphaRef = 0x3B;
    CHECK(hashLayer2d(tested) != hashLayer2d(other));
    Layer2d off = sampleLayer();
    off.quads[1].alphaRef = 0x3A;   // the test is off: the reference is ignored
    CHECK(hashLayer2d(off) == hash);
  }
  CHECK(hashLayer2d(Layer2d{}) != hash);
  // The triangles are part of the value: their count, their order, and every field of each.
  const auto changedTriangle = [&](auto edit) {
    Layer2d other = sampleLayer();
    edit(other.triangles[0]);
    return hashLayer2d(other) != hash;
  };
  CHECK(changedTriangle([](Triangle2d& t) { t.x0 += 1.0f; }));
  CHECK(changedTriangle([](Triangle2d& t) { t.y0 += 1.0f; }));
  CHECK(changedTriangle([](Triangle2d& t) { t.x1 += 1.0f; }));
  CHECK(changedTriangle([](Triangle2d& t) { t.y1 += 1.0f; }));
  CHECK(changedTriangle([](Triangle2d& t) { t.x2 += 1.0f; }));
  CHECK(changedTriangle([](Triangle2d& t) { t.y2 += 1.0f; }));
  CHECK(changedTriangle([](Triangle2d& t) { t.colour0.red = 0.5f; }));
  CHECK(changedTriangle([](Triangle2d& t) { t.colour1.alpha = 1.0f; }));
  CHECK(changedTriangle([](Triangle2d& t) { t.colour2.blue = 0.5f; }));
  CHECK(changedTriangle([](Triangle2d& t) { t.blend = Blend2d::Additive; }));
  CHECK(changedTriangle([](Triangle2d& t) { t.blend = Blend2d::Scale; }));   // version 6
  CHECK(changedTriangle([](Triangle2d& t) { t.blend = Blend2d::AddColour; }));   // version 7
  // Version 4's fields: the texture, its coordinates at each corner, the filter, the place among the quads.
  CHECK(changedTriangle([](Triangle2d& t) { t.filter = Filter2d::Point; }));
  CHECK(changedTriangle([](Triangle2d& t) { t.texture = kFirstHudTexture; }));
  CHECK(changedTriangle([](Triangle2d& t) { t.u0 = 0.5f; }));
  CHECK(changedTriangle([](Triangle2d& t) { t.v0 = 0.5f; }));
  CHECK(changedTriangle([](Triangle2d& t) { t.u1 = 0.5f; }));
  CHECK(changedTriangle([](Triangle2d& t) { t.v1 = 0.5f; }));
  CHECK(changedTriangle([](Triangle2d& t) { t.u2 = 0.5f; }));
  CHECK(changedTriangle([](Triangle2d& t) { t.v2 = 0.5f; }));
  CHECK(changedTriangle([](Triangle2d& t) { t.quadsBefore = 1; }));
  {
    // Between the quads or after them is a different value even where it draws the same (quadsBefore 2 of a two-quad layer against the default).
    Layer2d atCount = sampleLayer();
    atCount.triangles[0].quadsBefore = 2;
    CHECK(hashLayer2d(atCount) != hash);
  }
  // The defaults keep the rule of versions 2 and 3: a triangle built as before is untextured and after every quad.
  CHECK(Triangle2d{}.texture == kNoTexture && Triangle2d{}.quadsBefore == kAfterAllQuads && Triangle2d{}.filter == Filter2d::Linear);
  Layer2d twoTriangles = sampleLayer();
  twoTriangles.triangles.push_back(twoTriangles.triangles[0]);
  CHECK(hashLayer2d(twoTriangles) != hash);
  Layer2d aThenB = sampleLayer(), bThenA = sampleLayer();   // the order of two different triangles is part of the value
  Triangle2d other = aThenB.triangles[0];
  other.x0 += 5.0f;
  aThenB.triangles.push_back(other);
  bThenA.triangles.insert(bThenA.triangles.begin(), other);
  CHECK(hashLayer2d(aThenB) != hashLayer2d(bThenA));
  Layer2d noTriangles = sampleLayer();
  noTriangles.triangles.clear();
  CHECK(hashLayer2d(noTriangles) != hash);

  // The id ranges: the HUD's start at kFirstHudTexture, the flat colour is in none.
  CHECK(isHudTexture(kFirstHudTexture));
  CHECK(!isHudTexture(TextureId{0}));
  CHECK(!isHudTexture(TextureId{static_cast<std::uint32_t>(kFirstHudTexture) - 1u}));
  CHECK(!isHudTexture(kNoTexture));

  CHECK(withinCapacity(layer));
  Layer2d full;
  full.quads.resize(kMaxQuads2d);
  CHECK(withinCapacity(full));
  full.quads.emplace_back();
  CHECK(!withinCapacity(full));
  Layer2d fullTriangles;
  fullTriangles.triangles.resize(kMaxTriangles2d);
  CHECK(withinCapacity(fullTriangles));
  fullTriangles.triangles.emplace_back();
  CHECK(!withinCapacity(fullTriangles));

  // The triangles' place among the quads (version 4, trianglesInOrder): never going back, never past the quad count but for the default.
  const auto placed = [](std::initializer_list<std::uint32_t> places, std::size_t quads) {
    Layer2d l;
    l.quads.resize(quads);
    for (const std::uint32_t p : places) {
      Triangle2d t;
      t.quadsBefore = p;
      l.triangles.push_back(t);
    }
    return trianglesInOrder(l);
  };
  CHECK(trianglesInOrder(Layer2d{}));                                // nothing to place
  CHECK(trianglesInOrder(layer));                                    // the defaults
  CHECK(placed({0, 0, 1, 1, 2}, 2));                                 // under every quad, between, at the count; equal steps
  CHECK(placed({0, 2, kAfterAllQuads, kAfterAllQuads}, 2));          // the default after explicit places
  CHECK(placed({1}, 1) && placed({0}, 0));
  CHECK(!placed({1, 0}, 2));                                         // goes back
  CHECK(!placed({kAfterAllQuads, 1}, 2));                            // an explicit place after a default goes back
  CHECK(!placed({3}, 2));                                            // names a quad the layer lacks: refused, not clamped
  CHECK(!placed({1}, 0));

  // The bound pictures (version 5): neither a HUD sheet nor "no texture"; a layer that names one is told apart (the race's frame builder refuses it).
  CHECK(isBoundPicture(kBoundPicture0) && isBoundPicture(kBoundPicture1) && !isBoundPicture(kNoTexture) && !isBoundPicture(kFirstHudTexture));
  CHECK(!isHudTexture(kBoundPicture0) && !isHudTexture(kBoundPicture1) && boundPictureIndex(kBoundPicture1) == 1);
  CHECK(!namesBoundPicture(layer));
  Layer2d bound = sampleLayer();
  bound.quads[0].texture = kBoundPicture1;
  CHECK(namesBoundPicture(bound));
  Layer2d boundTriangle = sampleLayer();
  boundTriangle.triangles[0].texture = kBoundPicture0;
  CHECK(namesBoundPicture(boundTriangle) && hashLayer2d(boundTriangle) != hash);

  if (g_failures != 0) {
    std::printf("%d check(s) failed\n", g_failures);
    return 1;
  }
  std::printf("layer2d_unit: ok\n");
  return 0;
}
