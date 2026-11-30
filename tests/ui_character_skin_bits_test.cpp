// The cinematic character's skinning in lanes against the one-vertex program, bit for bit (src/ui/cinematic/character_skin.cpp, src/core/vec4_lanes.h). `character_skin.cpp` runs a skin group's vertices as lanes in loops the
// compilers vectorise; this test keeps the scalar program it replaced (the game's order: `core::transform`, `core::scale`, `core::add`, one bone or four, the clamps) as the reference, feeds seeded random matrices,
// positions, normals and weights (many zeros, and negative products, so that a zero weight meets a negative number: the sign of a zero matters), and compares every output float and integer by its bits. The cases: rigid and
// skinned parts, with and without a morph; runs of 1, 127, 128, 129 and 300 vertices (a chunk is 128); a group that names a bone twice, and 0xFFFF (bone 0) next to a real bone 0; vertices no group covers; weights shorter than
// the vertex count; an empty part. A golden hash of all the outputs is pinned. The test is registered twice: with `character_skin.cpp` as the project builds it, and with that file built for AVX2 (which has a fused
// multiply-add: `ui_character_skin_bits_avx2`, like `unit_avx2_fma`), where a contraction of the lanes' products and sums would break the equality.
#include <array>
#include <bit>
#include <cstdint>
#include <cstdio>
#include <vector>

#include "check.h"
#include "core/vec4.h"
#include "core/vec4_lanes.h"
#include "ui/cinematic/character_skin.h"

int g_failures = 0;

