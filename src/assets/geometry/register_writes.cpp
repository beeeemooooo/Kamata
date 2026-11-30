#include "assets/geometry/register_writes.h"

#include <cstdio>

#include "assets/geometry/units.h"
#include "core/byte_io.h"

namespace kamata::assets::geometry {
namespace {

constexpr unsigned kRegisterAddressData = 0xE;  // the register descriptor that says "address and data"

}  // namespace

TagPrimitive tagPrimitive(std::uint64_t tagLow) {
  TagPrimitive p;
  p.present = ((tagLow >> 46) & 1u) != 0;
  p.attributes = static_cast<std::uint32_t>((tagLow >> 47) & 0x7FFu);
  return p;
}

core::Status applyRegisterWrites(std::span<const std::uint8_t> bytes, MaterialState& state) {
  std::size_t at = 0;
  while (at + 16 <= bytes.size()) {
    const std::uint64_t low = core::readLe64(bytes, at), high = core::readLe64(bytes, at + 8);
    at += 16;
    const std::size_t loops = low & 0x7FFFu;
    const unsigned format = static_cast<unsigned>((low >> 58) & 3u);
    const unsigned registers = ((low >> 60) & 0xFu) ? static_cast<unsigned>((low >> 60) & 0xFu) : 16u;
    std::size_t dataBytes = 0;
    if (format == 0) {
      dataBytes = loops * registers * 16;
    } else if (format == 1) {
      dataBytes = ((loops * registers + 1) / 2) * 16;
    } else {
      dataBytes = loops * 16;
    }
    if (at + dataBytes > bytes.size()) {
      char text[96];
      std::snprintf(text, sizeof text, "packet data of %zu bytes at offset 0x%zX runs past the packet", dataBytes, at);
      return core::failed(text);
    }
    if (format == 0) {
      bool anyAddressData = false;
      for (unsigned r = 0; r < registers; ++r) anyAddressData |= ((high >> (4 * r)) & 0xFu) == kRegisterAddressData;
      if (anyAddressData) {
        std::size_t entry = at;
        for (std::size_t l = 0; l < loops; ++l) {
          for (unsigned r = 0; r < registers; ++r, entry += 16) {
            if (((high >> (4 * r)) & 0xFu) != kRegisterAddressData) continue;
            if (auto s = state.write(bytes[entry + 8], core::readLe64(bytes, entry)); !s.ok()) return s;
          }
        }
      }
    }
    at += dataBytes;
    if (low & 0x8000u) break;  // the tag that ends the packet
  }
  return core::done();
}

}  // namespace kamata::assets::geometry
