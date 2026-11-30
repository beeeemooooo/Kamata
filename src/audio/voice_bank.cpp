#include "audio/voice_bank.h"

#include <vector>

namespace kamata::audio {

VoiceBank::VoiceBank(const SampleSource& source) : source_(source) {}

VoiceBank::Result VoiceBank::start(const StartVoice& c) {
  if (c.voice >= kVoiceCount) return Result::BadVoice;
  Voice& voice = voices_[c.voice];
  const assets::SoundSample* sample = source_.find(c.sample);
  voice.state = VoiceState::Off;  // a start whose sample is missing silences the voice (behaviour 1)
  if (sample == nullptr) return Result::MissingSample;
  voice.send = c.reverbSend;
  voice.sample = sample;
  voice.cursor = PlayCursor{0, pitchRatio(c.pitch)};
  voice.left = clampLevel(c.left);
  voice.right = clampLevel(c.right);
  voice.envelope.start(c.envelope);
  voice.state = VoiceState::Sounding;
  return Result::Done;
}

VoiceBank::Result VoiceBank::change(const ChangeVoice& c) {
  if (c.voice >= kVoiceCount) return Result::BadVoice;
  Voice& voice = voices_[c.voice];
  if (voice.state == VoiceState::Off) return Result::Done;
  if (c.pitch) voice.cursor.pitch = pitchRatio(*c.pitch);
  if (c.left) voice.left = clampLevel(*c.left);
  if (c.right) voice.right = clampLevel(*c.right);
  return Result::Done;
}

VoiceBank::Result VoiceBank::release(const ReleaseVoice& c) {
  if (c.voice >= kVoiceCount) return Result::BadVoice;
  Voice& voice = voices_[c.voice];
  if (voice.state == VoiceState::Off) return Result::Done;
  voice.envelope.release();
  voice.state = voice.envelope.done() ? VoiceState::Off : VoiceState::Releasing;
  return Result::Done;
}

VoiceBank::Result VoiceBank::stop(const StopVoice& c) {
  if (c.voice >= kVoiceCount) return Result::BadVoice;
  voices_[c.voice].state = VoiceState::Off;
  return Result::Done;
}

VoiceBank::Result VoiceBank::setSend(const SetVoiceReverb& c) {
  if (c.voice >= kVoiceCount) return Result::BadVoice;
  voices_[c.voice].send = c.on;
  return Result::Done;
}

// docs/behaviour/audio-mixer.md 3.
void VoiceBank::addVoice(Voice& voice, std::uint32_t frames, const MixTarget& target) {
  const std::vector<std::int16_t>& pcm = voice.sample->frames;
  const std::uint64_t count = pcm.size();
  const bool looped = voice.sample->loopStart.has_value() && *voice.sample->loopStart < count;
  const std::uint64_t loopStart = looped ? *voice.sample->loopStart : 0;
  for (std::uint32_t f = 0; f < frames && voice.state != VoiceState::Off; ++f) {
    const std::uint64_t index = voice.cursor.index();
    if (index >= count) {
      voice.state = VoiceState::Off;
      break;
    }
    const std::int32_t first = pcm[index];
    std::int32_t second = 0;  // the frame after the last of a sample that plays once is silence
    if (index + 1 < count) second = pcm[index + 1];
    else if (looped) second = pcm[loopStart];
    const std::int32_t interpolated = lerp(first, second, voice.cursor.fraction());

    const std::int32_t level = static_cast<std::int32_t>(static_cast<std::int64_t>(interpolated) * voice.envelope.advance() / kEnvelopeFull);
    target.add(f, scaleLevel(level, voice.left), scaleLevel(level, voice.right), voice.send);

    voice.cursor.advance();
    if (voice.cursor.index() >= count) {
      if (looped) voice.cursor.wrap(count, loopStart);
      else voice.state = VoiceState::Off;
    }
    if (voice.envelope.done()) voice.state = VoiceState::Off;
  }
}

void VoiceBank::mix(std::uint32_t frames, const std::array<MixTarget, kHalfCount>& targets) {
  for (std::uint32_t i = 0; i < kVoiceCount; ++i) {
    if (voices_[i].state != VoiceState::Off) addVoice(voices_[i], frames, targets[i / kVoicesPerHalf]);
  }
}

std::array<VoiceState, kVoiceCount> VoiceBank::states() const {
  std::array<VoiceState, kVoiceCount> states{};
  for (std::uint32_t i = 0; i < kVoiceCount; ++i) states[i] = voices_[i].state;
  return states;
}

}  // namespace kamata::audio
