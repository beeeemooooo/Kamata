#pragma once
// The title's art as the renderer holds it between the load and the GPU (docs/behaviour/render-title.md 1; register D521): the pictures of the executable's run as RGBA8 texels, after them the 64
// pictures of the grid, and the atlas the draw lists are made with, made once from `assets::PictureRun`. The list of images and the atlas that names places in it are made here together, so the grid's
// place in the list is written once. It owns the texels its `PictureView`s point at (a pass copies them to the GPU when it is made), so it is built once, not copied or moved (a pointer holds it), and
// it outlives the recorder that is made from its images. Pure (no graphics API): a screen is its images and its builder, and both are the frontend's.
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

#include "assets/title_art.h"
#include "core/outcome.h"
#include "render/frontend/screen_draw.h"
#include "render/frontend/title_build.h"
#include "render/frontend/owned_pictures.h"
#include "view/title_frame.h"

namespace kamata::render {

class TitlePictures {
 public:
  // Fails, saying what, for pictures the atlas cannot be made from (`titleAtlas`).
  static core::Outcome<std::unique_ptr<const TitlePictures>> make(const assets::PictureRun& art);

  TitlePictures(const TitlePictures&) = delete;
  TitlePictures& operator=(const TitlePictures&) = delete;

  std::span<const PictureView> images() const { return pictures_.views(); }   // what `ScreenQuad::image` of the title's draw lists indexes

  // The draw list of one tick of the title (`buildTitleDraw` with this atlas).
  core::Outcome<ScreenDraw> draw(const view::TitleFrame& frame) const { return buildTitleDraw(frame, atlas_); }

 private:
  TitlePictures() = default;

  OwnedPictures pictures_;
  TitleAtlas atlas_;
};

}  // namespace kamata::render
