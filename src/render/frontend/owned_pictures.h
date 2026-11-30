#pragma once
// The texels of a screen's pictures and the views a pass is given of them (D522 settled by D806): pictures are added once at load, and the views stay valid because each picture's bytes live on the heap
// where they were put, however the list grows. Not copied (a view points into it). Pure (no graphics API).
#include <cstdint>
#include <span>
#include <utility>
#include <vector>

#include "render/picture_view.h"

namespace kamata::render {

class OwnedPictures {
 public:
  OwnedPictures() = default;
  OwnedPictures(const OwnedPictures&) = delete;
  OwnedPictures& operator=(const OwnedPictures&) = delete;

  // Adds a picture of `width` x `height` RGBA8 texels and returns its index (the image number a draw names).
  std::uint32_t add(std::uint32_t width, std::uint32_t height, std::vector<std::uint8_t> rgba) {
    texels_.push_back(std::move(rgba));
    views_.push_back({width, height, texels_.back()});
    return static_cast<std::uint32_t>(views_.size() - 1);
  }
  void reserve(std::size_t pictures) { texels_.reserve(pictures), views_.reserve(pictures); }

  std::span<const PictureView> views() const { return views_; }

 private:
  std::vector<std::vector<std::uint8_t>> texels_;   // the inner vectors keep their bytes when the outer one grows
  std::vector<PictureView> views_;
};

}  // namespace kamata::render
