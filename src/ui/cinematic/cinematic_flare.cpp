#include "ui/cinematic/cinematic_flare.h"

#include <cmath>

#include "core/convert.h"
#include "ui/cinematic/cinematic_projection.h"

namespace kamata::ui {
namespace {

constexpr float kNearPlane = 0.1f;               // the clip matrix's near plane (the matrix of `0x1DF06F0`: its depth terms give 0.1)
constexpr float kDepthLow = 1.0f, kDepthHigh = 16777215.0f;
constexpr float kScreenCentre = 2048.0f;
constexpr float kLineAspect = 4.0f;              // the distance from the centre counts a line of the field as two columns, twice
constexpr double kFarDistance = 200.0, kFalloff = 130.0, kLevelScale = 28.0;
constexpr std::int32_t kStrengthLimit = 0x1C;
constexpr double kDimLevel = 370.0, kDimSpan = 200.0, kDimScale = 96.0, kDimFloor = 16.0;
constexpr float kFinalStrength = 70.0f;
constexpr int kPictures = 13;
constexpr int kWindowLeft = 1728 * 16, kWindowTop = 1936 * 16;

// The positions along the line from the light to the centre (the fraction of the way from the light to the centre, passing it), and the sizes: immediates of `0x23C078`.
constexpr float kAlong[kPictures] = {-0.9f, -0.6f, -0.35f, -0.1f, 0.13f, 0.31f, 0.67f, 0.945f, 1.1f, 1.5f, 1.8f, 2.0f, 2.3f};
constexpr float kSize[kPictures] = {4.0f, 12.0f, 11.6f, 8.4f, 12.0f, 8.4f, 9.7f, 28.0f, 13.0f, 24.0f, 15.7f, 8.8f, 11.0f};

std::int16_t halfword(std::int32_t v) { return static_cast<std::int16_t>(v); }

// `0x23C728`'s arguments as a picture of the frame: the centre in the chip's window words, the half sizes from the size.
view::CinematicFlareSprite sprite(float size, std::int16_t x, std::int16_t y, std::array<std::uint8_t, 3> colour, std::uint16_t picture, std::int16_t strength) {
  view::CinematicFlareSprite s;
  // The game passes the places as 16-bit words, which wrap above 32,767 (the window's centre is 32,768), and the chip takes the low 16 bits of a vertex: the window's unsigned word is the position.
  s.x = static_cast<float>(static_cast<std::int32_t>(static_cast<std::uint16_t>(x)) - kWindowLeft) / 16.0f;
  s.y = static_cast<float>(static_cast<std::int32_t>(static_cast<std::uint16_t>(y)) - kWindowTop) / 8.0f;
  s.halfWidth = static_cast<float>(core::softFloatToInt32(size));
  s.halfHeight = 2.0f * static_cast<float>(static_cast<std::int32_t>((static_cast<double>(size) * 0.94) * 0.5));
  s.colour = colour;
  s.strength = static_cast<std::uint8_t>(strength);
  s.picture = picture;
  return s;
}

}  // namespace

core::Mat4 flareClipMatrix(float lens, const CinematicConstants& constants) {
  return cinematicProjectionMatrix({lens, constants.projectionXScale, constants.projectionYScale, kNearPlane, constants.farDistance, kDepthLow, kDepthHigh});
}

std::vector<view::CinematicFlareSprite> cinematicFlare(const CinematicFlarePlan& plan, const CinematicConstants& constants, float lens, const core::Mat4& pose) {
  // The light is a direction: the world-to-view rotation (the pose's columns as rows, no translation) then the clip matrix.
  core::Mat4 view = core::identity();
  view.row[0] = {pose.row[0].x, pose.row[1].x, pose.row[2].x, 0.0f};
  view.row[1] = {pose.row[0].y, pose.row[1].y, pose.row[2].y, 0.0f};
  view.row[2] = {pose.row[0].z, pose.row[1].z, pose.row[2].z, 0.0f};
  const core::Vec4 seen = core::transform(view, {plan.light[0], plan.light[1], plan.light[2], 1.0f});
  const core::Vec4 clip = core::transform(flareClipMatrix(lens, constants), seen);
  const float inverse = static_cast<float>(1.0 / static_cast<double>(clip.w));
  const float sx = clip.x * inverse, sy = clip.y * inverse;
  const float dx = kScreenCentre - sx, dy = kScreenCentre - sy;
  const float distanceSquared = static_cast<float>(static_cast<double>(dx * dx) + static_cast<double>((dy * dy) * kLineAspect));
  const float distance = std::sqrt(distanceSquared);
  const std::int16_t level = halfword(static_cast<std::int32_t>(kLevelScale - ((static_cast<double>(distance) - kFarDistance) / kFalloff) * kLevelScale));
  std::vector<view::CinematicFlareSprite> out;
  out.reserve(kPictures + 1);
  for (int i = 0; i < kPictures; ++i) {
    std::int32_t strength = halfword(level + static_cast<std::int32_t>(static_cast<double>(kSize[i]) / 3.0) - 6);
    if (strength < 0) {
      strength = 0;
    } else if (strength > kStrengthLimit) {
      strength = kStrengthLimit;
    }
    const std::int16_t x = halfword(core::softFloatToInt32((sx + dx * kAlong[i]) * 16.0f));
    const std::int16_t y = halfword(core::softFloatToInt32((sy + dy * kAlong[i]) * 16.0f));
    if ((y & 1) != 0) strength = core::softFloatToInt32((static_cast<float>(strength) * 10.0f) / 11.0f);
    const auto& c = plan.colours[static_cast<std::size_t>(i)];
    out.push_back(sprite(kSize[i], x, y, {static_cast<std::uint8_t>(c[0]), static_cast<std::uint8_t>(c[1]), static_cast<std::uint8_t>(c[2])}, plan.pictures[static_cast<std::size_t>(i)], halfword(strength)));
  }
  float size = static_cast<float>((kDimLevel - static_cast<double>(distance)) / kDimSpan * kDimScale + 16.0);
  if (static_cast<double>(size) < kDimFloor) size = static_cast<float>(kDimFloor);
  out.push_back(sprite(size, halfword(core::softFloatToInt32(sx * 16.0f)), halfword(core::softFloatToInt32(sy * 16.0f)), {0xFF, 0xFF, 0xFF}, plan.pictures[kPictures], halfword(static_cast<std::int32_t>(kFinalStrength))));
  return out;
}

}  // namespace kamata::ui
