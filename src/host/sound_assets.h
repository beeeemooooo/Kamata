#pragma once
// What the mixer plays from (docs/behaviour/audio-host.md 3; K4_PLAN decisions 8 and 10, amended 2026-12-04): the decoded samples of the banks the race uses and the bytes of its clips, kept in memory; the
// music streams are not held at all: a stream entry is read from the disc in pieces as the mixer's feed uses it (audio/stream_source.h), so any stream can start at any time. No SDL, no device, no simulation header.
#include <cstdint>
#include <map>
#include <memory>
#include <span>
#include <vector>

#include "assets/game_files.h"
#include "assets/sound/reverb_modes.h"
#include "audio/bank_samples.h"
#include "audio/stream_source.h"
#include "core/outcome.h"
#include "host/sound_wants.h"
#include "host/stream_keys.h"

namespace kamata::host {

// The mixer's stream source: a key it holds bytes for (a clip of the table of sounds, a test's made-up stream) decodes from those bytes with no copy; any other archive entry's key streams from the disc through
// the reader it was given (`streamFrom`), and a source with no reader has no such stream (the mixer counts a missing stream).
class MixerStreams final : public audio::StreamSource {
 public:
  MixerStreams() = default;
  // Movable only: the reader it holds owns a game that is not safe to share, so a copy would give two owners (two workers) one reader.
  MixerStreams(const MixerStreams&) = delete;
  MixerStreams& operator=(const MixerStreams&) = delete;
  MixerStreams(MixerStreams&&) = default;
  MixerStreams& operator=(MixerStreams&&) = default;

  void add(std::uint32_t key, std::vector<std::uint8_t> bytes);
  bool has(std::uint32_t key) const { return entries_.count(key) != 0; }
  // The disc's entries stream through `reader` from now on: one reader for each source, never shared (it is called on the rendering thread only).
  void streamFrom(std::shared_ptr<audio::StreamEntryReader> reader) { reader_ = std::move(reader); }
  // The package clips' keys (`streamKeyOfPackageClip`) are ranges of archive entry `entry`, read through the same reader (the menus' sound: the music player's DJ package).
  void streamPackageFrom(std::uint32_t entry) {
    packageEntry_ = entry;
    hasPackage_ = true;
  }
  // Bytes held in memory, for a test's check that no whole music entry is.
  std::size_t heldBytes() const;

  std::unique_ptr<audio::StreamFeed> open(std::uint32_t key, std::uint32_t channels) const override;

 private:
  std::map<std::uint32_t, std::shared_ptr<const std::vector<std::uint8_t>>> entries_;
  std::shared_ptr<audio::StreamEntryReader> reader_;
  std::uint32_t packageEntry_ = 0;
  bool hasPackage_ = false;
};

struct SoundAssets {
  audio::BankSamples banks;
  MixerStreams streams;
  assets::ReverbModes reverbModes;   // the driver's reverb modes; none for made-up assets, whose mixer then has no reverb (`AudioEngine`)
};

// The sound driver's reverb modes of the game's disc (RSPU2DRV.IRX read and parsed in one place, for the loader and for the tools). Fails, saying why, for a driver file that is missing or is not the release's.
core::Outcome<assets::ReverbModes> loadReverbModes(assets::GameFiles& game);

// Reads and decodes what `wants` names from the game's archive, and has the streams read from the disc `game` was opened from. Fails, saying which entry, for one that cannot be read, a bank entry that has no
// samples or one the bank reader refuses, a clip whose section the pack does not have, and (when the reverb modes are wanted) a sound driver file that is missing or is not the release's.
core::Outcome<SoundAssets> loadSoundAssets(assets::GameFiles& game, const SoundWants& wants);

}  // namespace kamata::host
