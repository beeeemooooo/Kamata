#pragma once
// The table of sounds from id 8000 (`sim::SoundData::entries` and `clips`), as state 7 of the game's sound loader (`0x2998D0`) makes it: fifteen clips of the announcer and the
// effects, some fixed and some chosen by the loader's draws (`sim::SoundClipPicks`), each with its length from the executable's table of archive entries and its row of the
// executable's table of clips (`0x299820`). The place of a clip in the game's sound memory is not modelled: the entry's first word is the number of the clip in `clips`.
#include "assets/executable_image.h"
#include "core/status.h"
#include "load/sound_load.h"
#include "sim/sim_data.h"
#include "sim/sound_clip_picks.h"

namespace kamata::load {

// Fills `data.entries` (already sized, `sim::kSoundEntryCount` records) and `data.clips` for the race `request` names, with the choices `picks` made. Fails when the executable
// cannot give a table it reads.
core::Status makeClipTable(const assets::ExecutableImage& image, const SoundLoadRequest& request, const sim::SoundClipPicks& picks, sim::SoundData& data);

}  // namespace kamata::load
