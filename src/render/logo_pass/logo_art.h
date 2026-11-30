#pragma once
// The logo's art as the renderer holds it between the load and the GPU (K3b logo, the flow's wiring; D496): the file's pictures as RGBA8 texels, the model and its scene, and the atlas's places, made once from
// `assets::LogoFile`. It owns the texels the pass's `PictureView`s point at (the pass copies them to the GPU when it is made) and the atlas the draw lists are made with, so it is built once, not copied or moved (a pointer holds it), and it outlives the `LogoRecorder` that is made from it.
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

#include "assets/logo_file.h"
#include "assets/logo_words.h"
#include "core/outcome.h"
#include "render/frontend/logo_build.h"
#include "render/frontend/logo_draw.h"
#include "render/frontend/logo_model.h"
#include "render/targets/picture_upload.h"
#include "view/logo_frame.h"

namespace kamata::render {

class LogoArt {
 public:
  // Fails, saying what, for a file the atlas or the model cannot be made from (`logoAtlasImages`, `buildLogoModel`).
  static core::Outcome<std::unique_ptr<const LogoArt>> make(const assets::LogoFile& file, const assets::LogoSceneWords& words);

  LogoArt(const LogoArt&) = delete;
  LogoArt& operator=(const LogoArt&) = delete;

  std::span<const PictureView> images() const { return views_; }   // the file's images, in order (`LogoSprite::image` indexes them)
  const LogoModel& model() const { return model_; }

  // The draw list of one tick of the logo screen (`buildLogoDraw` with this atlas).
  core::Outcome<LogoDraw> draw(const view::LogoFrame& frame) const { return buildLogoDraw(frame, atlas_); }

 private:
  LogoArt() = default;

  std::vector<std::vector<std::uint8_t>> texels_;
  std::vector<PictureView> views_;
  LogoModel model_;
  LogoAtlasImages atlas_{};
};

}  // namespace kamata::render
