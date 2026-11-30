#include "assets/texture/car_texture_file.h"

#include <string>

#include "core/hash.h"

namespace kamata::assets {
namespace {

std::uint32_t read32(std::span<const std::uint8_t> bytes, std::size_t at) {
  return std::uint32_t{bytes[at]} | std::uint32_t{bytes[at + 1]} << 8 | std::uint32_t{bytes[at + 2]} << 16 | std::uint32_t{bytes[at + 3]} << 24;
}

}  // namespace

core::Outcome<CarFileSections> carTextureSections(std::span<const std::uint8_t> file) {
  using Result = core::Outcome<CarFileSections>;
  if (file.size() < kCarFileHeaderBytes || read32(file, 0) != kCarFileSections) {
    return Result::failure("a car texture file must start with the section count " + std::to_string(kCarFileSections));
  }
  CarFileSections sections{};
  for (std::size_t k = 0; k < kCarFileSections; ++k) {
    sections[k] = read32(file, 4 + 4 * k);
    if (sections[k] < kCarFileHeaderBytes || std::size_t{sections[k]} + kCarChainInSection > file.size() || (k > 0 && sections[k] <= sections[k - 1])) {
      return Result::failure("section " + std::to_string(k) + " of a car texture file starts at 0x" + core::toHexNumber(sections[k]) + ", outside the file or out of order");
    }
  }
  return Result::success(sections);
}

}  // namespace kamata::assets
