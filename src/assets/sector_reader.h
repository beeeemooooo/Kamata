#pragma once
// A disc as a row of 2,048-byte data sectors, the unit ISO 9660 reads (docs/formats/DISC_CHD.md).
// Not safe to share between threads.
#include <cstdint>
#include <span>

#include "core/status.h"

namespace kamata::assets {

constexpr std::uint32_t kSectorBytes = 2048;

class SectorReader {
 public:
  virtual ~SectorReader() = default;

  // The sectors of the data track, counted from the first one the file system addresses (logical block 0).
  virtual std::uint32_t sectorCount() const = 0;

  // The 2,048 data bytes of one sector; `out` is exactly that size.
  virtual core::Status readSector(std::uint32_t sector, std::span<std::uint8_t> out) = 0;
};

}  // namespace kamata::assets
