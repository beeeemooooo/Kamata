#include "core/replay_compat.h"

#include "core/hash.h"

namespace kamata::core {

std::vector<std::string> replayMismatches(const ReplayHeader& recorded, const RunIdentity& now) {
  std::vector<std::string> reasons;
  const auto compare = [&](const char* what, std::uint64_t then, std::uint64_t current, bool zeroMeansUnrecorded) {
    if (zeroMeansUnrecorded && then == 0) return;
    if (then != current) reasons.push_back(std::string(what) + ": recorded " + toHex16(then) + ", now " + toHex16(current));
  };
  compare("maths layer", recorded.maths_hash, now.maths_hash, false);
  compare("disc tables", recorded.disc_fingerprint, now.disc_fingerprint, true);
  compare("ELF tables", recorded.elf_fingerprint, now.elf_fingerprint, true);
  return reasons;
}

}  // namespace kamata::core
