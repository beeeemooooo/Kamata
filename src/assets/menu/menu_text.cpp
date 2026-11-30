#include "assets/menu/menu_text.h"

#include "assets/image_string.h"
#include "assets/inline_label.h"

namespace kamata::assets {
namespace {

// The guest stack: a string argument in it is a copy a trace shows only by its bytes (the frame's own pool then holds them), so the address names no executable text.
constexpr std::uint32_t kStackFirst = 0x01F00000, kStackLast = 0x02000000;

}  // namespace

std::function<std::string(std::uint32_t word)> menuExeTextLookup(const ExecutableImage& image) {
  return [&image](std::uint32_t word) -> std::string {
    if ((word & 0xC0000000u) == 0xC0000000u) {   // an inline literal: the function in bits 0..21, the slot in bits 22..29
      const auto label = readInlineLabel(image, word & 0x3FFFFFu, (word >> 22) & 0xFFu);
      return label.ok() ? label.value : std::string{};
    }
    if ((word & 0x40000000u) != 0) return {};   // a pool offset: the frame's, not the executable's
    const std::uint32_t address = word & 0x3FFFFFFFu;
    if (address >= kStackFirst && address < kStackLast) return {};
    ImageReader reader(image);
    const auto text = readImageString(reader, address);
    return text.ok() ? text.value : std::string{};
  };
}

}  // namespace kamata::assets
