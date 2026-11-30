#pragma once
// The cinematic character's skinning, as the game's vector unit programs compute it (the twelve microprograms at 0x2E1B10: rigid, four-bone skin, morph and morph with skin, each for a vertex's position, its lit colour and its
// environment texture coordinates; docs/formats/CINEMATIC.md 7.4) written as plain float functions over plain data. Nothing here knows the machine: the program's rows and columns are `core::Mat4` rows, its integer-to-float
// conversions are `value * 2^-k`, and each product and sum is one float operation in the program's order.
//
// A part is drawn from the vertices the caller gives it (the rest pose, or the key frames of a vertex animation: A and B with the weights the clocks of `character_rig.h` make), the bone matrices of the frame and the part's
// weights. Skinned vertices carry four bone indices and four byte weights that sum to 252 to 255, not to 255: the position program's weights are the bytes as floats and the sum divides out in `normalizeByW`, the normal
// programs' weights are the bytes times 1/255.
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "core/vec4.h"
#include "ui/cinematic/character_rig.h"

namespace kamata::ui {

struct SkinGroup {
  std::array<std::uint16_t, 4> bones{};   // 0xFFFF: none (the game uses bone 0 with a weight of 0)
  std::uint32_t vertexCount = 0;
};

// A run of vertices that share their four bones: a skin group (a missing bone, 0xFFFF, is bone 0, with the weight the file gives it), all of a rigid part (one bone, no weights), or the vertices no group covers (bone 0, a
// weight of 0). `weighted`: the weights are the file's (a group); a run past the end of the file's weights has weight 0. The rule is this one function's: the skinning functions walk a part by it, and whatever else
// needs to know a part's runs (the GPU's data, `host::buildCharacterSkinData`) takes them from it.
struct SkinRun {
  std::size_t begin = 0, count = 0;
  std::array<std::uint16_t, 4> bone{};
  bool skinned = false, weighted = false;
};

template <class Visit>
void forEachSkinRun(std::span<const SkinGroup> groups, std::size_t count, std::uint16_t rigidBone, Visit visit) {
  if (groups.empty()) {
    visit(SkinRun{0, count, {rigidBone, 0, 0, 0}, false, false});
    return;
  }
  std::size_t at = 0;
  for (const SkinGroup& g : groups) {
    SkinRun run{at, std::min<std::size_t>(g.vertexCount, count - at), {}, true, true};
    for (std::size_t k = 0; k < 4; ++k) run.bone[k] = g.bones[k] == 0xFFFF ? std::uint16_t{0} : g.bones[k];
    visit(run);
    at += run.count;
  }
  if (at < count) visit(SkinRun{at, count - at, {0, 0, 0, 0}, true, false});
}

// What a part is made of this tick. `positions` (the file's integers) and `normals` (unit vectors: the file's integers over 4,096) are the vertices (frame A for a morphing part); `morphPositions` and `morphNormals` (frame B) are
// empty when the part does not morph. A skinned part has `groups`
// and `weights` (four bytes a vertex, in the groups' order); a rigid one is attached to `rigidBone`.
struct PartVertices {
  std::span<const std::array<std::int16_t, 3>> positions, morphPositions;
  std::span<const std::array<float, 3>> normals, morphNormals;
  float weightA = 1.0f, weightB = 0.0f;   // the morph's weights of frames A and B
  float positionScale = 0.0f;
  std::span<const SkinGroup> groups;
  std::span<const std::array<std::uint8_t, 4>> weights;
  std::uint16_t rigidBone = 0;
};

// Each of the three writes its result into `out` (resized to the part's vertex count, so a buffer the caller keeps between ticks stops allocating once it has held the largest part) and builds no table of its own beyond
// 128 vertices of lanes on the stack. The work is done a run of vertices at a time (a skin group: its four bones are the same for all of them) over structure-of-arrays lanes in plain loops, which MSVC and clang-cl
// turn into vector instructions with no intrinsic (the kernels are `core/vec4_lanes.h`): each lane does the one-vertex program's float operations in the same order (the matrix applied as
// `((r0 * x + r1 * y) + r2 * z) + r3 * w`, the four bones summed `((s0 + s1) + s2) + s3`, the selects of the clamps), and no operation is fused (the build turns contraction off: `/fp:precise`, `-ffp-contract=off`; a
// build for AVX2 is allowed, correctness rests on that rule), so the results are bit for bit the scalar program's. `tests/ui_character_skin_bits_test.cpp` keeps the one-vertex program as the reference and compares
// every output bit, and runs again with this file built for AVX2, where a contraction would fail it. A bone a group names twice is turned once.
//
// The position program: for each vertex the blended `(x, y, z, w)` of the vertex (times `positionScale`, with w one) through its bones' position matrices, each product weighted by the byte weight as a float. With world
// matrices `normalizeByW` of the result is the world position; with the game's clip matrices it is the screen position the game truncates to 12.4 fixed point (`screenPosition`).
void skinPositions(const PartVertices& part, std::span<const core::Mat4> positionMatrices, std::vector<core::Vec4>& out);
core::Vec4 normalizeByW(const core::Vec4& v);
// `trunc(xyz / w * 16)` and 16 for w, as the program stores them.
std::array<std::int32_t, 4> screenPosition(const core::Vec4& blended);

// The colour program: the normal turned by the bones' light matrices (weights times 1/255 for a skinned part), `max(n, 0)^2` in each axis, then the light's four rows (`lightRows`, the game's 0x1E24700) summed with the
// squares and 1, scaled by `(255, 255, 255, 2048)`, held to 0 and 255 (the alpha: at least 255) and truncated.
void skinColours(const PartVertices& part, std::span<const core::Mat4> lightMatrices, const core::Mat4& lightRows, std::vector<std::array<std::int32_t, 4>>& out);

// The environment program: the normal turned by the environment matrices, plus one, times half the texture's size, as floats in texels; the game truncates `16 *` them to the fixed point it sends (`environmentFixed`).
void skinEnvironment(const PartVertices& part, std::span<const core::Mat4> environmentMatrices, float halfWidth, float halfHeight, std::vector<std::array<float, 2>>& out);
std::array<std::int32_t, 2> environmentFixed(const std::array<float, 2>& uv);

}  // namespace kamata::ui
