#pragma once
// The memory a captured entry of the oracle's sound trace is laid on (docs/formats/ORACLE_SOUND.md 2): the regions a record holds, at their addresses, and `fill` everywhere else, so
// that the state loader reads exactly what the oracle captured. A second image laid with a different fill shows which bytes a store wrote (v4_sound_cars).
#include <cstdint>
#include <cstring>
#include <utility>
#include <vector>

#include "oracle_import/oracle_sound.h"
#include "sim_image.h"

namespace kamata::v4 {

class CapturedImage {
 public:
  static constexpr std::uint32_t kRamBytes = 0x2000000, kScratchBytes = 0x4000;

  explicit CapturedImage(std::uint8_t fill = 0) : fill_(fill), ram_(kRamBytes, fill), scratch_(kScratchBytes, 0) {}

  // False when a region lies outside the memory.
  bool lay(const std::vector<oracle_import::OracleSoundRegion>& regions) {
    clear();
    for (const oracle_import::OracleSoundRegion& region : regions) {
      if (region.address > kRamBytes || region.bytes.size() > kRamBytes - region.address) return false;
      std::memcpy(ram_.data() + region.address, region.bytes.data(), region.bytes.size());
      laid_.push_back({region.address, static_cast<std::uint32_t>(region.bytes.size())});
    }
    return true;
  }
  bool lay(const oracle_import::OracleSoundEntryState& state) { return lay(state.regions); }
  // Puts regions over what the image holds, with no clearing first (the union of the regions of many records: bytes that never change, as the game's constants).
  void add(const std::vector<oracle_import::OracleSoundRegion>& regions) {
    for (const oracle_import::OracleSoundRegion& region : regions)
      if (region.address <= kRamBytes && region.bytes.size() <= kRamBytes - region.address) std::memcpy(ram_.data() + region.address, region.bytes.data(), region.bytes.size());
  }
  v1::ImageMemory memory() { return {{ram_.data(), ram_.size()}, {scratch_.data(), scratch_.size()}}; }
  std::uint32_t word(std::uint32_t address) const {
    std::uint32_t value = 0;
    std::memcpy(&value, ram_.data() + address, 4);
    return value;
  }
  std::uint16_t half(std::uint32_t address) const {
    std::uint16_t value = 0;
    std::memcpy(&value, ram_.data() + address, 2);
    return value;
  }
  std::uint8_t byte(std::uint32_t address) const { return ram_[address]; }
  // Changes one byte of the memory, inside a region laid (the chain of V4 puts the port's own output over the game's).
  void put(std::uint32_t address, std::uint8_t value) { ram_[address] = value; }
  float real(std::uint32_t address) const {
    float value = 0;
    std::memcpy(&value, ram_.data() + address, 4);
    return value;
  }
  const std::vector<std::uint8_t>& ram() const { return ram_; }

 private:
  void clear() {
    for (const auto& [address, size] : laid_) std::memset(ram_.data() + address, fill_, size);
    laid_.clear();
  }
  std::uint8_t fill_;
  std::vector<std::uint8_t> ram_, scratch_;
  std::vector<std::pair<std::uint32_t, std::uint32_t>> laid_;
};

}  // namespace kamata::v4
