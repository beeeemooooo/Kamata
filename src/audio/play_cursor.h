#pragma once
// What a voice and a stream slot share when they play a run of frames (docs/behaviour/audio-mixer.md 2, 3.1 and 3.2): the levels, and a position in 4096ths of a frame that
// grows by a 4.12 pitch with the straight-line interpolation between two frames. One copy, so the two paths cannot drift apart.
#include <algorithm>
#include <cstdint>

#include "audio/command.h"

namespace kamata::audio {

constexpr std::uint32_t kPositionFraction = 12;  // the pitch's 4.12
constexpr std::uint64_t kPositionMask = (1u << kPositionFraction) - 1;

// A level is the game's 15-bit number, full at 0x3FFF; one beyond is full (behaviour 2).
inline std::int32_t clampLevel(std::int32_t level) { return std::clamp<std::int32_t>(level, -kFullLevel, kFullLevel); }

// Scales a value by a level: exact at full and at zero, truncated toward zero.
inline std::int32_t scaleLevel(std::int32_t value, std::int32_t level) { return static_cast<std::int32_t>(static_cast<std::int64_t>(value) * level / kFullLevel); }

// The straight line between two frames, `fraction` 4096ths of the way (behaviour 3.2).
inline std::int32_t lerp(std::int32_t first, std::int32_t second, std::int32_t fraction) { return first + (((second - first) * fraction) >> kPositionFraction); }

// Where a voice or a slot is in what it plays, and how fast it goes.
struct PlayCursor {
  std::uint64_t position = 0;  // in 4096ths of a frame
  std::uint16_t pitch = 0;     // 4.12 ratio of the source's rate to the mixer's

  std::uint64_t index() const { return position >> kPositionFraction; }
  std::int32_t fraction() const { return static_cast<std::int32_t>(position & kPositionMask); }
  void advance() { position += pitch; }
  // Moves the origin forward by `frames` whole frames (the frames before it were dropped).
  void rebase(std::uint64_t frames) { position -= frames << kPositionFraction; }
  // Past the end of a loop of `count` frames that starts at `loopStart`: back into it, keeping the part of the step that went past (a longer step wraps by the remainder).
  void wrap(std::uint64_t count, std::uint64_t loopStart) {
    const std::uint64_t loopLength = (count - loopStart) << kPositionFraction;
    position = (loopStart << kPositionFraction) + (position - (count << kPositionFraction)) % loopLength;
  }
};

}  // namespace kamata::audio
