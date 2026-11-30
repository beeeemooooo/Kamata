#pragma once
// What a race's sound tables name, as the archive entries to hold in memory (docs/behaviour/audio-host.md 3): the banks the groups point into, the music the tick itself starts, and the
// clips of the table of sounds. The one place that reads `SoundData` for the assets. The header holds plain data and a forward declaration (so `sound_assets`, the audio side, which reads
// what this names, includes it and reaches no simulation header); the .cpp reads the simulation's table and sees no audio type.
#include <cstdint>
#include <vector>

namespace kamata::sim {
struct SoundData;
struct RaceConfig;
}

namespace kamata::host {

// Where a clip lies: an archive entry and, when the entry is a pack of clips, the section that is the clip (`kWholeClipEntry` when the entry is the clip).
inline constexpr std::uint32_t kWholeClipEntry = 0xFFFFFFFFu;
struct ClipPlace {
  std::uint32_t entry = 0;
  std::uint32_t section = kWholeClipEntry;
};

// The archive entries a race wants in memory: sound banks (decoded to samples), streams (kept as bytes, decoded block by block as they play) and clips, in the order of the race's table
// (`SoundData::clips`: clip `n` is the key `streamKeyOfClip(n)`).
struct SoundWants {
  std::vector<std::uint32_t> banks;
  std::vector<std::uint32_t> streams;
  std::vector<ClipPlace> clips;
};

// The banks of every group in use (a group whose sample names a bank other than the archive's first entry; the unused records are zero), each once, in order; the streams the simulation starts
// by itself in a race (the flyover's cue: the tick calls it with `sim::kIntroCue`, archive entry `id - 1`; the course's music the set-up starts, and the race's track the flow swaps to, for a race below the demo's mode; the cinematic's music is `flowMusicWants`, `flow_music.*`; the rest of the screens' is K8's); the clips in the order of `data.clips`.
// Nothing for a run with no sound.
SoundWants soundWantsOf(const sim::SoundData& data, const sim::RaceConfig& config);

}  // namespace kamata::host
