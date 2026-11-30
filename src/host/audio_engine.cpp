#include "host/audio_engine.h"

#include <utility>
#include <vector>


namespace kamata::host {

namespace {

// Each kind of command in its own counter.
struct CommandCounter {
  EngineCounts& counts;
  void operator()(const audio::StartVoice&) const { ++counts.startVoice; }
  void operator()(const audio::ChangeVoice&) const { ++counts.changeVoice; }
  void operator()(const audio::ReleaseVoice&) const { ++counts.releaseVoice; }
  void operator()(const audio::StopVoice&) const { ++counts.stopVoice; }
  void operator()(const audio::SetMasterVolume&) const { ++counts.master; }
  void operator()(const audio::SetVoiceReverb&) const { ++counts.voiceReverb; }
  void operator()(const audio::SetReverb&) const { ++counts.reverb; }
  void operator()(const audio::StartStream&) const { ++counts.startStream; }
  void operator()(const audio::StopStream&) const { ++counts.stopStream; }
  void operator()(const audio::SetStreamLevel&) const { ++counts.streamLevel; }
};

}  // namespace

AudioEngine::AudioEngine(SoundAssets assets) : assets_(std::move(assets)), mixer_(assets_.banks, &assets_.streams, audio::MixerOutput::Game) {}

std::span<const std::int16_t> AudioEngine::renderTick(std::span<const audio::Command> commands) {
  for (const audio::Command& command : commands) std::visit(CommandCounter{counts_}, command);
  const std::span<const std::int16_t> block = mixer_.render(commands, audio::kFramesPerTick);
  std::uint32_t sounding = 0;
  for (const audio::VoiceState state : mixer_.voiceStates()) sounding += state != audio::VoiceState::Off ? 1 : 0;
  if (sounding > counts_.mostVoices) counts_.mostVoices = sounding;
  for (const audio::StreamStatus& stream : mixer_.streamStates())
    if (stream.state == audio::StreamState::Playing) {
      ++counts_.blocksWithStream;
      break;
    }
  hash_.add(block);
  ++ticks_;
  return block;
}

void AudioEngine::silence() {
  std::vector<audio::Command> stops;
  stops.reserve(audio::kVoiceCount + audio::kStreamSlotCount);
  for (std::uint32_t voice = 0; voice < audio::kVoiceCount; ++voice) stops.emplace_back(audio::StopVoice{voice});
  for (std::uint32_t slot = 0; slot < audio::kStreamSlotCount; ++slot) stops.emplace_back(audio::StopStream{slot});
  mixer_.render(stops, audio::kFramesPerTick);
}

IgnoredCommands AudioEngine::ignored() const {
  const audio::Mixer::Ignored i = mixer_.ignored();
  return {i.badVoice, i.missingSample, i.badHalf, i.unknownPreset, i.badStream, i.missingStream, i.streamFailed};
}

}  // namespace kamata::host
