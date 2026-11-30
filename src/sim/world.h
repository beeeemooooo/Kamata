#pragma once
// The world of a call (docs/behaviour/simstate.md 7.6): the words a stage reads that are neither the car's nor the game's constants, and the two constants
// that several stages read (the length of a tick and the divisor of the per-tick car draws: copied here from `GameConstants` so that no stage's constants carry
// their own copy). The rest are the race's words that change in play (the
// mode, the state, the frame counter, the lap threshold, the leader, the course's direction and surface words, the slipstream and the rubber band) and the
// course's sizes. A binder builds one from the state and the data at each call (`BoundTree::world()`), so that a word a stage reads is the state's at that
// call; `GameConstants` holds the constants of the data section only, and nothing patches a copy of it.
#include <cstdint>

#include "core/race_mode.h"

namespace kamata::sim {

struct World {
  float timeStep = 0;                 // the length of a tick
  float carDrawDivisor = 0;           // the divisor of the per-tick car draws (65536; gp - 0x7A5C: lane plan, rev band, swerve, wheels on the ground)
  std::int32_t gameMode = 0;          // the race's mode words: 2 or 3 while racing
  std::int32_t courseSub = 0;
  std::int32_t frameCounter = 0;
  std::int32_t worldCount = 0;
  core::RaceMode raceMode = core::RaceMode::GrandPrix;
  std::int32_t lapThreshold = 0;
  std::uint32_t leader = 0;           // the ref of the first player's car (the first word of the race's list of players); 0 when the race has none
  std::uint32_t surfaceWord = 0;      // the course's surface word
  std::uint32_t reverse = 0;   // the course's direction word: nonzero when the course runs reverse
  float slipstreamStrength = 0;
  bool rubberBand = false;            // the course's switch for the catch-up boost
  std::int32_t nodeCount = 0;         // the course's nodes (and so its segments and lanes)
  std::int32_t ring = 0;              // the ring the track keys lap in

  [[nodiscard]] bool isReverse() const { return reverse != 0; }
};

}  // namespace kamata::sim
