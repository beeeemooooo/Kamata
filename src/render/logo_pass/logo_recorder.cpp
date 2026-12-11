#include "render/logo_pass/logo_recorder.h"

namespace kamata::render {

LogoRecorder::LogoRecorder(rhi::Device& device, const LogoArt& art, unsigned frameSlots)
    : art_(art), device_(device), pass_(device, art.images(), art.model(), frameSlots), slots_(device, frameSlots) {}

core::Outcome<std::uint64_t> LogoRecorder::drawField(const view::LogoFrame& frame, rhi::Texture& output, std::uint32_t finalUse) {
  const auto draw = art_.draw(frame);
  if (!draw.ok()) return core::Outcome<std::uint64_t>::failure("the logo's draw: " + draw.error);
  return slots_.submit(output, finalUse, [&](rhi::CommandList& cl, unsigned slot) { return pass_.record(cl, draw.value, output, slot); });
}

core::Outcome<std::uint64_t> LogoRecorder::repeatField(const view::LogoFrame& frame, rhi::Texture& output, std::uint32_t finalUse) {
  if (slots_.pictures() == 0 || !pass_.holdsField()) return drawField(frame, output, finalUse);   // (no field yet, or the pictures were released)
  // A repeat reads the pass's pictures and no primitive buffer: it takes no slot.
  return submitPicture(device_, output, finalUse, [&](rhi::CommandList& cl) { return pass_.show(cl, output); });
}

}  // namespace kamata::render
