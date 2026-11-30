#pragma once
// The clock of the race-start flyover (docs/behaviour/intro.md 1; the clock half of the original's 0x241158): the counter of the flyover and the state of its end. The flyover
// runs while the race's `gameMode` is 0. It ends when it has run to 120 ticks before its length or when the player presses Start, and then a fade of 120 ticks follows before
// the race asks for its countdown. The camera half of the function (the shots, the pose) is the view's; it poses from `IntroTick::poseCounter`.
#include <cstdint>

namespace kamata::sim {

// The two words of the clock (the original keeps them at 0x1D691B0 and 0x1D691B4), part of the state: they are what a replay's tick depends on, and a hash of the state sees them.
struct IntroClock {
  std::int32_t counter;  // the ticks the flyover has run; the counter of the pose is the one before this tick's step
  std::int32_t skip;     // 0 while the flyover runs; 1 to 120 while its end fades; then 0 again
};

inline constexpr std::int32_t kIntroShortestLength = 30;    // a camera path shorter than this never ends by itself or by Start (0x241348: the length is compared to 0x1E)
inline constexpr std::int32_t kIntroEndLead = 120;          // the flyover ends this many ticks before the last shot's end frame
inline constexpr std::int32_t kIntroEndFadeTicks = 120;     // the fade to white after the end starts

enum class IntroPhase : std::uint8_t {
  Running,    // the flyover plays (0x241158 returns 0)
  EndStarts,  // this tick the end started: Start was pressed or the length is nearly played (1)
  Fading,     // the end fades (2)
  Ended,      // the fade is over: the race asks for its countdown (3)
};

// What a tick of the flyover leaves for whoever draws it.
struct IntroTick {
  IntroPhase phase;
  std::int32_t poseCounter;  // the counter the shot is picked and posed by: the value before the tick's step, and on the tick that ends the flyover still the old one (the clock resets it)
};

// One tick of the clock: `length` is the last shot's end frame of the race's camera path (0 for a race with none), `startPressed` whether a player pressed Start this tick.
// Whether the race is still in its flyover: before its countdown the game's mode word is 0 (the clock, the camera and the HUD's absence are all this).
template <class Race>
constexpr bool inFlyover(const Race& race) { return race.gameMode == 0; }

inline IntroTick stepIntroClock(IntroClock& clock, std::int32_t length, bool startPressed) {
  const std::int32_t pose = clock.counter;
  clock.counter += 1;
  if (clock.skip == 0) {
    if (length >= kIntroShortestLength && (length - kIntroEndLead < clock.counter || startPressed)) {
      clock.skip = 1;
      return {IntroPhase::EndStarts, pose};
    }
    return {IntroPhase::Running, pose};
  }
  clock.skip += 1;
  if (clock.skip <= kIntroEndFadeTicks) return {IntroPhase::Fading, pose};
  clock.skip = 0;
  clock.counter = 0;
  return {IntroPhase::Ended, pose};
}

}  // namespace kamata::sim
