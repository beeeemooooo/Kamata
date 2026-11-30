#pragma once
// V4's comparison of the cars' sound with the oracle (docs/K4_PLAN.md 3.5, docs/formats/ORACLE_SOUND.md 6.6): in every tick the trace holds the memory the cars' sound (0x29F990)
// read at its entry (a kind 8 record), what it wrote before its call of the flush (the kind 11 record) and the flush's own entry state (kind 8, which holds the voice block as the
// cars' sound left it). The simulation's `stepCarSoundTick` is run from the entry state (made by the same loader V0 and V1 use, over the memory the record holds and nothing else) and
// its state is stored back over copies of that memory filled with two different bytes (once as loaded, once after the step); a byte of the exit record or of the flush's entry that the
// entry held or the step changed is compared with what the store put there, and any other (not captured at the entry and not touched) is counted and not compared. So a byte the game changed that the port does not
// model, or the port changed and the game did not, shows as a difference at its address.
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "oracle_import/oracle_sound.h"
#include "sim/sim_data.h"

namespace kamata::v4 {

struct CarsReplayResult {
  std::uint32_t windows = 0;              // the ticks with an entry of 0x29F990, its exit and the flush's entry, replayed
  std::uint32_t windowsOutsideRace = 0;   // ticks the update tree was not called in (the game's loading and menus: the simulation does not run the cars' sound there), not replayed
  std::uint32_t windowsWithCars = 0;      // ... in which a car sounds (a car's `active` byte is set)
  std::uint32_t differingWindows = 0;
  std::uint32_t refusedByPort = 0;        // a window the port refused (a fault)
  std::uint32_t loaderNotes = 0;          // entries for which the state loader reported something
  std::uint64_t bytesCompared = 0;        // bytes of the exit and flush records a store touched or the entry holds
  std::uint64_t bytesNotCompared = 0;     // bytes neither the entry holds nor a store touched
  std::uint64_t bytesChangedByPort = 0;   // compared bytes the step changed
  std::uint64_t bytesChangedByGame = 0;   // compared bytes that differ from the entry's (what the game wrote that the port must write too)
  std::map<std::uint32_t, std::set<std::uint8_t>> valuesExit, valuesFlush;  // for each address no window compared in some window: the values the oracle held there across those windows
  std::set<std::uint32_t> uncomparedExit, uncomparedFlush;  // the addresses of the exit record and of the flush's entry that no window compared (the exit record holds only what the closure wrote)
  std::map<std::string, std::uint64_t> differencesByPlace;  // the bytes that differ, by the place the address belongs to
  std::map<std::string, std::uint32_t> firstTickByPlace;
  std::vector<std::string> differences;   // the first ones, with the tick, the address and both values
  std::vector<std::string> notes;         // the first refusals and loader notes
  std::uint32_t constantsCaptured = 0, constantsDiffering = 0;  // the words of `CarSoundData` the trace captured, and those the loader's value differs from
  std::vector<std::string> constantDifferences;
  std::string error;
};

// `real` is the sound loader's data for the race the trace holds (the engines' banks, the rows, the constants, the pan weights). The window counts as the trace's tick `counter`.
// `mutate`, when true, flips one bit of the first car's position in the first window with a car that sounds (the negative control).
CarsReplayResult replayCarsOnTrace(const oracle_import::OracleSoundTrace& trace, const sim::SoundData& real, bool mutate);

}  // namespace kamata::v4
