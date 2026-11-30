#include "load/draw_data_load.h"

#include <string>
#include <utility>


namespace kamata::load {
namespace {

constexpr std::uint32_t kFullTurn = 0x332D48, kOctantTurn = 0x332D4C;   // gp - 0x7928, gp - 0x7924
constexpr std::uint32_t kProjectionDepthMax = 0x33268C;   // gp - 0x7FE4 (the y scale beside it, gp - 0x7FE8, is the camera constants')
constexpr std::uint32_t kTrailDepthBias = 0x332F50;       // gp - 0x7720: read once by 0x229290, written by no code
constexpr std::uint32_t kFullTurnBillboard = 0x332D54, kHalfTurn = 0x332D58;   // gp - 0x791C, gp - 0x7918 (the game reads a second turn, 0x332D5C, that equals the first)
constexpr std::uint32_t kBillboardAngleFirst = 0x332D60, kBillboardAngleSecond = 0x332D64;   // gp - 0x7910, gp - 0x790C: the course's angle for a key three does not divide, and for one it divides
constexpr std::uint32_t kGlowPoints = 0x2F5640, kGlowPointStride = 0x10, kGlowPush = 0x2F5760;   // the cars' lamp glow: a row of x, y, z, 1 and a float for each status class (0x228D98)
constexpr std::uint32_t kLodRows = 0x2F5460, kLodRowStride = 0x14;   // the table of the cars' levels of detail, a row for each view profile (0 to 5 are read)

}  // namespace

core::Outcome<sim::DrawData> loadDrawData(const assets::geometry::CourseVisibility& visibility, const assets::ExecutableImage& image) {
  if (visibility.lists.empty() || visibility.lists.size() % sim::kVisibilityOctants != 0)
    return core::Outcome<sim::DrawData>::failure("draw data: the visibility lists are not whole sections of " + std::to_string(sim::kVisibilityOctants) + " octants");
  assets::ImageReader reader(image);
  sim::DrawData data;
  data.nodeShift = visibility.nodeShift;
  data.constants.fullTurn = reader.f32(kFullTurn);
  data.constants.octantTurn = reader.f32(kOctantTurn);
  data.cull.projectionDepthMax = reader.f32(kProjectionDepthMax);
  data.cull.trailDepthBias = reader.f32(kTrailDepthBias);
  for (std::size_t row = 0; row < data.cull.lodRows.size(); ++row) {
    const std::uint32_t at = kLodRows + kLodRowStride * static_cast<std::uint32_t>(row);
    for (std::size_t level = 0; level < 4; ++level) data.cull.lodRows[row].level[level] = reader.f32(at + 4 * static_cast<std::uint32_t>(level));
    data.cull.lodRows[row].cullDistance = reader.f32(at + 0x10);
  }
  for (std::size_t c = 0; c < sim::kLampGlowClasses; ++c) {
    const auto n = static_cast<std::uint32_t>(c);
    for (std::uint32_t lane = 0; lane < 3; ++lane) data.glow.point[c][lane] = reader.f32(kGlowPoints + kGlowPointStride * n + 4 * lane);
    data.glow.push[c] = reader.f32(kGlowPush + 4 * n);
  }
  if (const core::Status status = reader.status(); !status.ok()) return core::Outcome<sim::DrawData>::failure(status.error);
  data.visibility.reserve(visibility.lists.size());
  for (const assets::geometry::VisibilityList& list : visibility.lists) {
    sim::VisibilityList out;
    out.count = list.count;
    out.countView1 = list.countView1;
    out.countView23 = list.countView23;
    out.nearOther = list.nearOther;
    out.nearView1 = list.nearView1;
    out.blocks = list.blocks;
    data.visibility.push_back(std::move(out));
  }
  return core::Outcome<sim::DrawData>::success(std::move(data));
}

core::Outcome<sim::BillboardTint> loadBillboardTint(const assets::ExecutableImage& image, std::uint32_t courseKey) {
  assets::ImageReader reader(image);
  sim::BillboardTint tint;
  tint.fullTurn = reader.f32(kFullTurnBillboard);
  tint.halfTurn = reader.f32(kHalfTurn);
  tint.courseAngle = reader.f32(courseKey % 3 == 0 ? kBillboardAngleSecond : kBillboardAngleFirst);
  if (const core::Status status = reader.status(); !status.ok()) return core::Outcome<sim::BillboardTint>::failure(status.error);
  return core::Outcome<sim::BillboardTint>::success(tint);
}

}  // namespace kamata::load
