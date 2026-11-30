#pragma once
// The game's depth of field bands in its own 24-bit depth arithmetic (docs/behaviour/depth-of-field.md 3; 0x2CAA08's depth part, 0x240578 and 0x240700): the projection `Z(z) = c0 + c1 / z`, the held and
// truncated value, and the two bands' steps with the unsigned division, the wrap and the clamps kept. `planDepthOfField` (the frontend's one entry) uses them; they are here, and not in its header, so
// that a test can check each against the numbers of the original's captures.
#include <array>
#include <cstdint>

#include "render/frontend/command_stream.h"

namespace kamata::render::detail {

// The depth buffer the game's depth of field reads is 24 bits: the largest value of its projection, and the nearest.
inline constexpr std::uint32_t kDofZMax = 0xFFFFFF;
inline constexpr std::uint32_t kDofZMin = 1;

// The game's projection's depth part for a near and a far plane: `Z(z) = c0 + c1 / z` (Z(near) = `kDofZMax`, Z(far) = 1).
struct DofProjection {
  float c0 = 0.0f, c1 = 0.0f;
};
DofProjection dofProjection(float nearDistance, float farDistance);

// `Z(z)` truncated to an integer (the vector unit's ftoi0), and every value with a bit above the 24th (a negative one too) held to `kDofZMax`.
std::uint32_t dofDepthOf(const DofProjection& projection, float z);

// The view distance a depth value is the projection of (the inverse of `Z`).
float dofViewDistanceOf(const DofProjection& projection, std::uint32_t z);

// One test of a band: the pixels it covers get `alpha` (the game's byte, 15 to 127) and are those whose depth value is below `z` (far bands) or at least `z` (near bands).
struct DofOp {
  std::uint32_t z = 0;
  std::uint32_t alpha = 0;
};
struct DofOps {
  std::uint32_t count = 0;
  std::array<DofOp, kDofBandsPerSide> op;
};

// 0x240578: the far band from `z0` (the start) to `z1` (the end): the depth steps down by a third of the span (the unsigned difference) from `z0`, one test each of alpha 15, 31, 63 and 127; a step that
// reaches 0 or below is held to 1 and is the last test, of alpha 127.
DofOps farBand(std::uint32_t z0, std::uint32_t z1);
// 0x240700: the near band from `z0` (the start) to `z1` (the end, nearer): the depth steps up by a third of the span, one test each of alpha 15, 31, 63 and 127, and the tests stop at the first step
// that passes the 24 bits (no test at all for a start that does).
DofOps nearBand(std::uint32_t z0, std::uint32_t z1);

}  // namespace kamata::render::detail
