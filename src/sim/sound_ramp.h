#pragma once
// The ramps of the game's sound levels (0x294D40, 0x299418): a value that moves to a target in a number of steps. Whether they are
// simulation state or input of the sound driver is open (docs/behaviour/fields-sound.md 5). Pure functions of values; the records are
// in sim/sound_record.h (maps: tests/v1/thunks/sound_map.h).
#include <cstdint>
#include <optional>

namespace kamata::sim {

// 0x294D40: a ramp from the value it has to `target` in `frames + 1` steps. The step is the whole division of the distance (a halfword),
// the counter is `frames + 1` (wrapping, as the original's addition does). A negative `frames` sets up nothing.
struct Ramp {
  std::uint16_t target;
  std::int16_t step;
  std::int16_t counter;
};

inline std::optional<Ramp> startRamp(std::uint16_t current, std::uint32_t target, std::int32_t frames) {
  if (frames < 0) return std::nullopt;
  const std::int32_t counter = static_cast<std::int32_t>(static_cast<std::uint32_t>(frames) + 1u);
  const std::int32_t distance = static_cast<std::int32_t>(static_cast<std::uint16_t>(target)) - static_cast<std::int32_t>(current);
  return Ramp{static_cast<std::uint16_t>(target), static_cast<std::int16_t>(distance / counter), static_cast<std::int16_t>(counter)};
}

// 0x299418: ramp 2 also holds the music (`SoundGlobals::musicHeld` to 1) before it is set up.
inline constexpr std::int32_t kMusicHoldRamp = 2;
inline bool holdsMusic(std::int32_t ramp) { return ramp == kMusicHoldRamp; }

}  // namespace kamata::sim