namespace {

using namespace kamata;

// The golden hash of every output of the cases below (the same on every build).
constexpr std::uint64_t kGolden = 0x9ee9805830952a2aull;

struct Random {
  std::uint64_t state = 0x9E3779B97F4A7C15ull;
  std::uint32_t next() {
    state ^= state >> 12;
    state ^= state << 25;
    state ^= state >> 27;
    return static_cast<std::uint32_t>((state * 0x2545F4914F6CDD1Dull) >> 32);
  }
  // A float in [-range, range], or one of the awkward ones: +0, -0, a tiny one.
  float real(float range) {
    const std::uint32_t pick = next() % 12;
    if (pick == 0) return 0.0f;
    if (pick == 1) return -0.0f;
    if (pick == 2) return 1.0e-30f * (next() % 2 ? 1.0f : -1.0f);
    return (static_cast<float>(next() % 200001) / 100000.0f - 1.0f) * range;
  }
};

// ---- The reference: the one-vertex program, as `character_skin.cpp` had it before the lanes. ----

constexpr float kInverse255 = std::bit_cast<float>(0x3B808081u);

struct VertexBones {
  std::array<std::uint16_t, 4> bone{};
  std::array<std::uint8_t, 4> weight{};
};

template <class Visit>
void forEachVertexBones(const ui::PartVertices& part, Visit visit) {
  const std::size_t count = part.positions.size();
  if (part.groups.empty()) {
    for (std::size_t v = 0; v < count; ++v) {
      VertexBones b;
      b.bone[0] = part.rigidBone;
      visit(v, b);
    }
    return;
  }
  std::size_t at = 0;
  for (const ui::SkinGroup& g : part.groups) {
    for (std::uint32_t i = 0; i < g.vertexCount && at < count; ++i, ++at) {
      VertexBones b;
      for (std::size_t k = 0; k < 4; ++k) b.bone[k] = g.bones[k] == 0xFFFF ? std::uint16_t{0} : g.bones[k];
      if (at < part.weights.size()) b.weight = part.weights[at];
      visit(at, b);
    }
  }
  for (; at < count; ++at) visit(at, VertexBones{});
}

bool morphs(const ui::PartVertices& part) { return !part.morphPositions.empty(); }

core::Vec4 positionOf(const ui::PartVertices& part, std::size_t v) {
  const auto lane = [&](std::size_t k) {
    const float a = static_cast<float>(part.positions[v][k]);
    if (!morphs(part)) return a;
    return a * part.weightA + static_cast<float>(part.morphPositions[v][k]) * part.weightB;
  };
  return {lane(0) * part.positionScale, lane(1) * part.positionScale, lane(2) * part.positionScale, 1.0f};
}

core::Vec4 normalOf(const ui::PartVertices& part, std::size_t v) {
  const auto lane = [&](std::size_t k) {
    const float a = part.normals[v][k];
    if (!morphs(part)) return a;
    return a * part.weightA + part.morphNormals[v][k] * part.weightB;
  };
  return {lane(0), lane(1), lane(2), 0.0f};
}

template <class Weight>
core::Vec4 blend4(const std::array<core::Vec4, 4>& r, const std::array<std::uint8_t, 4>& weight, Weight weightOf) {
  const auto scaled = [&](std::size_t k) { return core::scale(r[k], weightOf(weight[k])); };
  return core::add(core::add(core::add(scaled(0), scaled(1)), scaled(2)), scaled(3));
}

core::Vec4 turnedNormal(const ui::PartVertices& part, std::size_t v, const VertexBones& bones, std::span<const core::Mat4> matrices) {
  const core::Vec4 n = normalOf(part, v);
  if (part.groups.empty()) return core::transform(matrices[bones.bone[0]], n);
  std::array<core::Vec4, 4> r;
  for (std::size_t k = 0; k < 4; ++k) r[k] = core::transform(matrices[bones.bone[k]], n);
  return blend4(r, bones.weight, [](std::uint8_t w) { return static_cast<float>(w) * kInverse255; });
}

void referencePositions(const ui::PartVertices& part, std::span<const core::Mat4> matrices, std::vector<core::Vec4>& out) {
  out.resize(part.positions.size());
  forEachVertexBones(part, [&](std::size_t v, const VertexBones& bones) {
    const core::Vec4 p = positionOf(part, v);
    if (part.groups.empty()) {
      out[v] = core::transform(matrices[bones.bone[0]], p);
      return;
    }
    std::array<core::Vec4, 4> r;
    for (std::size_t k = 0; k < 4; ++k) r[k] = core::transform(matrices[bones.bone[k]], p);
    out[v] = blend4(r, bones.weight, [](std::uint8_t w) { return static_cast<float>(w); });
  });
}

void referenceColours(const ui::PartVertices& part, std::span<const core::Mat4> matrices, const core::Mat4& lightRows, std::vector<std::array<std::int32_t, 4>>& out) {
  out.resize(part.positions.size());
  const auto positive = [](float x) { return x > 0.0f ? x : 0.0f; };
  forEachVertexBones(part, [&](std::size_t v, const VertexBones& bones) {
    const core::Vec4 r = turnedNormal(part, v, bones, matrices);
    const float x = positive(r.x), y = positive(r.y), z = positive(r.z);
    const core::Vec4 colour = core::transform(lightRows, {x * x, y * y, z * z, 1.0f});
    core::Vec4 c = core::multiply(colour, {255.0f, 255.0f, 255.0f, 2048.0f});
    c.x = c.x > 0.0f ? c.x : 0.0f;
    c.y = c.y > 0.0f ? c.y : 0.0f;
    c.z = c.z > 0.0f ? c.z : 0.0f;
    c.w = c.w > 255.0f ? c.w : 255.0f;
    c.x = c.x < 255.0f ? c.x : 255.0f;
    c.y = c.y < 255.0f ? c.y : 255.0f;
    c.z = c.z < 255.0f ? c.z : 255.0f;
    out[v] = core::toIntegers(c);
  });
}

void referenceEnvironment(const ui::PartVertices& part, std::span<const core::Mat4> matrices, float halfWidth, float halfHeight, std::vector<std::array<float, 2>>& out) {
  out.resize(part.positions.size());
  forEachVertexBones(part, [&](std::size_t v, const VertexBones& bones) {
    const core::Vec4 r = turnedNormal(part, v, bones, matrices);
    out[v] = {(r.x + 1.0f) * halfWidth, (r.y + 1.0f) * halfHeight};
  });
}

// ---- The data and the comparison. ----

std::uint64_t g_hash = 14695981039346656037ull;
void mix(std::uint32_t word) {
  for (int i = 0; i < 4; ++i) {
    g_hash ^= (word >> (8 * i)) & 0xFFu;
    g_hash *= 1099511628211ull;
  }
}
std::uint32_t bitsOf(float f) { return std::bit_cast<std::uint32_t>(f); }

core::Mat4 randomMatrix(Random& rng) {
  core::Mat4 m;
  for (auto& row : m.row) row = {rng.real(3.0f), rng.real(3.0f), rng.real(3.0f), rng.real(3.0f)};
  return m;
}

struct Case {
  const char* name;
  std::size_t count;
  std::vector<ui::SkinGroup> groups;   // empty: a rigid part
  std::size_t weightCount;              // how many vertices have weights (a skinned part)
  bool morph;
  bool zeros = false;                   // positions, normals and most weights zero: a zero meets a negative product
};

void runCase(const Case& c, Random& rng, const std::vector<core::Mat4>& matrices, const core::Mat4& lightRows) {
  std::vector<std::array<std::int16_t, 3>> positionsA(c.count), positionsB(c.count);
  std::vector<std::array<float, 3>> normalsA(c.count), normalsB(c.count);
  std::vector<std::array<std::uint8_t, 4>> weights(c.weightCount);
  for (std::size_t v = 0; v < c.count; ++v) {
    for (std::size_t k = 0; k < 3; ++k) {
      positionsA[v][k] = c.zeros ? std::int16_t{0} : static_cast<std::int16_t>(rng.next() % 601 - 300);
      positionsB[v][k] = c.zeros ? std::int16_t{0} : static_cast<std::int16_t>(rng.next() % 601 - 300);
      normalsA[v][k] = c.zeros ? 0.0f : rng.real(1.0f);
      normalsB[v][k] = c.zeros ? 0.0f : rng.real(1.0f);
    }
  }
  for (auto& w : weights) {
    for (auto& b : w) b = static_cast<std::uint8_t>(c.zeros ? (rng.next() % 8 == 0 ? 7 : 0) : (rng.next() % 3 == 0 ? 0 : rng.next() % 256));
  }
  ui::PartVertices part;
  part.positions = positionsA;
  part.normals = normalsA;
  if (c.morph) {
    part.morphPositions = positionsB;
    part.morphNormals = normalsB;
  }
  part.weightA = 0.37f;
  part.weightB = 0.63f;
  part.positionScale = 0.0125f;
  part.groups = c.groups;
  part.weights = weights;
  part.rigidBone = 3;

  std::vector<core::Vec4> gotPositions, wantPositions;
  std::vector<std::array<std::int32_t, 4>> gotColours, wantColours;
  std::vector<std::array<float, 2>> gotEnvironment, wantEnvironment;
  ui::skinPositions(part, matrices, gotPositions);
  referencePositions(part, matrices, wantPositions);
  ui::skinColours(part, matrices, lightRows, gotColours);
  referenceColours(part, matrices, lightRows, wantColours);
  ui::skinEnvironment(part, matrices, 32.0f, 24.0f, gotEnvironment);
  referenceEnvironment(part, matrices, 32.0f, 24.0f, wantEnvironment);

  bool equal = gotPositions.size() == c.count && gotColours.size() == c.count && gotEnvironment.size() == c.count;
  std::size_t firstBad = c.count;
  for (std::size_t v = 0; equal && v < c.count; ++v) {
    const core::Vec4 &a = gotPositions[v], &b = wantPositions[v];
    const bool same = bitsOf(a.x) == bitsOf(b.x) && bitsOf(a.y) == bitsOf(b.y) && bitsOf(a.z) == bitsOf(b.z) && bitsOf(a.w) == bitsOf(b.w) && gotColours[v] == wantColours[v] &&
                      bitsOf(gotEnvironment[v][0]) == bitsOf(wantEnvironment[v][0]) && bitsOf(gotEnvironment[v][1]) == bitsOf(wantEnvironment[v][1]);
    if (!same) {
      equal = false;
      firstBad = v;
    }
  }
  if (!equal) std::fprintf(stderr, "ui_character_skin_bits: case '%s' differs (first vertex %zu)\n", c.name, firstBad);
  CHECK(equal);
  for (std::size_t v = 0; v < c.count; ++v) {
    mix(bitsOf(gotPositions[v].x));
    mix(bitsOf(gotPositions[v].y));
    mix(bitsOf(gotPositions[v].z));
    mix(bitsOf(gotPositions[v].w));
    for (const std::int32_t i : gotColours[v]) mix(static_cast<std::uint32_t>(i));
    mix(bitsOf(gotEnvironment[v][0]));
    mix(bitsOf(gotEnvironment[v][1]));
  }
}

constexpr std::uint16_t kNone = 0xFFFF;

void theLanesAreTheOneVertexProgram() {
  Random rng;
  std::vector<core::Mat4> matrices;
  for (int i = 0; i < 8; ++i) matrices.push_back(randomMatrix(rng));
  const core::Mat4 lightRows = randomMatrix(rng);

  const std::vector<ui::SkinGroup> runs = {{{1, 2, 3, 4}, 1}, {{2, 2, 5, 2}, 127}, {{0, kNone, 3, kNone}, 128}, {{6, 7, kNone, kNone}, 129}, {{kNone, kNone, kNone, kNone}, 300}};   // a bone twice; 0xFFFF beside a real bone 0
  std::size_t sum = 0;
  for (const ui::SkinGroup& g : runs) sum += g.vertexCount;
  for (const bool morph : {false, true}) {
    const char* tag = morph ? "morph" : "plain";
    for (const std::size_t n : {std::size_t{0}, std::size_t{1}, std::size_t{127}, std::size_t{128}, std::size_t{129}, std::size_t{300}}) runCase({tag, n, {}, 0, morph}, rng, matrices, lightRows);   // rigid parts
    runCase({tag, sum, runs, sum, morph}, rng, matrices, lightRows);                       // skinned, every vertex weighed
    runCase({tag, sum, runs, sum - 50, morph}, rng, matrices, lightRows);                  // the weights end before the vertices do
    runCase({tag, sum + 37, runs, sum + 37, morph}, rng, matrices, lightRows);             // vertices no group covers (their weights, if given, are not read)
    runCase({tag, sum - 20, runs, sum - 20, morph}, rng, matrices, lightRows);             // the groups cover more than the part holds
    runCase({tag, 0, runs, 0, morph}, rng, matrices, lightRows);                           // an empty skinned part
    runCase({tag, sum, runs, sum, morph, true}, rng, matrices, lightRows);                 // zeros: a zero weight times a negative product is -0
    runCase({tag, 300, {{{3, 3, 3, 3}, 300}}, 300, morph, true}, rng, matrices, lightRows);
  }
  if (g_hash != kGolden) std::fprintf(stderr, "ui_character_skin_bits: the hash of the outputs is %016llx\n", static_cast<unsigned long long>(g_hash));
  CHECK(g_hash == kGolden);
}

// The lane kernels of core against core::transform, scale and add on random data (a lane of the matrix at a time).
void theKernelsAreCoresOperations() {
  Random rng;
  constexpr std::size_t n = 301;
  std::vector<float> x(n), y(n), z(n), w0(n), w1(n), w2(n), w3(n), out(n), out2(n);
  for (std::size_t i = 0; i < n; ++i) {
    x[i] = rng.real(5.0f);
    y[i] = rng.real(5.0f);
    z[i] = rng.real(5.0f);
    w0[i] = rng.real(255.0f);
    w1[i] = rng.real(255.0f);
    w2[i] = rng.real(255.0f);
    w3[i] = rng.real(255.0f);
  }
  const core::Mat4 m = randomMatrix(rng);
  const float w = rng.real(2.0f);
  core::transformLane(out.data(), x.data(), y.data(), z.data(), m.row[0].y, m.row[1].y, m.row[2].y, m.row[3].y, w, n);
  bool same = true;
  for (std::size_t i = 0; i < n; ++i) same = same && bitsOf(out[i]) == bitsOf(core::transform(m, {x[i], y[i], z[i], w}).y);
  CHECK(same);
  core::blendLane(out2.data(), x.data(), y.data(), z.data(), out.data(), w0.data(), w1.data(), w2.data(), w3.data(), n);
  same = true;
  for (std::size_t i = 0; i < n; ++i) {
    const core::Vec4 sum = core::add(core::add(core::add(core::scale({x[i], 0, 0, 0}, w0[i]), core::scale({y[i], 0, 0, 0}, w1[i])), core::scale({z[i], 0, 0, 0}, w2[i])), core::scale({out[i], 0, 0, 0}, w3[i]));
    same = same && bitsOf(out2[i]) == bitsOf(sum.x);
  }
  CHECK(same);
  std::vector<float> scaled = x;
  core::scaleLane(scaled.data(), 0.25f, n);
  same = true;
  for (std::size_t i = 0; i < n; ++i) same = same && bitsOf(scaled[i]) == bitsOf(core::scale({x[i], 0, 0, 0}, 0.25f).x);
  CHECK(same);
}

}  // namespace

int main() {
  theKernelsAreCoresOperations();
  theLanesAreTheOneVertexProgram();
  if (g_failures == 0) std::printf("ui_character_skin_bits: all checks passed\n");
  return g_failures == 0 ? 0 : 1;
}
