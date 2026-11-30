#include "audio/reverb_bus.h"

#include "audio/play_cursor.h"

namespace kamata::audio {

ReverbBus::Setting ReverbBus::configure(const SetReverb& c) {
  if (c.half >= kHalfCount) return Setting::BadHalf;
  Half& half = halves_[c.half];
  half.depthLeft = clampLevel(c.depthLeft);
  half.depthRight = clampLevel(c.depthRight);
  if (half.depthLeft != 0 || half.depthRight != 0) half.used = true;
  if (half.preset == c.preset) return Setting::Applied;  // the same room again keeps its tail
  const RoomChoice choice = roomOfPreset(c.preset);
  half.engine.setRoom(choice.room);
  half.preset = c.preset;
  return choice.known ? Setting::Applied : Setting::UnknownPreset;
}

void ReverbBus::use(std::uint32_t half) { halves_[half].used = true; }

void ReverbBus::begin(std::uint32_t frames) {
  for (Half& half : halves_) {
    half.sendLeft.assign(frames, 0);
    half.sendRight.assign(frames, 0);
  }
}

StereoBus ReverbBus::send(std::uint32_t half) { return StereoBus{halves_[half].sendLeft, halves_[half].sendRight}; }

// docs/behaviour/audio-mixer.md 8.2: the engine over the send, scaled by the depth of each side.
void ReverbBus::addReturn(std::uint32_t frames, const StereoBus& dry) {
  for (Half& half : halves_) {
    if (!half.used) continue;
    for (std::uint32_t f = 0; f < frames; ++f) {
      std::int32_t wetLeft = 0;
      std::int32_t wetRight = 0;
      half.engine.process(half.sendLeft[f], half.sendRight[f], wetLeft, wetRight);
      dry.left[f] += scaleLevel(wetLeft, half.depthLeft);
      dry.right[f] += scaleLevel(wetRight, half.depthRight);
    }
  }
}

}  // namespace kamata::audio
