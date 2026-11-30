#include "ui/cinematic/character_skin.h"

#include <algorithm>
#include <bit>
#include <cstring>

#include "core/vec4_lanes.h"

namespace kamata::ui {
namespace {

constexpr float kInverse255 = std::bit_cast<float>(0x3B808081u);     // the game's word at 0x332F9C
constexpr std::size_t kChunk = 128;   // vertices a step holds in lanes: the lanes (about 18 KB) stay in the first-level cache

using Run = SkinRun;   // (the header's one rule for a part's runs)

template <class Visit>
void forEachRun(const PartVertices& part, Visit visit) { forEachSkinRun(part.groups, part.positions.size(), part.rigidBone, visit); }

bool morphs(const PartVertices& part) { return !part.morphPositions.empty(); }

// What a turn produces: the x, y and z lanes (a normal's w is never read), or the w lane too (a position's, which `normalizeByW` divides by).
enum class Channels { Xyz, Xyzw };
// What the weights are: the bytes as floats (the position program's, whose sum divides out in `normalizeByW`), or the bytes times 1/255 (the normal programs').
enum class WeightUnit { Bytes, BytesOver255 };

// `(in + 1) * by`
void environmentLane(float* __restrict out, const float* __restrict in, float by, std::size_t n) {
  for (std::size_t i = 0; i < n; ++i) out[i] = (in[i] + 1.0f) * by;
}

// `max(n, 0)`, squared, for the three axes (the select keeps `x > 0 ? x : 0`: a NaN and a negative zero give zero).
void squaredPositiveLanes(float* __restrict sx, float* __restrict sy, float* __restrict sz, const float* __restrict nx, const float* __restrict ny, const float* __restrict nz, std::size_t n) {
  for (std::size_t i = 0; i < n; ++i) {
    const float x = nx[i] > 0.0f ? nx[i] : 0.0f, y = ny[i] > 0.0f ? ny[i] : 0.0f, z = nz[i] > 0.0f ? nz[i] : 0.0f;
    sx[i] = x * x;
    sy[i] = y * y;
    sz[i] = z * z;
  }
}

// The lit colour's lanes (`r`, `g`, `b`, `a`: the light's rows applied) times `(255, 255, 255, 2048)`, the three channels held to 0 and 255 and the alpha to at least 255, in place.
void colourLanes(float* __restrict r, float* __restrict g, float* __restrict b, float* __restrict a, std::size_t n) {
  for (std::size_t i = 0; i < n; ++i) {
    float cr = r[i] * 255.0f, cg = g[i] * 255.0f, cb = b[i] * 255.0f;
    const float ca = a[i] * 2048.0f;
    cr = cr > 0.0f ? cr : 0.0f;
    cg = cg > 0.0f ? cg : 0.0f;
    cb = cb > 0.0f ? cb : 0.0f;
    r[i] = cr < 255.0f ? cr : 255.0f;
    g[i] = cg < 255.0f ? cg : 255.0f;
    b[i] = cb < 255.0f ? cb : 255.0f;
    a[i] = ca > 255.0f ? ca : 255.0f;
  }
}

// A chunk of vertices as lanes. The gathers from the parts' own arrays and the stores into the callers' are scalar loops; the conversions to integers are too (a saturating conversion is not a vector instruction); the
// steps between are the `core` lane kernels, which do every vertex's float operations in the one-vertex program's order.
struct Lanes {
  float px[kChunk], py[kChunk], pz[kChunk];                           // the vertex (w one) or the normal (w zero) being turned
  float weight[4][kChunk];                                            // the four bones' weights
  float rx[4][kChunk], ry[4][kChunk], rz[4][kChunk], rw[4][kChunk];   // each bone's result
  float ox[kChunk], oy[kChunk], oz[kChunk], ow[kChunk];               // the blend
  float squared[3][kChunk];                                           // a normal's positive part, squared
  float result[4][kChunk];                                            // what a program ends with (the lit colour's channels, the environment coordinates)

  // `A * weightA + B * weightB` on the file's integers as floats, each product and the sum rounded; the position then times the scale.
  void loadPositions(const PartVertices& part, bool morph, std::size_t begin, std::size_t n) {
    const float wa = part.weightA, wb = part.weightB, scale = part.positionScale;
    if (morph) {
      for (std::size_t i = 0; i < n; ++i) {
        const auto& a = part.positions[begin + i];
        const auto& b = part.morphPositions[begin + i];
        px[i] = (static_cast<float>(a[0]) * wa + static_cast<float>(b[0]) * wb) * scale;
        py[i] = (static_cast<float>(a[1]) * wa + static_cast<float>(b[1]) * wb) * scale;
        pz[i] = (static_cast<float>(a[2]) * wa + static_cast<float>(b[2]) * wb) * scale;
      }
    } else {
      for (std::size_t i = 0; i < n; ++i) {
        const auto& a = part.positions[begin + i];
        px[i] = static_cast<float>(a[0]) * scale;
        py[i] = static_cast<float>(a[1]) * scale;
        pz[i] = static_cast<float>(a[2]) * scale;
      }
    }
  }

