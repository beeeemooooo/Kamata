#pragma once
// 0x204018's second entry, 0x204170: a car's countdown (assumed: a timer that runs while the car's two lap words agree and the race is on)
// and the beeps it gives. The timer lives in a per-car slot the entry clears at once and sets again, one more, when the car's halfword and
// word agree, differ from the course's direction word (the reverse word, hub +0x10: 0x2041F8) and the game's mode word (world +0x10) is under 4. While a race is on (that
// word is 3) a slot that has run 300 ticks into its 600 gives a beep, alternating between two sounds with a flag. The race's mode decides two things: a free run has no
// countdown (0x2041D4), and the two-player race gives no beep (0x20422C). The roles are assumed. Pure functions of values; the stage that fills it
// from the car and the race is stepCarCountdown (countdown_stage.h).
#include <cstdint>
#include <optional>

#include "core/race_mode.h"

namespace kamata::sim {

inline constexpr std::int32_t kBeepPeriod = 600, kBeepPhase = 300;
inline constexpr std::int32_t kBeepFirst = 0x1F41, kBeepSecond = 0x1F42;  // the sound each beep asks for
inline constexpr std::int32_t kBeepGameMode = 3;                          // the game's mode word (world +0x10) while the race is on: the beeps are asked for then only

// The entry does its work unless the race is a free run, and while the table the original tests has an entry.
inline bool countdownRuns(core::RaceMode mode, std::int32_t entries) { return mode != core::RaceMode::FreeRun && 0 < entries; }

// The slot counts one more when the car's halfword (sign extended) equals its word, the course's reverse word differs from it and the game's mode word is
// under 4.
inline bool countdownAdvances(std::int16_t halfword, std::int32_t word, std::int32_t reverse, std::int32_t gameMode) {
  return halfword == word && halfword != reverse && gameMode < 4;
}

// A beep is looked at unless the race is the two-player one, while the block word is zero and the game's mode word says the race is on.
inline bool countdownLooksForBeep(core::RaceMode mode, std::int32_t block, std::int32_t gameMode) {
  return mode != core::RaceMode::TwoPlayers && block == 0 && gameMode == kBeepGameMode;
}

struct Beep {
  std::int32_t sound;
  std::int32_t flag;  // what the flag word becomes
};

// A slot that is not negative beyond a period and whose remainder is the phase beeps: the second sound when the flag is set, the first
// when it is clear, and the flag toggles.
inline std::optional<Beep> countdownBeep(std::int32_t slot, std::int32_t flag) {
  if (slot / kBeepPeriod < 0 || slot % kBeepPeriod != kBeepPhase) return std::nullopt;
  return flag != 0 ? Beep{kBeepSecond, 0} : Beep{kBeepFirst, 1};
}

}  // namespace kamata::sim
