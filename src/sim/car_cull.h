#pragma once
// Which cars the picture draws and with what level of detail (docs/behaviour/draw-select.md 6): the port of 0x226EB0, which the car pass (0x201540) runs for each car it is given
// in a race. The car's bounding box is projected through the world-to-screen matrix; a car wholly behind the eye or wholly off one side of the chip's window is not drawn; a car
// farther than the row's cull distance is not drawn; the others are drawn at the level their depth says. The window and the thresholds are the stock game's (K3 plan decisions 1);
// the depth (1.0 for a car not drawn) is what the trail bank (0x229290) is given: `sim::stepLightTrails`, docs/behaviour/render-trails.md.
#include <algorithm>
#include <array>
#include <cfloat>
#include <cmath>
#include <cstdint>
#include <optional>

#include "core/rotation.h"
#include "core/vec4.h"
#include "sim/car_cull_data.h"

namespace kamata::sim {

inline constexpr std::int32_t kFarthestLevel = 4;   // the level of a car that no row threshold is above

// The chip's window in 16.4 fixed point (the 4:3 picture of the stock game): x from 0x6C00 to 0x9400, y from 0x7900 to 0x8700.
inline constexpr std::int32_t kWindowLeft = 0x6C00, kWindowRight = 0x9400, kWindowTop = 0x7900, kWindowBottom = 0x8700;

inline constexpr float kFixedPointScale = 16.0f;   // 0x2CACA0's `vftoi4`: the projected lanes are 16.4 fixed point
inline constexpr float kPositionScale = 16.0f;     // the car's position and the model are in 1/16 of a world unit: 0x226EB0 scales the body matrix by it

struct CarCull {
  bool drawn = false;
  std::int32_t level = kFarthestLevel;   // meaningful when drawn
  float depth = 0;                       // the car's depth over the focal length (what the trail bank is given); 1.0 when the car was not drawn
  bool tooFar = false;                   // not drawn although in the window: past the row's cull distance
  // Ours (D77; not the game's, which keeps none of it): the window's left or right side alone hid the car. Some corner is in front of the eye, the top and bottom sides do not hide it, and it is within the row's
  // cull distance, so a picture wider than the game's 4:3 may still show it. `frontLeft` and `frontRight` are the least and greatest x of the corners in front of the eye (16.4 fixed point, the window's units) and
  // `sideLevel` the level the car would be drawn at. Meaningful only when `sideHidden`; the fields above are the game's whatever these say.
  bool sideHidden = false;
  std::int32_t frontLeft = 0, frontRight = 0;
  std::int32_t sideLevel = kFarthestLevel;
};

// The eight corners of the box, as 0x226EB0 lays them out.
inline std::array<core::Vec4, 8> boxCorners(const CarBounds& b) {
  std::array<core::Vec4, 8> corners{};
  const int xSelect[8] = {0, 1, 1, 0, 0, 1, 1, 0};
  const int zSelect[8] = {0, 0, 1, 1, 0, 0, 1, 1};
  for (int i = 0; i < 8; ++i) corners[static_cast<std::size_t>(i)] = {b.x[xSelect[i]], b.y[i < 4 ? 0 : 1], b.z[zSelect[i]], 1.0f};
  return corners;
}

// 0x2CACA0 with its fourth argument 0 for one point: the point through the matrix, its xyz divided by w (the vector unit's divide, a zero w giving the largest finite
// float: docs/behaviour/arithmetic.md 6.4), and all four lanes times `kFixedPointScale`, cut to integers.
inline std::array<std::int32_t, 4> projectedCorner(const core::Mat4& m, const core::Vec4& corner) {
  const core::Vec4 v = core::transform(m, corner);
  const float inverse = v.w != 0.0f ? 1.0f / v.w : (std::signbit(v.w) ? -FLT_MAX : FLT_MAX);
  return core::toIntegers(core::scale({v.x * inverse, v.y * inverse, v.z * inverse, v.w}, kFixedPointScale));
}

// Whether every corner is behind the eye or outside the chip's window on one side (0x226EB0: each side's test counts a corner behind the eye as outside it).
inline bool boxIsHidden(const std::array<std::array<std::int32_t, 4>, 8>& corners) {
  const auto allBehindOr = [&](auto outside) {
    for (const auto& c : corners)
      if (!(c[2] < 0 || outside(c))) return false;
    return true;
  };
  bool allBehind = true;
  for (const auto& c : corners) allBehind = allBehind && c[2] < 0;
  return allBehind || allBehindOr([](const auto& c) { return c[0] < kWindowLeft; }) || allBehindOr([](const auto& c) { return c[0] > kWindowRight; }) ||
         allBehindOr([](const auto& c) { return c[1] < kWindowTop; }) || allBehindOr([](const auto& c) { return c[1] > kWindowBottom; });
}

// Ours (D77): an x of the window's units (16.4 fixed point) in half-widths of the 4:3 window from its centre: -1 at `kWindowLeft`, 1 at `kWindowRight` (both exactly).
inline float windowHalfWidths(std::int32_t x) {
  constexpr double kCentre = 0.5 * (kWindowLeft + kWindowRight), kHalfWidth = 0.5 * (kWindowRight - kWindowLeft);
  return static_cast<float>((static_cast<double>(x) - kCentre) / kHalfWidth);
}

// The x span of the corners in front of the eye (16.4 fixed point).
struct FrontSpan {
  std::int32_t left = 0, right = 0;
};

// Ours (D77): for a box `boxIsHidden` hides, whether only the window's left or right side hides it (some corner is in front of the eye and neither the top nor the bottom side hides it), and then the span of its corners
// in front of the eye. A side hides the box when every corner is behind the eye or past it, so with some corner in front the left side hides it exactly when `right < kWindowLeft`, and the right side when
// `left > kWindowRight`: a wider window tests the same span against its own sides.
inline std::optional<FrontSpan> sideOnlyHidden(const std::array<std::array<std::int32_t, 4>, 8>& corners) {
  std::optional<FrontSpan> span;
  bool aboveAll = true, belowAll = true;
  for (const auto& c : corners) {
    if (c[2] < 0) continue;
    aboveAll = aboveAll && c[1] < kWindowTop;
    belowAll = belowAll && c[1] > kWindowBottom;
    if (!span) span = FrontSpan{c[0], c[0]};
    span->left = std::min(span->left, c[0]);
    span->right = std::max(span->right, c[0]);
  }
  if (!span || aboveAll || belowAll) return std::nullopt;
  return span;
}

// The level of detail at `depth` (0x226EB0's search of the row's thresholds): the first nonzero threshold above the depth, else the farthest.
inline std::int32_t levelAtDepth(const LodRow& row, float depth) {
  for (std::int32_t i = 0; i < 4; ++i) {
    if (row.level[static_cast<std::size_t>(i)] == 0.0f) continue;
    if (depth < row.level[static_cast<std::size_t>(i)]) return i;
  }
  return kFarthestLevel;
}

// 0x226EB0 for one car: `position` is the car's first vector, `bodyMatrix` the matrix the car pass puts in the draw record (+0x10), `bounds` the car's box, `worldToScreen` the
// matrix 0x1DE0D20, `worldToView` the camera's 0x1DE0CE0 and `focal` 0x1DE0CB0; `row` is the LOD row of the view's profile.
inline CarCull carCull(const core::Vec4& position, const core::Mat4& bodyMatrix, const CarBounds& bounds, const core::Mat4& worldToScreen, const core::Mat4& worldToView, float focal,
                       const LodRow& row) {
  CarCull out;
  out.depth = 1.0f;
  const core::Mat4 scaled = core::rotateRows(bodyMatrix, {{{kPositionScale, 0.0f, 0.0f, 0.0f}, {0.0f, kPositionScale, 0.0f, 0.0f}, {0.0f, 0.0f, kPositionScale, 0.0f}, {0.0f, 0.0f, 0.0f, 1.0f}}});
  const core::Mat4 toScreen = core::rotateRows(worldToScreen, scaled);
  const std::array<core::Vec4, 8> corners = boxCorners(bounds);
  std::array<std::array<std::int32_t, 4>, 8> projected{};
  for (std::size_t i = 0; i < corners.size(); ++i) projected[i] = projectedCorner(toScreen, corners[i]);
  const float depth = core::transform(worldToView, {position.x, position.y, position.z, 1.0f}).z / focal;
  if (boxIsHidden(projected)) {
    // Ours (D77): a car the window's left or right side alone hid, within the cull distance, keeps its corners' span and its level for a picture wider than the game's. The game's result is unchanged.
    if (const std::optional<FrontSpan> span = sideOnlyHidden(projected); span && !(row.cullDistance < depth)) {
      out.sideHidden = true;
      out.frontLeft = span->left;
      out.frontRight = span->right;
      out.sideLevel = levelAtDepth(row, depth);
    }
    return out;
  }
  if (row.cullDistance < depth) {
    out.tooFar = true;
    return out;
  }
  out.depth = depth;
  out.drawn = true;
  out.level = levelAtDepth(row, depth);
  return out;
}

}  // namespace kamata::sim
