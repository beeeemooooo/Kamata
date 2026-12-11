#pragma once
// The game's sound functions the attract screens call (playtest 1.3: the Namco logo's jingle, the title's cues), as an interface a screen is lent: `MenuSound` implements it (host/menu_sound.h), so a screen's
// library need not link the menus' (the title's does not). Each screen keeps the arguments of its own calls (view/logo_frame.h, view/title_frame.h). A screen that renders on it calls `beginTick` before the
// tick's calls and `endTick` after: one block a tick.
#include <cstdint>

namespace kamata::host {

class ScreenSound {
 public:
  virtual ~ScreenSound() = default;

  virtual void restart() = 0;                     // a state as the sound's set-up leaves it, nothing playing
  virtual void bankIn(std::int32_t entry) = 0;    // the loader brought in the bank of archive entry `entry` (`0x2A00D8`): its groups join the table (an entry this sound was not given: a failure)
  virtual void bankOut(std::int32_t entry) = 0;   // the bank is released (`0x2A0368`, `0x29A0C0`): its sound numbers go back to what the menus' own banks make (an entry not given: a failure)
  virtual void beginTick() = 0;
  virtual void endTick() = 0;
  virtual void cue(std::int32_t sound, std::int32_t volume, std::int32_t ramp) = 0;                                                    // 0x2A0440
  virtual void startPair(std::int32_t first, std::int32_t second, std::int32_t volume, std::int32_t secondVolume, std::int32_t ramp) = 0;   // 0x2A0460
  virtual void stopPair() = 0;                                                                                                           // 0x2A0558
  virtual void reverbDepth(std::int32_t half, std::int32_t first, std::int32_t second, std::int32_t mode) = 0;                            // 0x295C58 (mode -1: the depths alone)
};

// The reverb depth the game sets on both halves of the sound (`0x295C58(half, depth, depth, -1)`) where a screen's sound is set up: the title's bank load `0x29A018` gives 0x3FFF, the menus' loader's sound
// set-up `0x29A580` (`0x24C838`) 0x1FFF (Kamata#23: without it the depth stays 0 and every voice that sends to the reverb, the announcer's among them, is heard dry).
inline constexpr std::int32_t kTitleReverbDepth = 0x3FFF, kMenusReverbDepth = 0x1FFF;
inline void setScreenReverbDepth(ScreenSound& sound, std::int32_t depth) {
  constexpr std::int32_t kDepthsOnly = -1;
  for (std::int32_t half = 0; half < 2; ++half) sound.reverbDepth(half, depth, depth, kDepthsOnly);
}

}  // namespace kamata::host