  void loadNormals(const PartVertices& part, bool morph, std::size_t begin, std::size_t n) {
    const float wa = part.weightA, wb = part.weightB;
    if (morph) {
      for (std::size_t i = 0; i < n; ++i) {
        const auto& a = part.normals[begin + i];
        const auto& b = part.morphNormals[begin + i];
        px[i] = a[0] * wa + b[0] * wb;
        py[i] = a[1] * wa + b[1] * wb;
        pz[i] = a[2] * wa + b[2] * wb;
      }
    } else {
      for (std::size_t i = 0; i < n; ++i) {
        const auto& a = part.normals[begin + i];
        px[i] = a[0];
        py[i] = a[1];
        pz[i] = a[2];
      }
    }
  }

  void loadWeights(const PartVertices& part, const Run& run, std::size_t begin, std::size_t n, WeightUnit unit) {
    const std::size_t have = run.weighted && part.weights.size() > begin ? std::min(n, part.weights.size() - begin) : 0;
    for (std::size_t i = 0; i < have; ++i) {
      const auto& w = part.weights[begin + i];
      for (std::size_t k = 0; k < 4; ++k) weight[k][i] = static_cast<float>(w[k]);
    }
    for (std::size_t k = 0; k < 4; ++k) {
      for (std::size_t i = have; i < n; ++i) weight[k][i] = 0.0f;
    }
    if (unit == WeightUnit::BytesOver255) {
      for (std::size_t k = 0; k < 4; ++k) core::scaleLane(weight[k], kInverse255, n);
    }
  }

  // `core::transform(m, {px, py, pz, w})` for each vertex into bone slot `k`.
  void turn(const core::Mat4& m, std::size_t k, float w, Channels channels, std::size_t n) {
    core::transformLane(rx[k], px, py, pz, m.row[0].x, m.row[1].x, m.row[2].x, m.row[3].x, w, n);
    core::transformLane(ry[k], px, py, pz, m.row[0].y, m.row[1].y, m.row[2].y, m.row[3].y, w, n);
    core::transformLane(rz[k], px, py, pz, m.row[0].z, m.row[1].z, m.row[2].z, m.row[3].z, w, n);
    if (channels == Channels::Xyzw) core::transformLane(rw[k], px, py, pz, m.row[0].w, m.row[1].w, m.row[2].w, m.row[3].w, w, n);
  }

  // The four bones' results (`matrices[bone]`); a bone the run names twice is turned once (the same matrix on the same vertex: the same bits).
  void turnBones(std::span<const core::Mat4> matrices, const std::array<std::uint16_t, 4>& bone, float w, Channels channels, std::size_t n) {
    for (std::size_t k = 0; k < 4; ++k) {
      std::size_t same = k;
      for (std::size_t j = 0; j < k; ++j) {
        if (bone[j] == bone[k]) {
          same = j;
          break;
        }
      }
      if (same == k) {
        turn(matrices[bone[k]], k, w, channels, n);
      } else {
        std::memcpy(rx[k], rx[same], n * sizeof(float));
        std::memcpy(ry[k], ry[same], n * sizeof(float));
        std::memcpy(rz[k], rz[same], n * sizeof(float));
        if (channels == Channels::Xyzw) std::memcpy(rw[k], rw[same], n * sizeof(float));
      }
    }
  }

  // The four bones' results summed in the program's order, each times its weight.
  void blend(Channels channels, std::size_t n) {
    core::blendLane(ox, rx[0], rx[1], rx[2], rx[3], weight[0], weight[1], weight[2], weight[3], n);
    core::blendLane(oy, ry[0], ry[1], ry[2], ry[3], weight[0], weight[1], weight[2], weight[3], n);
    core::blendLane(oz, rz[0], rz[1], rz[2], rz[3], weight[0], weight[1], weight[2], weight[3], n);
    if (channels == Channels::Xyzw) core::blendLane(ow, rw[0], rw[1], rw[2], rw[3], weight[0], weight[1], weight[2], weight[3], n);
  }

