#include "assets/menu/menu_intro.h"

#include <string>

#include "assets/r5_pack.h"

namespace kamata::assets {

core::Outcome<IntroPictures> readIntroPicturesFromPack(std::span<const std::uint8_t> pack) {
  using Result = core::Outcome<IntroPictures>;
  auto count = r5PackSectionCount(pack);
  if (!count.ok()) return Result::failure("the opening's pictures: " + count.error);
  if (count.value != kIntroPictureCount) return Result::failure("the opening's pack holds " + std::to_string(count.value) + " pictures, not " + std::to_string(kIntroPictureCount));
  IntroPictures out;
  for (std::uint32_t i = 0; i < kIntroPictureCount; ++i) {
    auto section = r5PackSection(pack, i);
    if (!section.ok()) return Result::failure("the opening's picture " + std::to_string(i) + ": " + section.error);
    auto picture = readPackedPicture(section.value, "the opening's picture " + std::to_string(i));
    if (!picture.ok()) return Result::failure(picture.error);
    out.pictures[i] = std::move(picture.value);
  }
  return Result::success(std::move(out));
}

core::Outcome<IntroPictures> readIntroPictures(GameFiles& game) {
  using Result = core::Outcome<IntroPictures>;
  const std::uint32_t entry = game.release().menu.intro.pictureEntry;
  auto pack = game.archive().readUnpacked(entry);
  if (!pack.ok()) return Result::failure("the opening's pictures, entry " + std::to_string(entry) + ": " + pack.error);
  return readIntroPicturesFromPack(pack.value);
}

}  // namespace kamata::assets
