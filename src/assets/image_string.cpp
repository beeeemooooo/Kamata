#include "assets/image_string.h"

#include <cstdio>

namespace kamata::assets {
namespace {

std::string hex(std::uint32_t address) {
  char buffer[16];
  std::snprintf(buffer, sizeof buffer, "0x%X", address);
  return buffer;
}

}  // namespace

core::Outcome<std::string> readImageString(ImageReader& reader, std::uint32_t address, std::uint32_t longest) {
  using Result = core::Outcome<std::string>;
  std::string text;
  for (std::uint32_t i = 0; i < longest; ++i) {
    const std::uint8_t byte = reader.u8(address + i);
    if (!reader.status().ok()) return Result::failure("the string at " + hex(address) + ": " + reader.status().error);
    if (byte == 0) return Result::success(std::move(text));
    text.push_back(static_cast<char>(byte));
  }
  return Result::failure("the string at " + hex(address) + " has no end within " + std::to_string(longest) + " bytes");
}

}  // namespace kamata::assets
