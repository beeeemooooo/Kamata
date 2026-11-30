// The reverb of src/audio (docs/behaviour/audio-mixer.md 8): the engine's impulse response is deterministic and dies away, a room is picked by the preset number, the depth and the
// send decide whether it is heard, and each half of the voices has its own. Made-up samples only.
#include <cstdint>
#include <cstdio>
#include <map>
#include <vector>

#include "assets/sound/sound_sample.h"
#include "audio/command.h"
#include "audio/mixer.h"
#include "audio/output_hash.h"
#include "audio/reverb.h"
#include "check.h"
#include "core/hash.h"

using namespace kamata;
using namespace kamata::audio;

int g_failures = 0;

namespace {

class OneSample final : public SampleSource {
 public:
  explicit OneSample(std::vector<std::int16_t> frames) { sample_.frames = std::move(frames); }
  const assets::SoundSample* find(core::SampleRef ref) const override { return ref.bank == 1 && ref.sample == 0 ? &sample_ : nullptr; }

 private:
  assets::SoundSample sample_;
};

StartVoice start(std::uint32_t voice, bool send) {
  StartVoice command;
  command.voice = voice;
  command.sample = core::SampleRef{1, 0};
  command.pitch = PitchRatio{0x1000};
  command.left = kFullLevel;
  command.right = kFullLevel;
  command.envelope.sustainLevel = 15;
  command.reverbSend = send;
  return command;
}

std::vector<std::int32_t> impulseResponse(const Room& room, std::uint32_t frames) {
  Reverb reverb;
  reverb.setRoom(room);
  std::vector<std::int32_t> out;
  for (std::uint32_t f = 0; f < frames; ++f) {
    std::int32_t l = 0;
    std::int32_t r = 0;
    reverb.process(f == 0 ? 20000 : 0, f == 0 ? 20000 : 0, l, r);
    out.push_back(l);
    out.push_back(r);
  }
  return out;
}

std::int64_t energy(const std::vector<std::int32_t>& response, std::uint32_t fromFrame, std::uint32_t toFrame) {
  std::int64_t sum = 0;
  for (std::uint32_t i = 2 * fromFrame; i < 2 * toFrame; ++i) sum += static_cast<std::int64_t>(response[i]) * response[i] / 16;
  return sum;
}

void theImpulseResponseIsDeterministicAndDecays() {
  for (std::uint32_t preset = 0; preset < kRoomCount; ++preset) {
    const RoomChoice choice = roomOfPreset(preset);
    const Room& room = choice.room;
    CHECK(choice.known);
    const auto a = impulseResponse(room, 48000);
    const auto b = impulseResponse(room, 48000);
    CHECK(a == b);
    // Eighth-of-a-second windows: the energy of the second is below the first, and the fourth's below the second's.
    const std::int64_t first = energy(a, 0, 6000);
    const std::int64_t second = energy(a, 6000, 12000);
    const std::int64_t fourth = energy(a, 18000, 24000);
    CHECK(first > 0 && second > 0);
    CHECK(second < first);
    CHECK(fourth < second);
  }
}

void aLongerRoomRingsLonger() {
  const auto small = impulseResponse(roomOfPreset(0).room, 48000);
  const auto large = impulseResponse(roomOfPreset(7).room, 48000);
  CHECK(energy(large, 24000, 48000) > energy(small, 24000, 48000));
  // The pre-delay holds the first echo back: nothing before it, in the room that has one.
  const Room& hall = roomOfPreset(3).room;
  const auto response = impulseResponse(hall, 4000);
  for (std::uint32_t f = 0; f < hall.preDelay; ++f) CHECK(response[2 * f] == 0 && response[2 * f + 1] == 0);
}

void anUnknownPresetTakesTheFirstRoomAndIsNotKnown() {
  const RoomChoice unknown = roomOfPreset(99);
  const RoomChoice first = roomOfPreset(0);
  CHECK(!unknown.known && first.known && &unknown.room == &first.room);
}

void aRoomOutsideItsRangesIsClamped() {
  // A feedback of 32,767 (or more) would not die away and one below 0 would invert the loop: both are held inside the ranges, so the tail still falls.
  Room wild;
  wild.size = 9999;
  wild.feedback = 32767;
  wild.damping = -5;
  wild.preDelay = 60000;
  const auto response = impulseResponse(wild, 96000);
  CHECK(energy(response, 72000, 96000) < energy(response, 0, 24000));
}

std::vector<std::int32_t> renderLeft(Mixer& mixer, const std::vector<Command>& commands, std::uint32_t frames) {
  const auto out = mixer.render(commands, frames);
  std::vector<std::int32_t> left;
  for (std::size_t i = 0; i < out.size(); i += 2) left.push_back(out[i]);
  return left;
}

bool allZeroAfter(const std::vector<std::int32_t>& v, std::size_t from) {
  for (std::size_t i = from; i < v.size(); ++i) {
    if (v[i] != 0) return false;
  }
  return true;
}

void aSendAndADepthMakeATail() {
  const OneSample source({10000});
  Mixer wet(source, nullptr, MixerOutput::Flat);
  const auto heard = renderLeft(wet, {start(0, true), SetReverb{3, kFullLevel, kFullLevel, 0}}, 6000);
  CHECK(heard[0] == 10000);
  CHECK(!allZeroAfter(heard, 1));
}

void zeroDepthOrNoSendIsDryOnly() {
  const OneSample source({10000});
  Mixer noDepth(source, nullptr, MixerOutput::Flat);
  CHECK(allZeroAfter(renderLeft(noDepth, {start(0, true), SetReverb{3, 0, 0, 0}}, 6000), 1));
  Mixer noSend(source, nullptr, MixerOutput::Flat);
  CHECK(allZeroAfter(renderLeft(noSend, {start(0, false), SetReverb{3, kFullLevel, kFullLevel, 0}}, 6000), 1));
  // A send switched off by its own command is the same, and one switched on by it is heard.
  Mixer switched(source, nullptr, MixerOutput::Flat);
  CHECK(allZeroAfter(renderLeft(switched, {SetVoiceReverb{0, true}, SetVoiceReverb{0, false}, start(0, false), SetReverb{3, kFullLevel, kFullLevel, 0}}, 6000), 1));
  Mixer on(source, nullptr, MixerOutput::Flat);
  CHECK(!allZeroAfter(renderLeft(on, {start(0, false), SetVoiceReverb{0, true}, SetReverb{3, kFullLevel, kFullLevel, 0}}, 6000), 1));
}

void eachHalfHasItsOwnReverb() {
  const OneSample source({10000});
  // Voice 30 is in the second half: a reverb on the first half alone does not touch it, and the second half's does.
  Mixer first(source, nullptr, MixerOutput::Flat);
  CHECK(allZeroAfter(renderLeft(first, {start(30, true), SetReverb{3, kFullLevel, kFullLevel, 0}}, 6000), 1));
  Mixer second(source, nullptr, MixerOutput::Flat);
  CHECK(!allZeroAfter(renderLeft(second, {start(30, true), SetReverb{3, kFullLevel, kFullLevel, 1}}, 6000), 1));
  // The depth is per side: a right depth of 0 leaves the right silent.
  Mixer sided(source, nullptr, MixerOutput::Flat);
  const auto out = sided.render(std::vector<Command>{start(0, true), SetReverb{3, kFullLevel, 0, 0}}, 6000);
  bool rightTail = false;
  bool leftTail = false;
  for (std::size_t f = 1; f < 6000; ++f) {
    leftTail = leftTail || out[2 * f] != 0;
    rightTail = rightTail || out[2 * f + 1] != 0;
  }
  CHECK(leftTail && !rightTail);
}

void presetsAreCountedAndTheSameRoomKeepsItsTail() {
  const OneSample source({10000});
  Mixer mixer(source, nullptr, MixerOutput::Flat);
  mixer.render(std::vector<Command>{SetReverb{99, 100, 100, 0}, SetReverb{1, 100, 100, 5}}, 1);
  CHECK(mixer.ignored().unknownPreset == 1 && mixer.ignored().badHalf == 1);
  // Setting the room that is set again changes only the depth: the tail goes on.
  Mixer a(source, nullptr, MixerOutput::Flat);
  Mixer b(source, nullptr, MixerOutput::Flat);
  const auto first = renderLeft(a, {start(0, true), SetReverb{2, kFullLevel, kFullLevel, 0}}, 3000);
  const auto second = renderLeft(b, {start(0, true), SetReverb{2, kFullLevel, kFullLevel, 0}}, 1500);
  const auto rest = renderLeft(b, {SetReverb{2, kFullLevel, kFullLevel, 0}}, 1500);
  CHECK(std::vector<std::int32_t>(first.begin() + 1500, first.end()) == rest && second.size() == 1500);
}

void theMixedOutputHashIsStable() {
  const OneSample source({10000, -5000, 7000, 0, 3000});
  const auto run = [&source] {
    Mixer mixer(source, nullptr, MixerOutput::Flat);
    std::uint64_t hash = core::kFnvOffset;
    for (int tick = 0; tick < 6; ++tick) {
      std::vector<Command> commands;
      if (tick == 0) commands = {SetReverb{4, 0x2000, 0x1800, 0}, start(1, true), start(30, true), SetReverb{2, 0x1000, 0x1000, 1}};
      if (tick == 3) commands = {start(1, true)};
      hash = hashOutput(mixer.render(commands, 800), hash);
    }
    return hash;
  };
  CHECK(run() == run());
  // A literal, so every compiler and the sanitiser check the same number (this made-up script of commands has no other reference): FNV-1a 64 of the mixed samples.
  CHECK(run() == 0x6292EAE9AAAD531Bull);
}

}  // namespace

int main() {
  theImpulseResponseIsDeterministicAndDecays();
  aLongerRoomRingsLonger();
  anUnknownPresetTakesTheFirstRoomAndIsNotKnown();
  aRoomOutsideItsRangesIsClamped();
  aSendAndADepthMakeATail();
  zeroDepthOrNoSendIsDryOnly();
  eachHalfHasItsOwnReverb();
  presetsAreCountedAndTheSameRoomKeepsItsTail();
  theMixedOutputHashIsStable();
  if (g_failures != 0) {
    std::printf("%d check(s) failed\n", g_failures);
    return 1;
  }
  std::printf("audio reverb: all checks passed\n");
  return 0;
}
