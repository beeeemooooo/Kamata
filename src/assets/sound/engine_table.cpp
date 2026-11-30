#include "assets/sound/engine_table.h"

#include <algorithm>
#include <string>
#include <utility>

#include "core/byte_io.h"

namespace kamata::assets {
namespace {

constexpr std::size_t kHeaderBytes = 16, kRecordBytes = 0x84, kRecordsInGroup = 16, kPaddingBytes = 8;

EngineCurve readCurve(core::ByteReader& reader) {
  EngineCurve curve;
  for (std::int16_t& revs : curve.revs) revs = static_cast<std::int16_t>(reader.u16());
  for (std::int16_t& value : curve.values) value = static_cast<std::int16_t>(reader.u16());
  return curve;
}

}  // namespace

core::Outcome<EngineTable> readEngineTable(std::span<const std::uint8_t> section) {
  using Result = core::Outcome<EngineTable>;
  if (section.size() < kHeaderBytes || (section.size() - kHeaderBytes) % (kRecordBytes * kRecordsInGroup) != 0 || section.size() == kHeaderBytes)
    return Result::failure("engine table: " + std::to_string(section.size()) + " bytes are not a header and a whole number of groups of " + std::to_string(kRecordsInGroup) + " records of " +
                           std::to_string(kRecordBytes));
  core::ByteReader reader(section);
  EngineTable table;
  table.identifier = reader.u32();
  table.recordsPerGroup = reader.u32();
  const std::uint32_t reservedFirst = reader.u32(), reservedSecond = reader.u32();
  if (table.recordsPerGroup != kRecordsInGroup) return Result::failure("engine table: the group size is " + std::to_string(table.recordsPerGroup) + ", not " + std::to_string(kRecordsInGroup));
  if (reservedFirst != 0 || reservedSecond != 0) return Result::failure("engine table: the last two words of the header are not zero");
  const std::size_t count = (section.size() - kHeaderBytes) / kRecordBytes;
  table.records.reserve(count);
  for (std::size_t n = 0; n < count; ++n) {
    EngineRecord record;
    record.slot = static_cast<std::int32_t>(reader.u32());
    record.sampleWord = static_cast<std::int32_t>(reader.u32());
    record.pitchNote = static_cast<std::int16_t>(reader.u16());
    record.pitchSpan = static_cast<std::int16_t>(reader.u16());
    record.followsSpeed = static_cast<std::int16_t>(reader.u16());
    record.startChance = static_cast<std::int16_t>(reader.u16());
    record.width = static_cast<std::int16_t>(reader.u16());
    record.lowAt = static_cast<std::int16_t>(reader.u16());
    record.highAt = static_cast<std::int16_t>(reader.u16());
    record.mixWeight = reader.u16();
    record.fadeWeight = reader.u16();
    record.pitch = readCurve(reader);
    record.volume = readCurve(reader);
    record.lastWord = static_cast<std::int16_t>(reader.u16());
    for (const std::uint8_t byte : reader.raw(kPaddingBytes))
      if (byte != 0) return Result::failure("engine table: record " + std::to_string(n) + " has bytes after its last field that are not zero");
    table.records.push_back(record);
  }
  if (!reader.ok()) return Result::failure("engine table: the section ended inside a record");
  return Result::success(std::move(table));
}

}  // namespace kamata::assets
