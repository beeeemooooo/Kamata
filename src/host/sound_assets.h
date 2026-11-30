#pragma once
// What the mixer plays from, loaded from the disc before a race (K4_PLAN decisions 8 and 10; docs/behaviour/audio-host.md 3): the decoded samples of the banks the race uses, the
// bytes of the streams it may start and of its clips, kept in memory so that the mixer, which must not block (audio/stream_source.h), never reads the disc. No SDL, no device, no simulation header.
#include <cstdint>
#include <map>
#include <memory>
#include <span>
#include <vector>

#include "assets/game_files.h"
#include "audio/bank_samples.h"
#include "audio/stream_source.h"
#include "core/outcome.h"
#include "host/sound_wants.h"
#include "host/stream_keys.h"

namespace kamata::host {

// A stream source over bytes held in memory: `open` decodes from the bytes it was given, with no copy; a key it was not given is not there (the mixer counts a missing stream).
class CachedStreams final : public audio::StreamSource {
 public:
  void add(std::uint32_t key, std::vector<std::uint8_t> bytes);
  bool has(std::uint32_t key) const { return entries_.count(key) != 0; }

  std::unique_ptr<audio::StreamFeed> open(std::uint32_t key, std::uint32_t channels) const override;

 private:
  std::map<std::uint32_t, std::shared_ptr<const std::vector<std::uint8_t>>> entries_;
};

struct SoundAssets {
  audio::BankSamples banks;
  CachedStreams streams;
};

// Reads and decodes what `wants` names from the game's archive. Fails, saying which entry, for one that cannot be read, a bank entry that has no samples or one the bank reader refuses, and
// a clip whose section the pack does not have.
core::Outcome<SoundAssets> loadSoundAssets(assets::GameFiles& game, const SoundWants& wants);

}  // namespace kamata::host
