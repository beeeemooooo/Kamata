#include "audio/mixer.h"

#include <algorithm>
#include <limits>
#include <variant>

#include "audio/play_cursor.h"

namespace kamata::audio {

Mixer::Mixer(const SampleSource& source, const StreamSource* streams, MixerOutput output, const assets::ReverbModes* reverbModes)
    : voices_(source), streams_(streams), reverbs_(reverbModes) {
  if (output == MixerOutput::Game) stage_.emplace();
}

Mixer::Ignored Mixer::ignored() const {
  Ignored result = ignored_;
  result.streamFailed = streams_.failures();
  return result;
}

void Mixer::apply(const Command& command) {
  std::visit([this](const auto& c) { apply(c); }, command);
}

bool Mixer::counted(VoiceBank::Result result) {
  switch (result) {
    case VoiceBank::Result::Done: return true;
    case VoiceBank::Result::BadVoice: ++ignored_.badVoice; break;
    case VoiceBank::Result::MissingSample: ++ignored_.missingSample; break;
  }
  return false;
}

void Mixer::apply(const StartVoice& c) {
  if (counted(voices_.start(c)) && c.reverbSend) reverbs_.use(c.voice / kVoicesPerHalf);
}

void Mixer::apply(const ChangeVoice& c) { counted(voices_.change(c)); }

void Mixer::apply(const ReleaseVoice& c) { counted(voices_.release(c)); }

void Mixer::apply(const StopVoice& c) { counted(voices_.stop(c)); }

void Mixer::apply(const SetMasterVolume& c) {
  masterLeft_ = clampLevel(c.left);
  masterRight_ = clampLevel(c.right);
}

void Mixer::apply(const SetVoiceReverb& c) {
  if (counted(voices_.setSend(c)) && c.on) reverbs_.use(c.voice / kVoicesPerHalf);
}

void Mixer::apply(const SetReverb& c) {
  switch (reverbs_.configure(c)) {
    case ReverbBus::Setting::Applied: break;
    case ReverbBus::Setting::BadHalf: ++ignored_.badHalf; break;
    case ReverbBus::Setting::UnknownMode: ++ignored_.unknownMode; break;
  }
}

void Mixer::apply(const StartStream& c) {
  switch (streams_.start(c)) {
    case StreamPlayer::StartResult::Started:
      if (c.reverbSend) reverbs_.use(kStreamHalf);
      break;
    case StreamPlayer::StartResult::BadSlot:
    case StreamPlayer::StartResult::BadChannels: ++ignored_.badStream; break;
    case StreamPlayer::StartResult::Missing: ++ignored_.missingStream; break;
  }
}

void Mixer::apply(const StopStream& c) {
  if (!streams_.stop(c.slot)) ++ignored_.badStream;
}

void Mixer::apply(const SetStreamLevel& c) {
  if (!streams_.setLevel(c.slot, c.left, c.right)) ++ignored_.badStream;
}

void Mixer::apply(const SetStreamPair& c) {
  if (!streams_.setPair(c.slot, c.pair)) ++ignored_.badStream;
}

void Mixer::apply(std::span<const Command> commands) {
  for (const Command& command : commands) apply(command);
}

std::span<const std::int16_t> Mixer::render(std::span<const Command> commands, std::uint32_t frames) {
  apply(commands);

  busLeft_.assign(frames, 0);
  busRight_.assign(frames, 0);
  reverbs_.begin(frames);
  const StereoBus dry{busLeft_, busRight_};
  std::array<MixTarget, kHalfCount> targets;
  for (std::uint32_t half = 0; half < kHalfCount; ++half) targets[half] = MixTarget{dry, reverbs_.send(half)};
  voices_.mix(frames, targets);
  streams_.mix(frames, targets[kStreamHalf]);  // the streams' voices are in the second half (behaviour 9.1)
  reverbs_.addReturn(frames, dry);

  constexpr std::int32_t kMin = std::numeric_limits<std::int16_t>::min();
  constexpr std::int32_t kMax = std::numeric_limits<std::int16_t>::max();
  output_.resize(static_cast<std::size_t>(frames) * 2);
  for (std::uint32_t f = 0; f < frames; ++f) {
    std::int32_t left = scaleLevel(busLeft_[f], masterLeft_), right = scaleLevel(busRight_[f], masterRight_);
    if (stage_) stage_->process(left, right);
    output_[2 * f] = static_cast<std::int16_t>(std::clamp(left, kMin, kMax));
    output_[2 * f + 1] = static_cast<std::int16_t>(std::clamp(right, kMin, kMax));
  }
  return output_;
}

}  // namespace kamata::audio
