#pragma once
// The mixer's rate and the length of a tick in frames (docs/K4_PLAN.md decision 11: 800 frames a tick at 60 ticks a second). The mixer itself renders any count of frames;
// whoever drives it (the host, a tool) takes the tick's length from here.
#include <cstdint>

namespace kamata::audio {

constexpr std::uint32_t kSampleRate = 48000;
constexpr std::uint32_t kFramesPerTick = 800;

}  // namespace kamata::audio
