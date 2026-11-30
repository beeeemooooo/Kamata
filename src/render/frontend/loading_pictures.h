#pragma once
// The "Now Loading" screen's art as the renderer holds it between the load and the GPU (docs/behaviour/loading-screen.md 5.5; D803): the one picture of the executable's run as RGBA8 texels, and the draw lists
// made with its size. It owns the texels its `PictureView` points at (a pass copies them to the GPU when it is made), so it is built once, not copied or moved, and it outlives the recorder made from its
// images. Pure (no graphics API).
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

#include "assets/loading_art.h"
#include "core/outcome.h"
#include "render/frontend/loading_build.h"
#include "render/frontend/owned_pictures.h"
#include "view/loading_frame.h"

namespace kamata::render {

class LoadingPictures {
 public:
  static std::unique_ptr<const LoadingPictures> make(const assets::LoadingArt& art);

  LoadingPictures(const LoadingPictures&) = delete;
  LoadingPictures& operator=(const LoadingPictures&) = delete;

  std::span<const PictureView> images() const { return pictures_.views(); }   // what `ScreenQuad::image` of the loading draw lists indexes: image 0

  // The draw list of one tick (`buildLoadingDraw` with the picture's size).
  core::Outcome<ScreenDraw> draw(const view::LoadingFrame& frame) const { return buildLoadingDraw(frame, static_cast<float>(width_), static_cast<float>(height_)); }

 private:
  LoadingPictures() = default;

  OwnedPictures pictures_;
  std::uint32_t width_ = 0, height_ = 0;   // the picture's size in texels
};

}  // namespace kamata::render