  // The lit colour of the normals in `ox`, `oy`, `oz` into `result[0..3]` as floats (`skinColours`): `max(n, 0)^2` in each axis, through the light's four rows (`core::transform` of `{x^2, y^2, z^2, 1}`), times
  // `(255, 255, 255, 2048)`, held to 0 and 255 (the alpha: at least 255). The caller truncates.
  void lit(const core::Mat4& lightRows, std::size_t n) {
    squaredPositiveLanes(squared[0], squared[1], squared[2], ox, oy, oz, n);
    const core::Vec4 l0 = lightRows.row[0], l1 = lightRows.row[1], l2 = lightRows.row[2], l3 = lightRows.row[3];
    core::transformLane(result[0], squared[0], squared[1], squared[2], l0.x, l1.x, l2.x, l3.x, 1.0f, n);
    core::transformLane(result[1], squared[0], squared[1], squared[2], l0.y, l1.y, l2.y, l3.y, 1.0f, n);
    core::transformLane(result[2], squared[0], squared[1], squared[2], l0.z, l1.z, l2.z, l3.z, 1.0f, n);
    core::transformLane(result[3], squared[0], squared[1], squared[2], l0.w, l1.w, l2.w, l3.w, 1.0f, n);
    colourLanes(result[0], result[1], result[2], result[3], n);
  }
};

// Calls `visit(lanes, run, begin, n)` for each chunk of each run.
template <class Visit>
void forEachChunk(const PartVertices& part, Visit visit) {
  Lanes lanes;
  forEachRun(part, [&](const Run& run) {
    for (std::size_t begin = run.begin; begin < run.begin + run.count; begin += kChunk) visit(lanes, run, begin, std::min(kChunk, run.begin + run.count - begin));
  });
}

// The vertex's normals through the bones' matrices into `lanes.ox, oy, oz`: one bone for a rigid run, the byte weights over 255 for a skinned one.
void turnedNormals(Lanes& lanes, const PartVertices& part, bool morph, const Run& run, std::span<const core::Mat4> matrices, std::size_t begin, std::size_t n) {
  lanes.loadNormals(part, morph, begin, n);
  if (!run.skinned) {
    lanes.turn(matrices[run.bone[0]], 0, 0.0f, Channels::Xyz, n);
    std::memcpy(lanes.ox, lanes.rx[0], n * sizeof(float));
    std::memcpy(lanes.oy, lanes.ry[0], n * sizeof(float));
    std::memcpy(lanes.oz, lanes.rz[0], n * sizeof(float));
    return;
  }
  lanes.loadWeights(part, run, begin, n, WeightUnit::BytesOver255);
  lanes.turnBones(matrices, run.bone, 0.0f, Channels::Xyz, n);
  lanes.blend(Channels::Xyz, n);
}

}  // namespace

void skinPositions(const PartVertices& part, std::span<const core::Mat4> positionMatrices, std::vector<core::Vec4>& out) {
  out.resize(part.positions.size());
  const bool morph = morphs(part);
  forEachChunk(part, [&](Lanes& lanes, const Run& run, std::size_t begin, std::size_t n) {
    lanes.loadPositions(part, morph, begin, n);
    if (!run.skinned) {
      lanes.turn(positionMatrices[run.bone[0]], 0, 1.0f, Channels::Xyzw, n);
      for (std::size_t i = 0; i < n; ++i) out[begin + i] = {lanes.rx[0][i], lanes.ry[0][i], lanes.rz[0][i], lanes.rw[0][i]};
      return;
    }
    lanes.loadWeights(part, run, begin, n, WeightUnit::Bytes);
    lanes.turnBones(positionMatrices, run.bone, 1.0f, Channels::Xyzw, n);
    lanes.blend(Channels::Xyzw, n);
    for (std::size_t i = 0; i < n; ++i) out[begin + i] = {lanes.ox[i], lanes.oy[i], lanes.oz[i], lanes.ow[i]};
  });
}

core::Vec4 normalizeByW(const core::Vec4& v) { return core::scale(v, 1.0f / v.w); }

std::array<std::int32_t, 4> screenPosition(const core::Vec4& blended) { return core::toIntegers(core::scale(normalizeByW(blended), 16.0f)); }

void skinColours(const PartVertices& part, std::span<const core::Mat4> lightMatrices, const core::Mat4& lightRows, std::vector<std::array<std::int32_t, 4>>& out) {
  out.resize(part.positions.size());
  const bool morph = morphs(part);
  forEachChunk(part, [&](Lanes& lanes, const Run& run, std::size_t begin, std::size_t n) {
    turnedNormals(lanes, part, morph, run, lightMatrices, begin, n);
    lanes.lit(lightRows, n);
    for (std::size_t i = 0; i < n; ++i) out[begin + i] = core::toIntegers({lanes.result[0][i], lanes.result[1][i], lanes.result[2][i], lanes.result[3][i]});
  });
}

void skinEnvironment(const PartVertices& part, std::span<const core::Mat4> environmentMatrices, float halfWidth, float halfHeight, std::vector<std::array<float, 2>>& out) {
  out.resize(part.positions.size());
  const bool morph = morphs(part);
  forEachChunk(part, [&](Lanes& lanes, const Run& run, std::size_t begin, std::size_t n) {
    turnedNormals(lanes, part, morph, run, environmentMatrices, begin, n);
    environmentLane(lanes.result[0], lanes.ox, halfWidth, n);
    environmentLane(lanes.result[1], lanes.oy, halfHeight, n);
    for (std::size_t i = 0; i < n; ++i) out[begin + i] = {lanes.result[0][i], lanes.result[1][i]};
  });
}

std::array<std::int32_t, 2> environmentFixed(const std::array<float, 2>& uv) {
  const auto ints = core::toIntegers({uv[0] * 16.0f, uv[1] * 16.0f, 0.0f, 0.0f});
  return {ints[0], ints[1]};
}

}  // namespace kamata::ui
