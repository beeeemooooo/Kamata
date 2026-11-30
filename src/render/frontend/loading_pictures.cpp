#include "render/frontend/loading_pictures.h"

#include "assets/texture/cpu_texture.h"

namespace kamata::render {

std::unique_ptr<const LoadingPictures> LoadingPictures::make(const assets::LoadingArt& art) {
  std::unique_ptr<LoadingPictures> pictures(new LoadingPictures());
  pictures->width_ = art.picture.texture.width, pictures->height_ = art.picture.texture.height;
  pictures->pictures_.add(pictures->width_, pictures->height_, assets::toRgba8(art.picture.texture));
  return pictures;
}

}  // namespace kamata::render
