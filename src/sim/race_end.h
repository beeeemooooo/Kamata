#pragma once
// How the race is ended (docs/behaviour/race-flow.md 3 to 5): the exit word the frame handler 0x212748 and the finish 0x214D30 leave in `0x1DDF590`. It is the only word of the end that is
// not in the hub or the world record, so it is a record of its own (the flyover's clock `IntroClock` is the other one); the race's other end words are `Race::failed`, `finishRank`,
// `finishLap` and `finishKey`. That the race has been left is `SimState::raceLeft` (race_outcome.h).
#include <cstdint>

namespace kamata::sim {

struct RaceEnd {
  std::int32_t exitCode;  // 0x1DDF590: 0 until something ends the race; the codes below; written by `stepFinish`'s callers, the time-up check and the pause's two ways out
};

// The values of `RaceEnd::exitCode`, which the flow takes as its next handler. `kExitFinished` is the finish (`0x214D30`); `kExitTimeUp` the time limit ran out (the handler's own check);
// `kExitRetire` and `kExitQuit` are the pause menu's two ways out (the host's choices, pause_choice.h). What each handler does is the flow's [assumed].
inline constexpr std::int32_t kExitNone = 0, kExitRetire = 0x20000, kExitTimeUp = 0x20002, kExitFinished = 0x20003, kExitQuit = 0x50001;

// 0x218FA8 starts the demo with its exit word set: 0x50002 when the course word (hub +0xC) is 0, else 0x50001 (the same value as the pause's quit). Nothing reads it in the demo's handler.
inline constexpr std::int32_t kExitDemoTitle = 0x50002;
inline constexpr std::int32_t demoExitCode(std::int32_t classWord) { return classWord == 0 ? kExitDemoTitle : kExitQuit; }

}  // namespace kamata::sim
