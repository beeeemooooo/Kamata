#include "assets/r5_table.h"

#include <string>

#include "assets/r5_compression.h"
#include "core/byte_io.h"

namespace kamata::assets {

core::Outcome<R5Table> parseR5Table(std::span<const std::uint8_t> bytes, std::uint32_t entryCount) {
  using Result = core::Outcome<R5Table>;
  core::ByteReader reader(bytes);
  R5Table table;
  table.entries.reserve(entryCount);
  for (std::uint32_t i = 0; i <= entryCount; ++i) {
    R5Entry entry;
    entry.firstSector = reader.u32();
    entry.sectorCount = reader.u32();
    entry.storedBytes = reader.u32();
    entry.unpackedBytes = reader.u32();
    if (!reader.ok()) return Result::failure("R5.ALL table: " + std::to_string(bytes.size()) + " bytes cannot hold " + std::to_string(entryCount) + " entries and the end marker");
    if (i > 0) {
      const R5Entry& before = table.entries.back();
      if (entry.firstSector != std::uint64_t{before.firstSector} + before.sectorCount) {
        return Result::failure("R5.ALL table: " + std::string(i == entryCount ? "the end marker" : "entry " + std::to_string(i)) + " starts at sector " + std::to_string(entry.firstSector) +
                               ", where entry " + std::to_string(i - 1) + " ends at " + std::to_string(std::uint64_t{before.firstSector} + before.sectorCount));
      }
    }
    if (i == entryCount) {
      if (entry.sectorCount != 0 || entry.storedBytes != 0 || entry.unpackedBytes != 0) return Result::failure("R5.ALL table: the end marker is not (end sector, 0, 0, 0)");
      table.endSector = entry.firstSector;
      break;
    }
    if (entry.storedBytes > std::uint64_t{entry.sectorCount} * kR5SectorBytes) {
      return Result::failure("R5.ALL table: entry " + std::to_string(i) + " stores " + std::to_string(entry.storedBytes) + " bytes in " + std::to_string(entry.sectorCount) + " sectors");
    }
    if (entry.compressed() && entry.storedBytes < kR5PackedHeaderBytes) {
      return Result::failure("R5.ALL table: entry " + std::to_string(i) + " is compressed and stores only " + std::to_string(entry.storedBytes) + " bytes");
    }
    table.entries.push_back(entry);
  }
  return Result::success(std::move(table));
}

}  // namespace kamata::assets
