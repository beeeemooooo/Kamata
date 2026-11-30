#include "load/data_tables_load.h"

#include <utility>

#include "core/atan_table.h"

namespace kamata::load {
namespace {

constexpr std::uint32_t kAtanTable = 0x2E2820, kPanTable = 0x310958, kFinishRankTable = 0x3054B8;

}  // namespace

core::Outcome<std::vector<float>> loadAtanTable(const assets::ExecutableImage& image) {
  using Result = core::Outcome<std::vector<float>>;
  assets::ImageReader reader(image);
  std::vector<float> table(core::kAtanTableLastIndex + 1);
  for (std::uint32_t i = 0; i < table.size(); ++i) table[i] = reader.f32(kAtanTable + 4 * i);
  if (const core::Status status = reader.status(); !status.ok()) return Result::failure(status.error);
  return Result::success(std::move(table));
}

core::Outcome<std::array<std::uint16_t, sim::kSoundPanWeights>> loadPanWeights(const assets::ExecutableImage& image) {
  using Result = core::Outcome<std::array<std::uint16_t, sim::kSoundPanWeights>>;
  assets::ImageReader reader(image);
  std::array<std::uint16_t, sim::kSoundPanWeights> pan{};
  for (std::uint32_t i = 0; i < pan.size(); ++i) pan[i] = reader.u16(kPanTable + 2 * i);
  if (const core::Status status = reader.status(); !status.ok()) return Result::failure(status.error);
  return Result::success(pan);
}

core::Outcome<std::int32_t> loadFinishRankLimit(const assets::ExecutableImage& image, const RaceSelection& selection) {
  using Result = core::Outcome<std::int32_t>;
  if (const core::Status valid = validateSelection(selection); !valid.ok()) return Result::failure(valid.error);
  assets::ImageReader reader(image);
  const std::int32_t limit = reader.s32(kFinishRankTable + 4 * static_cast<std::uint32_t>(rankTableEntry(selection)));
  if (const core::Status status = reader.status(); !status.ok()) return Result::failure(status.error);
  return Result::success(limit);
}

}  // namespace kamata::load
