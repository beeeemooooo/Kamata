// The kernels of starting a sound on a voice (sound_start.h) and of the game's sound requests (sound_request.h): the pitch, the fields of the
// started voice, the handle words, the route of a sound id, the dispatch of a queued request and the start of a request. Hand-worked values and the
// branches; the comparison with the game's own code is the V0 test.
#include <cstdint>
#include <cstdio>

#include "assets/sound/sound_envelope.h"
#include "check.h"
#include "sim/sound_request.h"
#include "sim/sound_start.h"

using namespace kamata::sim;

int g_failures = 0;

namespace {

void testPitch() {
  int draws = 0;
  const auto draw = [&draws](std::uint32_t value) { return [&draws, value]() { ++draws; return value; }; };
  SoundGroup group{};
  group.basePitch = 0x3000;
  // no spread: the base when none is given (no draw taken), the given pitch otherwise
  CHECK(startPitch(kNoGivenPitch, group, draw(7)) == 0x3000 && draws == 0);
  CHECK(startPitch(0x5000, group, draw(7)) == 0x5000);
  // a spread of 5: the draw modulo 10, less 5, times 12 (7: +24, 3: -24)
  group.pitchSpread = 5;
  CHECK(startPitch(kNoGivenPitch, group, draw(7)) == 0x3000 + 24 && draws == 1);
  CHECK(startPitch(kNoGivenPitch, group, draw(3)) == 0x3000 - 24);
  CHECK(startPitch(kNoGivenPitch, group, draw(0x7FFFFFFF)) == 0x3000 + ((0x7FFFFFFF % 10) - 5) * 12);
  // kept between 0 and 0x7F00
  CHECK(startPitch(0x7F00, group, draw(9)) == 0x7F00 && startPitch(0x7EFF, group, draw(9)) == 0x7F00);
  CHECK(startPitch(5, group, draw(0)) == 0);
  CHECK(startPitch(-5, SoundGroup{}, draw(0)) == 0 && startPitch(0x12345, SoundGroup{}, draw(0)) == 0x7F00);
}

void testStartedVoice() {
  SoundGroup group{};
  group.baseNote = 0x11;
  const kamata::core::SampleRef groupSample{0x2222, 0x2222};
  group.sample = groupSample;
  group.envelope = kamata::assets::decodeEnvelopeWords(0x33, 0x44);
  group.basePitch = 100;
  NewSound sound{};
  sound.group = 3;
  sound.givenPitch = kNoGivenPitch;
  sound.volume = 0x12345;
  sound.pan = 0x1FFFF;
  sound.flag = 0xABCD;
  sound.voice = 26;
  sound.ramp = 4;
  const StartedVoice v = startVoice(sound, group, []() { return 0u; });
  CHECK(v.updateBits == 0x600E3 && v.pitch == 100);
  CHECK(v.baseNote == 0x11 && v.sample == groupSample && v.envelope == kamata::assets::decodeEnvelopeWords(0x33, 0x44));
  CHECK(v.key == 1 && v.slot == 1 && v.silentTicks == 0 && v.panMode == 0);
  CHECK(v.flag == 0xCD && v.pan == 0xFFFF && v.group == 3 && v.ramp == 4 && v.targetVolume == 0x2345 && v.volume == 0x2345);
  sound.rampMutes = true;
  const StartedVoice muted = startVoice(sound, group, []() { return 0u; });
  CHECK(muted.volume == 0 && muted.targetVolume == 0x2345);
}

void testHandles() {
  const std::uint32_t held = kHandleHolds | kHandlePlaying | (5u << 2) | 0xAB00;
  CHECK(releasedByNewSound(held, 5) == (0xAB00u | (5u << 2)));  // it still names the voice: it lets go
  CHECK(releasedByNewSound(held, 6) == held);                     // another voice
  CHECK(releasedByNewSound(held & ~kHandleHolds, 5) == (held & ~kHandleHolds));
  CHECK(claimedHandle(0, 5, 0x123) == (0x14u | 0x12300u | 3u));
  CHECK(claimedHandle(0xFFFFFFFFu, 5, 0x123) == 0xFFF12317u);
  CHECK(claimedHandle(0, 0x41, 0x1123) == (0x4u | 0x12300u | 3u));  // the voice keeps 6 bits, the group 12
}

void testRoutes() {
  CHECK(routeOfSoundId(-1) == SoundRoute::StartVoice && routeOfSoundId(0) == SoundRoute::StartVoice && routeOfSoundId(0x10D) == SoundRoute::StartVoice);
  CHECK(routeOfSoundId(0x10E) == SoundRoute::Queue && routeOfSoundId(0x13C) == SoundRoute::Queue);
  CHECK(routeOfSoundId(0x13D) == SoundRoute::StartVoice && routeOfSoundId(0x500) == SoundRoute::StartVoice && routeOfSoundId(0x1F3F) == SoundRoute::StartVoice);
  CHECK(routeOfSoundId(0x1F40) == SoundRoute::Queue && routeOfSoundId(0x1F4E) == SoundRoute::Queue);
  CHECK(routeOfSoundId(0x1F4F) == SoundRoute::AskSecondChannel && routeOfSoundId(0x3000) == SoundRoute::AskSecondChannel);
}

void testDispatch() {
  int asked = 0;
  const auto waits = [&asked](bool answer) { return [&asked, answer]() { ++asked; return answer; }; };
  // the queue is empty and the current sound runs: a request starts at once unless the current sound's field is below the entry's and the entry waits
  SoundDispatchInputs in{true, true, 5, 3, false};
  CHECK(dispatchOfSound(in, waits(true)) == SoundDispatch::Enqueue && dispatchOfSound(in, waits(false)) == SoundDispatch::Start);
  in.idleTicks = 5;
  asked = 0;
  CHECK(dispatchOfSound(in, waits(true)) == SoundDispatch::Start && asked == 0);  // the answer is not asked for when it does not matter
  in.idleTicks = 9;
  CHECK(dispatchOfSound(in, waits(true)) == SoundDispatch::Start);
  // otherwise an entry that waits waits; one that does not stops the sound that waits and starts, or waits when nothing waits
  in = {false, false, 0, 0, true};
  CHECK(dispatchOfSound(in, waits(true)) == SoundDispatch::Enqueue && dispatchOfSound(in, waits(false)) == SoundDispatch::StopThenStart);
  in = {true, false, 0, 0, false};
  CHECK(dispatchOfSound(in, waits(true)) == SoundDispatch::Enqueue && dispatchOfSound(in, waits(false)) == SoundDispatch::Enqueue);
  in = {false, true, 0, 0, true};  // not empty: the current channel's running does not matter
  CHECK(dispatchOfSound(in, waits(false)) == SoundDispatch::StopThenStart);
  // the entry's wait word: the group's priority byte below the table (the entry word is not read), the entry's word from it on
  int words = 0;
  const auto priority = [](std::uint32_t value) { return [value]() { return value; }; };
  const auto word = [&words](std::uint32_t value) { return [&words, value]() { ++words; return value; }; };
  CHECK(entryWaitsWhenBusy(5, priority(1), word(0)) && !entryWaitsWhenBusy(5, priority(0), word(9)) && words == 0);
  CHECK(entryWaitsWhenBusy(0x1F41, priority(0), word(9)) && !entryWaitsWhenBusy(0x1F41, priority(7), word(0)));
}

void testStarts() {
  CHECK(startRouteOf(5) == SoundStartRoute::StartVoice && startRouteOf(-1) == SoundStartRoute::StartVoice && startRouteOf(0x1F3F) == SoundStartRoute::StartVoice);
  CHECK(startRouteOf(0x1F47) == SoundStartRoute::AskFirstChannel && startRouteOf(0x1F48) == SoundStartRoute::AskFirstChannel);
  CHECK(startRouteOf(0x1F46) == SoundStartRoute::CheckPosition && startRouteOf(0x1F49) == SoundStartRoute::CheckPosition && startRouteOf(0x1F40) == SoundStartRoute::CheckPosition);
  CHECK(startsAfterCheck(false, false) && !startsAfterCheck(true, false) && !startsAfterCheck(false, true) && !startsAfterCheck(true, true));
}

}  // namespace

int main() {
  testPitch();
  testStartedVoice();
  testHandles();
  testRoutes();
  testDispatch();
  testStarts();
  std::printf(g_failures ? "%d check(s) failed\n" : "sound request kernel tests passed\n", g_failures);
  return g_failures ? 1 : 0;
}
