#include "assets/menu/ending_art.h"

#include <string>

namespace kamata::assets {

core::Outcome<EndingArt> readEndingArt(GameFiles& game, const ExecutableImage& image) {
  using Result = core::Outcome<EndingArt>;
  const EndingRelease& release = game.release().menu.ending;
  EndingArt out;
  auto pack = game.archive().readUnpacked(release.packEntry);
  if (!pack.ok()) return Result::failure("the ending's pack, entry " + std::to_string(release.packEntry) + ": " + pack.error);
  out.pack = std::move(pack.value);
  auto pictures = readEndingPictureTable(image, release.pictureTable);
  if (!pictures.ok()) return Result::failure(pictures.error);
  out.pictures = std::move(pictures.value);
  auto textures = readEndingTexturesFromPack(out.pack);
  if (!textures.ok()) return Result::failure(textures.error);
  out.textures = std::move(textures.value);
  auto cards = readEndingCardTables(image, release);
  if (!cards.ok()) return Result::failure("the title cards: " + cards.error);
  out.cards = std::move(cards.value);
  return Result::success(std::move(out));
}

}  // namespace kamata::assets
