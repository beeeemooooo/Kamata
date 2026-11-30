#pragma once
// A picture made at load as the renderer hands it from its pure code to a pass: RGBA8 texels owned by someone else. Pure (no graphics API): `render/targets/picture_upload.h` puts such pictures on the GPU.
#include <cstdint>
#include <span>

namespace kamata::render {

// A picture of `width` x `height` RGBA8 texels, rows after rows with no padding (`rgba.size() == width * height * 4`).
struct PictureView {
  std::uint32_t width = 0, height = 0;
  std::span<const std::uint8_t> rgba;
};

}  // namespace kamata::render
