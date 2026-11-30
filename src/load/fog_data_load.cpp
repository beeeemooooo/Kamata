#include "load/fog_data_load.h"

#include <string>
#include <utility>

namespace kamata::load {
namespace {

constexpr std::uint32_t kReturn = 0x03E00008;         // jr ra
constexpr std::uint32_t kLoadConstant = 0x24020000;   // addiu v0, zero, imm (the immediate in the low half)
constexpr std::uint32_t kLoadZero = 0x0000102D;       // daddu v0, zero, zero
constexpr std::uint32_t kNearOffset = 0x0C, kFarOffset = 0x10, kSplitNearOffset = 0x14, kSplitFarOffset = 0x18, kColourOffset = 0x10, kSplitColourOffset = 0x20;   // within a row, and within a keyframe (the one-player view's column, and the split screen's)
constexpr std::size_t kMaxFogKeyframes = 32;

using Result = core::Outcome<sim::FogData>;

}  // namespace

core::Outcome<sim::FogData> loadFogData(const assets::ExecutableImage& image, const assets::FogRelease& release, std::uint32_t courseKey) {
  if (courseKey >= release.courseKeys) return Result::failure("the course key " + std::to_string(courseKey) + " is past the fog's jump table of " + std::to_string(release.courseKeys) + " keys");
  assets::ImageReader reader(image);
  const std::uint32_t stub = reader.u32(release.courseMap + 4 * courseKey);
  const std::uint32_t jump = reader.u32(stub), load = reader.u32(stub + 4);
  if (const core::Status status = reader.status(); !status.ok()) return Result::failure("the fog's course map: " + status.error);
  if (jump != kReturn || (load != kLoadZero && (load & 0xFFFF0000u) != kLoadConstant)) return Result::failure("the fog's course map: the code for key " + std::to_string(courseKey) + " is not a constant return");
  const std::int32_t row = load == kLoadZero ? 0 : static_cast<std::int16_t>(load & 0xFFFFu);
  if (row < 0) return Result::failure("the course key " + std::to_string(courseKey) + " has no fog row (the original maps it to -1)");
  if (static_cast<std::uint32_t>(row) >= release.rowCount) return Result::failure("the fog row " + std::to_string(row) + " is past the table's " + std::to_string(release.rowCount) + " rows");

  sim::FogData fog;
  const std::uint32_t rowAt = release.rows + release.rowStride * static_cast<std::uint32_t>(row);
  fog.nearWord = reader.s32(rowAt + kNearOffset);
  fog.farWord = reader.s32(rowAt + kFarOffset);
  fog.splitNearWord = reader.s32(rowAt + kSplitNearOffset);
  fog.splitFarWord = reader.s32(rowAt + kSplitFarOffset);
  const std::uint32_t first = reader.u32(release.keyframeTable + 4 * static_cast<std::uint32_t>(row));
  const auto keyAt = [&](std::uint32_t at) { return sim::FogKey{reader.s32(at), reader.vec4(at + kColourOffset), reader.vec4(at + kSplitColourOffset)}; };
  fog.keys.push_back(keyAt(first - release.keyframeStride));   // the record before the table
  for (std::uint32_t at = first; fog.keys.size() <= kMaxFogKeyframes; at += release.keyframeStride) {
    fog.keys.push_back(keyAt(at));
    if (fog.keys.back().key <= 0) break;
  }
  if (const core::Status status = reader.status(); !status.ok()) return Result::failure("the fog's row " + std::to_string(row) + ": " + status.error);
  if (fog.keys.back().key > 0) return Result::failure("the fog row " + std::to_string(row) + "'s keyframes do not end at or below node 0 within " + std::to_string(kMaxFogKeyframes) + " records");
  for (std::size_t i = 1; i < fog.keys.size(); ++i)
    if (fog.keys[i].key >= fog.keys[i - 1].key) return Result::failure("the fog row " + std::to_string(row) + "'s keyframe keys do not fall (the sentinel before the table included)");
  return Result::success(std::move(fog));
}

}  // namespace kamata::load
