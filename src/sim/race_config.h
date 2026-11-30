#pragma once
// What a race is started with (docs/behaviour/setup-and-seed.md 2.2, 9.5 and 11.3): the words of the game's hub that no function of the set-up writes,
// because the menu and the loader do (the mode, the course, the class, the laps, the line-up's first count, the choices of the players), and the start of the
// C library's random numbers. `sim::setup` (setup.h) turns it, the data (`SimData`) and a seed into a state. For a demo race the values come from a script;
// in a test from the oracle's snapshot (tests/v1/sim_image.h `loadRaceConfig`). The roles of the hub's words are assumed (setup-and-seed.md 11.3); the names
// say what the code does with the word.
#include <array>
#include <cstdint>

#include "core/race_mode.h"
#include "sim/race.h"

namespace kamata::sim {

struct RaceConfig {
  core::RaceMode mode = core::RaceMode::GrandPrix;  // hub +0
  std::int32_t difficulty = 0;        // hub +8, the difficulty option: picks the slipstream strength of the race (0, 1 or other)
  std::int32_t classWord = 0;               // hub +0xC: the class the menu chose; its meaning depends on the mode (the Grand Prix's class, the duel's opponent: isBattleRoyal)
  std::uint32_t reverse = 0;         // hub +0x10: nonzero when the course runs in reverse
  std::uint32_t surfaceWord = 0;            // hub +0x18: the course group (`load::RaceSelection::group` is the same word)
  std::int32_t courseSub = 0;               // hub +0x1C: the course within the group (`load::RaceSelection::courseSub` is the same word); 2, the lit course, turns every car's lamps on
  std::int32_t lapThreshold = 0;            // hub +0x2C
  std::int32_t carCount = 0;                // hub +0x34 as the menu leaves it: the line-up reads it for some modes (a count of 100 or more is reduced by 100)
  std::uint32_t rampWord = 0;               // hub +0x364
  std::uint32_t rubberBandSwitch = 0;       // hub +0x368
  std::uint32_t checkpointRace = 0;         // hub +0x14: nonzero in a checkpoint race (the rules, K3 S2; zero in both recordings)
  std::array<std::int32_t, 3> bestSections{kNoSectionTime, kNoSectionTime, kNoSectionTime};  // world +0x868..+0x870: the three section times to beat that 0x27FCD8 copies from the stored record (the time attack's); `kNoSectionTime` where it keeps its start value
  std::int32_t bestLap = 0;                 // world +0x864: the best lap's time (ms) the front end keeps as a record; the rules' start value
  std::int32_t trackChoice = 0;              // world +0xA44 (0x1DC0B74, the copy 0x213D58 makes of the menu's word at 0x1DC0040): the race's track, the stream id minus 6 (-1: none); the flow starts it at the race's start
  std::uint32_t libraryRandom = 0;          // the state of the C library's `rand` when the race starts (setup-and-seed.md 7.7)
};

}  // namespace kamata::sim
