#pragma once
// The sounds the start countdown's draw routine asks for (0x256B88, called through 0x216900 by the frame handler 0x212748 just before the HUD driver; docs/behaviour/hud.md 9.14 and
// start-countdown-sound.md). The routine draws the big 3, 2, GO for its clock (the frame counter less 0xB4, 1 to 0x11A) and, on the way, asks the game for one sound at each of four clocks:
// the clock 0x28, 0x6E, 0xAA and 0xF0 (the 3, the 2, the 1 and the GO), one after the other, the word at gp - 0x6908 (`StartCountdownSound::asked`) counting which of the four it has asked for.
// The clock 1 sets the count back to 0 (the routine's own start). The request is the game's (0x2A0A50 with the volume 0xFFFF and the ramp 0), made by the callee.
//
// `Callees::requestSound(id)` is 0x2A0A50.
#include <array>
#include <concepts>
#include <cstdint>

#include "sim/race_record.h"
#include "sim/start_countdown_clock.h"

namespace kamata::sim {

// What the routine keeps between ticks: how many of the four it has asked for (gp - 0x6908). Part of `SoundState` (sound_state.h).
struct StartCountdownSound {
  std::int32_t asked = 0;
};

struct StartRequest {
  std::int32_t clock;
  std::int32_t sound;   // the sound id asked for
};
inline constexpr std::array<StartRequest, 4> kStartRequests{{{0x28, 0x12C}, {0x6E, 0x12D}, {0xAA, 0x12E}, {0xF0, 0x12F}}};

// What the routine calls: `requestSound(id)` is 0x2A0A50.
template <class C>
concept StartCountdownCallees = requires(C& callees, std::int32_t id) { callees.requestSound(id); };

// The routine's sound part for the tick. A count beyond the four (or below 0) asks for nothing: the original's list ends there too.
template <StartCountdownCallees Callees>
void stepStartCountdownSound(const Race& race, StartCountdownSound& sound, Callees& callees) {
  std::int32_t& asked = sound.asked;
  const std::int32_t clock = startCountdownClock(race);
  if (clock == 0) return;
  if (clock == 1) asked = 0;
  if (asked < 0 || static_cast<std::size_t>(asked) >= kStartRequests.size()) return;
  const StartRequest& next = kStartRequests[static_cast<std::size_t>(asked)];
  if (clock != next.clock) return;
  callees.requestSound(next.sound);
  ++asked;
}

}  // namespace kamata::sim
