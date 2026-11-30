// The sound loader's draws (src/sim/sound_clip_picks.h): the generator is seeded with the frame word plus one and eight draws follow, each reduced to its number of results. The
// answers were worked out apart from the code, with the recurrence state * 0x41C64E6D + 0x3039 and the value's low 31 bits, for two frames: the one the oracle's r4 started its load
// at (2392: the draws that choose the clips the disc test checks against the oracle's memory) and frame 0.
#include <cstdint>
#include <cstdio>

#include "check.h"
#include "load/sound_load.h"
#include "sim/sound_clip_picks.h"

int g_failures = 0;

namespace {

using kamata::sim::SoundClipPicks;
using kamata::sim::drawSoundClipPicks;

void drawsInTheOriginalsOrder() {
  const SoundClipPicks r4 = drawSoundClipPicks(2392);
  const std::uint8_t expected[8] = {0, 1, 0, 1, 0, 1, 1, 1};
  for (std::size_t i = 0; i < 8; ++i) CHECK(r4.choice[i] == expected[i]);
  CHECK(r4.libraryState == 0xDE188A91u);

  const SoundClipPicks zero = drawSoundClipPicks(0);
  const std::uint8_t expectedZero[8] = {0, 0, 0, 1, 0, 0, 2, 0};
  for (std::size_t i = 0; i < 8; ++i) CHECK(zero.choice[i] == expectedZero[i]);
  CHECK(zero.libraryState == 0x9CFBAE39u);
}

void everyChoiceIsBelowItsNumberOfResults() {
  for (std::uint32_t frame = 0; frame < 2000; ++frame) {
    const SoundClipPicks picks = drawSoundClipPicks(frame);
    for (std::size_t i = 0; i < kamata::sim::kClipDrawCount; ++i) CHECK(picks.choice[i] < kamata::sim::kClipDrawResults[i]);
  }
}

// What the loader leaves, which a replay made from a tree starts from (D722): the eight draws of a race, the seed alone for the demo's mode (8).
void theStateTheLoadLeaves() {
  CHECK(kamata::load::libraryStateAfterLoad(kamata::core::RaceMode::GrandPrix, 2392) == 0xDE188A91u);
  CHECK(kamata::load::libraryStateAfterLoad(kamata::core::RaceMode::Demo, 2392) == 2393u);
}

}  // namespace

int main() {
  drawsInTheOriginalsOrder();
  everyChoiceIsBelowItsNumberOfResults();
  theStateTheLoadLeaves();
  if (g_failures != 0) std::printf("%d checks failed\n", g_failures);
  return g_failures == 0 ? 0 : 1;
}
