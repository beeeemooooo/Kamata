#include "assets/menu/menu_colours.h"

#include <string>

namespace kamata::assets {

core::Outcome<MenuColours> readMenuColoursFrom(std::span<const std::uint8_t> entry, const MenuRelease& release) {
  using Result = core::Outcome<MenuColours>;
  if (entry.size() < static_cast<std::size_t>(release.colourOffset) + 4) return Result::failure("the colour entry holds " + std::to_string(entry.size()) + " bytes, too few for a table from " + std::to_string(release.colourOffset));
  const std::size_t bytes = entry.size() - release.colourOffset;
  if (bytes % 4 != 0) return Result::failure("the colour table's " + std::to_string(bytes) + " bytes are not whole words");
  MenuColours colours;
  colours.words.resize(bytes / 4);
  for (std::size_t i = 0; i < colours.words.size(); ++i) {
    const std::uint8_t* b = entry.data() + release.colourOffset + 4 * i;
    colours.words[i] = std::uint32_t{b[0]} | std::uint32_t{b[1]} << 8 | std::uint32_t{b[2]} << 16 | std::uint32_t{b[3]} << 24;
  }
  return Result::success(std::move(colours));
}

core::Outcome<MenuColours> readMenuColours(R5Archive& archive, const MenuRelease& release) {
  const auto bytes = archive.readUnpacked(release.colourEntry);
  if (!bytes.ok()) return core::Outcome<MenuColours>::failure("the colour entry " + std::to_string(release.colourEntry) + ": " + bytes.error);
  return readMenuColoursFrom(bytes.value, release);
}

}  // namespace kamata::assets
