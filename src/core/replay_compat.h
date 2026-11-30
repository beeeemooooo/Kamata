#pragma once
// Whether the program running now can be expected to reproduce a recorded
// replay (docs/formats/REPLAY.md, section 5).
#include <cstdint>
#include <string>
#include <vector>

#include "core/replay.h"

namespace kamata::core {

// What the program running now brings to a replay.
struct RunIdentity {
  std::uint64_t maths_hash = 0;
  std::uint64_t disc_fingerprint = 0;
  std::uint64_t elf_fingerprint = 0;
};

// One line per reason the replay cannot be expected to reproduce on `now`;
// empty when it can. A fingerprint recorded as 0 is not compared. The seed and
// the settings hash are not compared either: they are inputs of the run, not
// properties of the machine, and the replay carries the ones it needs.
std::vector<std::string> replayMismatches(const ReplayHeader& recorded, const RunIdentity& now);

}  // namespace kamata::core
