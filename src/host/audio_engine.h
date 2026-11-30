#pragma once
// The mixer as the host runs it (docs/behaviour/audio-host.md 4): the assets it plays from, the mixer, and the tick's one block of samples with the hash chained over every block.
// It knows the commands and nothing of the simulation (the adapter makes the commands, `RaceSound` joins the two), so the layering rule that only `sound_adapter` sees both holds.
// Single-threaded: the tick loop's thread renders. No SDL, no device, no clock.
#include <array>
#include <cstdint>
#include <span>

#include "audio/command.h"
#include "audio/mixer.h"
#include "audio/output_hash.h"
#include "audio/timing.h"
#include "host/sound_assets.h"

namespace kamata::host {

// What the mixer did nothing with, by cause (plain numbers: the mixer's own struct stays inside the engine).
struct IgnoredCommands {
  std::uint64_t badVoice = 0, missingSample = 0, badHalf = 0, unknownPreset = 0, badStream = 0, missingStream = 0, streamFailed = 0;
  std::uint64_t total() const { return badVoice + missingSample + badHalf + unknownPreset + badStream + missingStream + streamFailed; }
};

// What the engine was given and what it made of it, for the summary line of a run (plain numbers): the commands by kind, the most voices that sounded together in a block, and the blocks in which
// a stream slot played.
struct EngineCounts {
  std::uint64_t startVoice = 0, changeVoice = 0, releaseVoice = 0, stopVoice = 0, master = 0, voiceReverb = 0, reverb = 0, startStream = 0, stopStream = 0, streamLevel = 0;
  std::uint32_t mostVoices = 0;
  std::uint64_t blocksWithStream = 0;
};

class AudioEngine {
 public:
  explicit AudioEngine(SoundAssets assets);
  AudioEngine(const AudioEngine&) = delete;   // the mixer holds references to the assets
  AudioEngine& operator=(const AudioEngine&) = delete;

  // Applies `commands`, then renders the tick's `audio::kFramesPerTick` frames (stereo, interleaved); the span is valid until the next call. The block's hash joins the chain.
  std::span<const std::int16_t> renderTick(std::span<const audio::Command> commands);

  // Every voice and every stream slot stopped now, with no release (a race left by the pause menu: the simulation does not stop its sound, D1003). One block is rendered and not kept: it joins no hash, no tick count and no ring.
  void silence();

  // Adds a stream the mixer may be told to start from now on (the ending's music, read when the ending starts); on the thread that renders, between two ticks.
  void addStream(std::uint32_t key, std::vector<std::uint8_t> bytes) { assets_.streams.add(key, std::move(bytes)); }
  bool hasStream(std::uint32_t key) const { return assets_.streams.has(key); }

  std::array<audio::VoiceState, audio::kVoiceCount> voiceStates() const { return mixer_.voiceStates(); }
  std::array<audio::StreamStatus, audio::kStreamSlotCount> streamStates() const { return mixer_.streamStates(); }
  IgnoredCommands ignored() const;
  const EngineCounts& counts() const { return counts_; }
  std::uint64_t ticks() const { return ticks_; }
  // `audio::hashOutput` over the blocks so far, each seeded with the one before: the audio row of the determinism contract.
  std::uint64_t hash() const { return hash_.value(); }

 private:
  SoundAssets assets_;
  audio::Mixer mixer_;
  audio::OutputHashChain hash_;
  EngineCounts counts_;
  std::uint64_t ticks_ = 0;
};

}  // namespace kamata::host
