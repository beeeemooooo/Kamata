#pragma once
// The table of R5.ALL, as the executable holds it (docs/formats/R5_ALL.md, 2 and 3).
#include <cstdint>
#include <span>
#include <vector>

#include "core/outcome.h"

namespace kamata::assets {

constexpr std::uint32_t kR5SectorBytes = 2048;
constexpr std::size_t kR5TableEntryBytes = 16;

struct R5Entry {
  std::uint32_t firstSector = 0;
  std::uint32_t sectorCount = 0;
  std::uint32_t storedBytes = 0;    // what the archive holds: the packed form when the entry is compressed
  std::uint32_t unpackedBytes = 0;  // what the entry is once unpacked

  bool compressed() const { return storedBytes != unpackedBytes; }
};

struct R5Table {
  std::vector<R5Entry> entries;
  std::uint32_t endSector = 0;  // where the last entry ends: the end marker's first sector
};

// Parses `entryCount` entries and the end marker from `bytes`, which holds at least (entryCount + 1) * 16 bytes. Fails, saying
// which entry, when an entry does not start where the one before it ends, holds more bytes than its sectors, is compressed with
// fewer bytes than a header, or the end marker is not (end sector, 0, 0, 0).
core::Outcome<R5Table> parseR5Table(std::span<const std::uint8_t> bytes, std::uint32_t entryCount);

}  // namespace kamata::assets
