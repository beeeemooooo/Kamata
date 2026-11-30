#include "assets/sound/sound_table.h"

#include <string>
#include <utility>

#include "assets/r5_pack.h"
#include "core/byte_io.h"

namespace kamata::assets {
namespace {

constexpr std::size_t kRecordBytes = 12, kHeaderBytes = 8;
constexpr std::size_t kKindOffset = 4, kSpreadOffset = 8;
constexpr std::uint32_t kHeaderSection = 0, kTableSection = 1;

}  // namespace

core::Outcome<SoundTable> parseSoundTable(std::span<const std::uint8_t> section) {
  using Result = core::Outcome<SoundTable>;
  core::ByteReader head(section);
  SoundTable table;
  table.firstSound = head.u32();
  const std::uint32_t count = head.u32();
  if (!head.ok()) return Result::failure("a table of sounds shorter than its first record");
  if (std::uint64_t{count} * kRecordBytes + kHeaderBytes > section.size()) return Result::failure("a table of sounds that counts " + std::to_string(count) + " records and holds " + std::to_string(section.size()) + " bytes");
  for (std::uint32_t i = 0; i < count; ++i) {
    const std::span<const std::uint8_t> bytes = section.subspan(kHeaderBytes + std::size_t{i} * kRecordBytes, kRecordBytes);
    table.records.push_back({.attributes = static_cast<std::uint16_t>(bytes[0] | bytes[1] << 8), .kind = bytes[kKindOffset], .pitchSpread = bytes[kSpreadOffset]});
  }
  return Result::success(std::move(table));
}

core::Outcome<SoundBankTable> readSoundBankTable(std::span<const std::uint8_t> pack) {
  using Result = core::Outcome<SoundBankTable>;
  const auto headerBytes = r5PackSection(pack, kHeaderSection);
  if (!headerBytes.ok()) return Result::failure(headerBytes.error);
  auto header = parseSoundBankHeader(headerBytes.value);
  if (!header.ok()) return Result::failure(header.error);
  const auto tableBytes = r5PackSection(pack, kTableSection);
  if (!tableBytes.ok()) return Result::failure(tableBytes.error);
  auto table = parseSoundTable(tableBytes.value);
  if (!table.ok()) return Result::failure(table.error);
  return Result::success(SoundBankTable{std::move(header.value), std::move(table.value)});
}

}  // namespace kamata::assets
