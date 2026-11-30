#include "render/logo_pass/logo_art.h"

#include <utility>

#include "assets/texture/cpu_texture.h"

namespace kamata::render {

core::Outcome<std::unique_ptr<const LogoArt>> LogoArt::make(const assets::LogoFile& file, const assets::LogoSceneWords& words) {
  using Result = core::Outcome<std::unique_ptr<const LogoArt>>;
  auto atlas = logoAtlasImages(file.images);
  if (!atlas.ok()) return Result::failure(atlas.error);
  auto model = buildLogoModel(file, words);
  if (!model.ok()) return Result::failure(model.error);
  std::unique_ptr<LogoArt> art(new LogoArt());
  art->atlas_ = atlas.value;
  art->model_ = std::move(model.value);
  for (const assets::LogoImage& image : file.images) art->texels_.push_back(assets::toRgba8(image.texture));
  for (std::size_t i = 0; i < art->texels_.size(); ++i) art->views_.push_back({file.images[i].texture.width, file.images[i].texture.height, art->texels_[i]});
  return Result::success(std::unique_ptr<const LogoArt>(std::move(art)));
}

}  // namespace kamata::render
