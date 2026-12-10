#pragma once
// What a race's sound tables name, as the archive entries to hold in memory (docs/behaviour/audio-host.md 3): the banks the groups point into and the clips of the table of sounds. The one place that
// reads `SoundData` for the assets. The header holds plain data and a forward declaration (so `sound_assets`, the audio side, which reads what this names, includes it and reaches no simulation header);
// the .cpp reads the simulation's table and sees no audio type.
#include <cstdint>
#include <vector>

namespace kamata::sim {
struct SoundData;
}

namespace kamata::host {

// Where a clip lies: an archive entry and, when the entry is a pack of clips, the section that is the clip (`kWholeClipEntry` when the entry is the clip).
inline constexpr std::uint32_t kWholeClipEntry = 0xFFFFFFFFu;
struct ClipPlace {
  std::uint32_t entry = 0;
  std::uint32_t section = kWholeClipEntry;
};

// The archive entries a race wants in memory: sound banks (decoded to samples) and clips, in the order of the race's table (`SoundData::clips`: clip `n` is the key `streamKeyOfClip(n)`). The music streams are
// not here: any stream entry can start at any time and is read from the disc as it plays (2026-12-04, `MixerStreams`).
// `clipPackage`: the archive entry whose ranges the package clips' keys name (the menus' sound: the music player's DJ package), `kNoClipPackage` for a race.
inline constexpr std::uint32_t kNoClipPackage = 0xFFFFFFFFu;
struct SoundWants {
  std::vector<std::uint32_t> banks;
  std::vector<ClipPlace> clips;
  std::uint32_t clipPackage = kNoClipPackage;
  // The sound driver's reverb modes (RSPU2DRV.IRX, docs/formats/SOUND_DRIVER.md): wanted by default, by every load that plays sound; a test with made-up files opts out. Without them the mixer has
  // no reverb and reports every depth it is given.
  bool reverbModes = true;
};

// The banks of every group in use (a group whose sample names a bank other than the archive's first entry; the unused records are zero), each once, in order; the clips in the order of `data.clips`.
// Nothing for a run with no sound.
SoundWants soundWantsOf(const sim::SoundData& data);

}  // namespace kamata::host
