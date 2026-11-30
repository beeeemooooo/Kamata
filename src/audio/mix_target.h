#pragma once
// Where a voice or a stream slot adds its frames: the dry bus, and the send of the reverb it may go to as well (docs/behaviour/audio-mixer.md 5 and 8.2). Spans of the mixer's
// buffers for one render; each has as many entries as the render has frames.
#include <cstdint>
#include <span>

namespace kamata::audio {

struct StereoBus {
  std::span<std::int32_t> left;
  std::span<std::int32_t> right;
};

struct MixTarget {
  StereoBus dry;
  StereoBus send;

  // Adds one frame of a source to the dry bus, and to the send when the source sends.
  void add(std::uint32_t frame, std::int32_t left, std::int32_t right, bool toSend) const {
    dry.left[frame] += left;
    dry.right[frame] += right;
    if (toSend) {
      send.left[frame] += left;
      send.right[frame] += right;
    }
  }
};

}  // namespace kamata::audio
