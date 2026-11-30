#include "host/sound_wants.h"

#include <algorithm>

#include "sim/intro_stage.h"
#include "sim/race.h"
#include "sim/race_music_ids.h"
#include "sim/sim_data.h"

namespace kamata::host {

static_assert(kWholeClipEntry == sim::kWholeEntry, "the host and the simulation mean the same by a whole-entry clip");

SoundWants soundWantsOf(const sim::SoundData& data, const sim::RaceConfig& config) {
  SoundWants wants;
  if (!data.enabled) return wants;
  for (const sim::SoundGroup& group : data.groups) {
    const std::uint32_t bank = group.sample.bank;
    if (bank != 0 && std::find(wants.banks.begin(), wants.banks.end(), bank) == wants.banks.end()) wants.banks.push_back(bank);
  }
  const auto cue = static_cast<std::size_t>(sim::kIntroCue - 1);
  if (cue < data.streams.size()) wants.streams.push_back(static_cast<std::uint32_t>(cue));
  {   // the music of a race and of its replay, or the demo's (a stream id is the archive entry plus one; 0: none)
    const sim::RaceMusicIds music = sim::raceMusicIds(config);
    for (const std::int32_t id : {music.course, music.track, music.replayWin, music.replayTrack, music.demo}) {
      const auto entry = static_cast<std::size_t>(id - 1);
      if (id > 0 && entry < data.streams.size() && std::find(wants.streams.begin(), wants.streams.end(), entry) == wants.streams.end()) wants.streams.push_back(static_cast<std::uint32_t>(entry));
    }
  }
  for (const sim::ClipSource& clip : data.clips) wants.clips.push_back({clip.entry, clip.section});
  return wants;
}

}  // namespace kamata::host
