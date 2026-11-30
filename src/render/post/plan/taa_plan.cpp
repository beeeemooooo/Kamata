#include "render/post/plan/taa_plan.h"

#include "core/hash.h"
#include "core/value_hash.h"

namespace kamata::render {

TaaPlan planTaa(const FrameConstants& frame, const TaaHistory& history, const TaaSettings& settings) {
  const bool sameSize = history.width == frame.renderWidth && history.height == frame.renderHeight;
  const bool consecutive = history.frameIndex + 1u == frame.frameIndex;
  const bool usable = history.valid && history.resolved <= 1 && sameSize && consecutive && frame.historyValid != 0;

  TaaPlan plan;
  TaaConstants& c = plan.constants;
  c.width = frame.renderWidth;
  c.height = frame.renderHeight;
  c.historyValid = usable ? 1u : 0u;
  c.historyRead = history.resolved == 1 ? 1u : 0u;
  // The clip offset is in clip units before the divide by w: the picture's width is two of them, and clip y points up while the pixel rows point down.
  c.jitterX = frame.jitter.x * (0.5f * static_cast<float>(frame.renderWidth));
  c.jitterY = frame.jitter.y * (-0.5f * static_cast<float>(frame.renderHeight));
  c.feedback = settings.feedback;
  c.clipSigma = settings.clipSigma;

  plan.next.valid = true;  // whatever this frame read, it writes a resolved picture
  plan.next.width = frame.renderWidth;
  plan.next.height = frame.renderHeight;
  plan.next.frameIndex = frame.frameIndex;
  plan.next.resolved = 1u - c.historyRead;
  return plan;
}

std::uint64_t hashTaaConstants(const TaaConstants& constants) {
  static_assert(sizeof(TaaConstants) == 32);
  const auto& [width, height, historyValid, historyRead, jitterX, jitterY, feedback, clipSigma] = constants;
  std::uint64_t h = core::kFnvOffset;
  h = core::mixValue(core::mixValue(core::mixValue(core::mixValue(h, width), height), historyValid), historyRead);
  return core::mixValue(core::mixValue(core::mixValue(core::mixValue(h, jitterX), jitterY), feedback), clipSigma);
}

}  // namespace kamata::render
