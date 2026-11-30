#include "render/screen_pass/screen_recorder.h"

namespace kamata::render {

ScreenRecorder::ScreenRecorder(rhi::Device& device, std::span<const PictureView> images, unsigned frameSlots) : pass_(device, images, frameSlots), slots_(device, frameSlots) {}

ScreenRecorder::ScreenRecorder(rhi::Device& device, PreparedPictures&& images, unsigned frameSlots) : pass_(device, std::move(images), frameSlots), slots_(device, frameSlots) {}

core::Outcome<std::uint64_t> ScreenRecorder::draw(const ScreenDraw& draw, rhi::Texture& output, std::uint32_t finalUse, const ScreenFill& fill) {
  return slots_.submit(output, finalUse, [&](rhi::CommandList& cl, unsigned slot) { return pass_.record(cl, draw, output, slot, fill); });
}

}  // namespace kamata::render
