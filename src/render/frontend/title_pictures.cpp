#include "render/frontend/title_pictures.h"

#include <utility>

#include "assets/texture/cpu_texture.h"

namespace kamata::render {

namespace {

// A picture of the grid as RGBA8: white, the game's alpha byte as it is (the draw's corner alpha carries the scale that makes 0x80 one, so an alpha above one is not lost in the texel).
std::vector<std::uint8_t> gridTexels(std::uint32_t shift) {
  const std::vector<std::uint8_t> alpha = titleGridAlpha(shift);
  std::vector<std::uint8_t> rgba(alpha.size() * 4, 255);
  for (std::size_t i = 0; i < alpha.size(); ++i) rgba[i * 4 + 3] = alpha[i];
  return rgba;
}

}  // namespace

core::Outcome<std::unique_ptr<const TitlePictures>> TitlePictures::make(const assets::PictureRun& art) {
  using Result = core::Outcome<std::unique_ptr<const TitlePictures>>;
  auto atlas = titleAtlas(art.pictures);
  if (!atlas.ok()) return Result::failure(atlas.error);
  std::unique_ptr<TitlePictures> pictures(new TitlePictures());
  pictures->atlas_ = std::move(atlas.value);
  pictures->pictures_.reserve(art.pictures.size() + kTitleGridImages);
  for (const assets::RunPicture& picture : art.pictures) pictures->pictures_.add(picture.texture.width, picture.texture.height, assets::toRgba8(picture.texture));
  pictures->atlas_.gridFirst = static_cast<std::uint32_t>(art.pictures.size());   // the grid's pictures follow the run's, one for each shift
  for (std::uint32_t shift = 0; shift < kTitleGridImages; ++shift) pictures->pictures_.add(kTitleGridSize, kTitleGridSize, gridTexels(shift));
  return Result::success(std::unique_ptr<const TitlePictures>(std::move(pictures)));
}

}  // namespace kamata::render
