#include "audio/reverb_bus.h"

namespace kamata::audio {

ReverbBus::Setting ReverbBus::configure(const SetReverb& c) {
  if (c.half >= kHalfCount) return Setting::BadHalf;
  Half& half = halves_[c.half];
  const bool depth = c.depthLeft != 0 || c.depthRight != 0;
  if (modes_ == nullptr && depth) return Setting::UnknownMode;   // a depth for a reverb that is not there: counted, not silently dropped
  if (c.mode) {
    if (modes_ == nullptr || *c.mode >= modes_->modes.size() || !half.engine.setMode(modes_->modes[*c.mode])) return Setting::UnknownMode;
  }
  half.engine.setDepth(c.depthLeft, c.depthRight);
  if (depth) half.used = true;
  return Setting::Applied;
}

void ReverbBus::use(std::uint32_t half) { halves_[half].used = true; }

void ReverbBus::begin(std::uint32_t frames) {
  for (Half& half : halves_) {
    half.sendLeft.assign(frames, 0);
    half.sendRight.assign(frames, 0);
  }
}

StereoBus ReverbBus::send(std::uint32_t half) { return StereoBus{halves_[half].sendLeft, halves_[half].sendRight}; }

// docs/behaviour/audio-mixer.md 8.2: the engine over the send; its output is already under the depth of each side.
void ReverbBus::addReturn(std::uint32_t frames, const StereoBus& dry) {
  for (Half& half : halves_) {
    if (!half.used) continue;
    for (std::uint32_t f = 0; f < frames; ++f) {
      std::int32_t wetLeft = 0;
      std::int32_t wetRight = 0;
      half.engine.process(half.sendLeft[f], half.sendRight[f], wetLeft, wetRight);
      dry.left[f] += wetLeft;
      dry.right[f] += wetRight;
    }
  }
}

}  // namespace kamata::audio
