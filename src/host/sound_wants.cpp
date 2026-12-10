#include "host/sound_wants.h"

#include <algorithm>

#include "sim/sim_data.h"

namespace kamata::host {

static_assert(kWholeClipEntry == sim::kWholeEntry, "the host and the simulation mean the same by a whole-entry clip");

SoundWants soundWantsOf(const sim::SoundData& data) {
  SoundWants wants;
  wants.reverbModes = data.enabled;   // a run with no sound reads nothing for it
  if (!data.enabled) return wants;
  for (const sim::SoundGroup& group : data.groups) {
    const std::uint32_t bank = group.sample.bank;
    if (bank != 0 && std::find(wants.banks.begin(), wants.banks.end(), bank) == wants.banks.end()) wants.banks.push_back(bank);
  }
  for (const sim::ClipSource& clip : data.clips) wants.clips.push_back({clip.entry, clip.section});
  return wants;
}

}  // namespace kamata::host
