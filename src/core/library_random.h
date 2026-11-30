#pragma once
// The C library's random generator of the game (0x2D5F40, `rand`): the linear congruential recurrence on a state of its own, whose value is the low 31 bits. It is a pure
// recurrence, so it lives here for both sides that draw from it: the simulation (the sound start's pitch spread, the burst's advance past its 504 draws) and the view
// side (the sparks' launch). The game's own generators (0x211AA0, 0x211BD0) are the same recurrence with the top 16 bits as the value (sim/random.h) and share the step.
#include <cstdint>

namespace kamata::core {

// The recurrence of the game's three generators: state * 0x41C64E6D + 0x3039.
inline std::uint32_t nextLinearState(std::uint32_t state) {
  constexpr std::uint32_t kMultiplier = 0x41C64E6Du;
  constexpr std::uint32_t kIncrement = 0x3039u;
  return state * kMultiplier + kIncrement;
}

struct LibraryRandomStep {
  std::uint32_t state;  // the new state
  std::uint32_t value;  // the value drawn: the low 31 bits (callers keep the low 15)
};

// 0x2D5F40: the next draw of the C library's `rand`.
inline LibraryRandomStep nextLibraryRandom(std::uint32_t state) {
  const std::uint32_t next = nextLinearState(state);
  return {next, next & 0x7FFFFFFFu};
}

// A run of draws from one state, for a kernel that draws several in a row: each call is its own statement, so the order is the order of the calls. The state to store
// back is `state`.
struct LibraryRandomStream {
  std::uint32_t state;

  std::uint32_t value() {
    const LibraryRandomStep step = nextLibraryRandom(state);
    state = step.state;
    return step.value;
  }
};

// A value divided by the game's constant (a float global), as a float in [0, 1) when the constant is 65536.
inline float randomFraction(std::uint32_t value, float divisor) { return static_cast<float>(static_cast<std::int32_t>(value)) / divisor; }

}  // namespace kamata::core
