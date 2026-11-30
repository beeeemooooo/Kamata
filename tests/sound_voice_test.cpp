// The sound kernels of src/sim (sound_voice.h, sound_ramp.h, sound_channel.h) and the ring helpers they use (course.h): handles and voices,
// ramps, channel states, requests, slots and entries. Hand-worked values and the branches; the comparison with the game's own code is the
// V0 test.
#include <array>
#include <climits>
#include <cstdint>
#include <cstdio>

#include "check.h"
#include "sim/course.h"
#include "sim/sound_channel.h"
#include "sim/sound_levels.h"
#include "sim/sound_ramp.h"
#include "sim/sound_voice.h"
#include "sim/sound_voice_pick.h"

using namespace kamata::sim;

int g_failures = 0;

namespace {

void testHandles() {
  const auto ownerIs = [](std::uint32_t owner) { return [owner](std::int32_t) { return owner; }; };
  const std::uint32_t held = 1u | (5u << 2);
  CHECK(!voiceOfHandle(0, held, ownerIs(0x100)));                              // no handle
  CHECK(!voiceOfHandle(0x100, 0, ownerIs(0x100)));                             // holds nothing
  CHECK(voiceOfHandle(0x100, held, ownerIs(0x100)) == 5);                      // the voice names the handle
  CHECK(!voiceOfHandle(0x100, held, ownerIs(0x110)));                          // another owner
  CHECK(voiceOfHandle(0x100, held | 2u | 0xFFFFFF00u, ownerIs(0x100)) == 5);   // the other bits do not matter

  CHECK(!releaseVoice(true, true).applied && !releaseVoice(true, true).clearsOwnerFlag);  // locked: left alone
  CHECK(releaseVoice(false, false).applied && !releaseVoice(false, false).clearsOwnerFlag);
  CHECK(releaseVoice(false, true).applied && releaseVoice(false, true).clearsOwnerFlag);
  CHECK(withoutPlaying(0xFF) == 0xFD && unlinkedHandle(0xFF) == 0xFC);
  CHECK(stopsVoice(2) && !stopsVoice(1));
}

void testVoiceTests() {
  CHECK(samePanSide(0, 127) && !samePanSide(127, 128) && samePanSide(128, 255) && !samePanSide(200, 3) && samePanSide(-1, 5));
  CHECK(voiceInGroupAndUsed(1, 1, 2, 0) && voiceInGroupAndUsed(1, 1, 0, 2) && !voiceInGroupAndUsed(1, 1, 0, 0) && !voiceInGroupAndUsed(0, 1, 2, 2));
  SoundReverb reverb[2]{};
  askVoiceReverb(reverb[0], 7, 1);
  askVoiceReverb(reverb[0], 8, 0);
  askVoiceReverb(reverb[0], 9, 2);
  askVoiceReverb(reverb[1], 30, 1);
  CHECK(reverb[0].voicesOn == (1u << 7) && reverb[0].voicesOff == ((1u << 8) | (1u << 9)) && reverb[1].voicesOn == (1u << 6) && reverb[1].voicesOff == 0);
  CHECK(voiceHalf(23) == 0 && voiceHalf(24) == 1 && reverbBit(24) == 1 && reverbBit(23) == (1u << 23) && reverbBit(24 + 32) == 0);  // the 64-bit shift keeps the low 32 bits
}

void testRamp() {
  const std::optional<Ramp> up = startRamp(100, 200, 3);
  CHECK(up && up->target == 200 && up->counter == 4 && up->step == 25);
  const std::optional<Ramp> down = startRamp(200, 100, 2);
  CHECK(down && down->counter == 3 && down->step == -33);  // -100 / 3 truncates toward zero
  CHECK(startRamp(0, 0x1FFFF, 0)->target == 0xFFFF);        // a halfword
  CHECK(!startRamp(5, 6, -1));
  const std::optional<Ramp> wrapped = startRamp(0, 0, INT_MAX);  // frames + 1 wraps, as the original's addition does
  CHECK(wrapped && wrapped->counter == 0 && wrapped->step == 0);
  CHECK(holdsMusic(2) && !holdsMusic(1) && !holdsMusic(3));
}

void testChannels() {
  CHECK(channelState(1, 7, 7) == kChannelSounding && channelState(0, 7, 7) == kChannelSilent && channelState(0, 7, 8) == kChannelSounding &&
        channelState(-1, 7, 7) == kChannelSilent);
  CHECK(channelRunning(0, kChannelSilent) && !channelRunning(1, kChannelSilent) && !channelRunning(0, kChannelSounding));
  CHECK(stopRequestFor(3, kChannelSounding) && stopRequestFor(3, kChannelSounding)->channel == 3 && !stopRequestFor(3, kChannelSilent));
  const ChannelRestart restart = restartRequest(ChannelRestart::Source::GameMemory, 3, 77, 9);
  CHECK(restart.source == ChannelRestart::Source::GameMemory && restart.channel == 3 && restart.id == 77 && restart.value == 9);
  CHECK(!soundEntryIndex(0x1F3F) && soundEntryIndex(0x1F40) == 0 && soundEntryIndex(0x1F40 + 63) == 63 && !soundEntryIndex(-3));
}

void testRing() {
  CHECK(orderOnRing(2, 5, 10).swapped);  // 2 is 7 ahead of 5 going round: more than half the ring, so the pair is swapped
  CHECK(orderOnRing(2, 5, 10).first == 5 && orderOnRing(2, 5, 10).second == 2);
  CHECK(!orderOnRing(5, 2, 10).swapped && orderOnRing(5, 2, 10).first == 5);
  CHECK(!orderOnRing(7, 2, 10).swapped && !orderOnRing(5, 5, 10).swapped && orderOnRing(8, 2, 10).swapped);  // 5 ahead is exactly half: not more; 6 is
  // a ring of 10: the range between 2 and 5 holds 2 to 5; between 8 and 1 it holds 8, 9, 0 and 1
  CHECK(nodeInRingRange(3, 2, 5, 10) && nodeInRingRange(5, 2, 5, 10) && nodeInRingRange(2, 2, 5, 10));
  CHECK(!nodeInRingRange(7, 2, 5, 10) && !nodeInRingRange(1, 2, 5, 10));
  CHECK(nodeInRingRange(9, 8, 1, 10) && nodeInRingRange(0, 8, 1, 10) && !nodeInRingRange(4, 8, 1, 10));
  // the pair the other way round, and a pair that is not swapped (5 to 2: three ahead going round)
  CHECK(nodeInRingRange(3, 5, 2, 10) && nodeInRingRange(4, 5, 2, 10) && !nodeInRingRange(6, 5, 2, 10) && !nodeInRingRange(1, 5, 2, 10));
}

std::uint16_t weightOf(std::uint32_t i) { return static_cast<std::uint16_t>(i * 0x100u); }  // a pan table of rising weights

void testLevels() {
  VoiceLevelInputs in{};
  in.locked = true;
  in.rampLevel = 0xFFFF;  // nearly one: (v * 0xFFFF) >> 16 is v - 1 for a positive v and v for a negative one
  in.stereo = true;
  // the given levels
  in.panMode = kPanGiven;
  in.givenLeft = 100;
  in.givenRight = 200;
  VoiceLevels l = voiceLevels(in, weightOf);
  CHECK(l.left == 99 && l.right == 199);
  in.stereo = false;  // mixed down: the mean of the two, truncated
  l = voiceLevels(in, weightOf);
  CHECK(l.left == 149 && l.right == 149);
  in.stereo = true;
  // any other mode leaves the levels it has
  in.panMode = 2;
  in.left = -5;
  in.right = 7;
  l = voiceLevels(in, weightOf);
  CHECK(l.left == -5 && l.right == 6);
  // from the pan, on the near side (pan 0x10): volume times the weight at the pan, and at the mirror 0x7F - pan, over 65536
  in.panMode = kPanFromPosition;
  in.pan = 0x10;
  in.volume = 0x1000;
  l = voiceLevels(in, weightOf);
  CHECK(l.left == 0xFF && l.right == 0x6EF);  // (0x1000 * 0x1000) >> 16 = 0x100 and (0x1000 * 0x6F00) >> 16 = 0x6F0, less one by the ramp
  // on the far side (pan 0xC0): negative, from the weights at 0xFF - pan and pan - 0x80
  in.pan = 0xC0;
  in.volume = 0x100;
  l = voiceLevels(in, weightOf);
  CHECK(l.left == -63 && l.right == -64);  // -(0x100 * 0x3F00 >> 16) = -63 and -(0x100 * 0x4000 >> 16) = -64, a negative level is kept by the ramp
  // the group's volume scales an unlocked voice by groupVolume / 128, then the ramp by rampLevel / 65536
  in.panMode = kPanGiven;
  in.locked = false;
  in.groupVolume = 0x40;
  in.rampLevel = 0x8000;
  in.givenLeft = 0x100;
  in.givenRight = 0x200;
  l = voiceLevels(in, weightOf);
  CHECK(l.left == 0x40 && l.right == 0x80);
  // each stage reads back a halfword: a given level of 0x8000 is -32768 and the group's scaling of 0x7FFF * 0x100 >> 7 is cut to -2
  in.groupVolume = 0x100;
  in.rampLevel = 0xFFFF;
  in.givenLeft = 0x7FFF;
  in.givenRight = 0x8000;
  l = voiceLevels(in, weightOf);
  CHECK(l.left == -2 && l.right == 0);  // 0x7FFF * 0x100 >> 7 = 0xFFFE (a halfword: -2), -2 * 0xFFFF >> 16 = -2; -32768 * 0x100 >> 7 = -65536, cut to 0
  // a mean of a negative odd sum is truncated toward zero
  in.locked = true;
  in.stereo = false;
  in.givenLeft = static_cast<std::uint16_t>(-3);
  in.givenRight = 0;
  l = voiceLevels(in, weightOf);
  CHECK(l.left == -1 && l.right == -1);  // the ramp keeps -3 and 0; (-3 + 0) / 2 is -1 (toward zero)
}

void testPick() {
  std::array<VoiceCandidate, 48> voices{};
  for (VoiceCandidate& v : voices) v = VoiceCandidate{false, false, false, false, 1, 0, 1};  // in use, state table 1: stealable if the priority allows
  const auto candidate = [&voices](std::int32_t voice) { return voices[static_cast<std::size_t>(voice)]; };
  const auto pick = [&](std::int32_t kind, std::uint8_t priority) { return pickVoice(kind, priority, candidate).value_or(-1); };
  CHECK(pick(3, 0) == -1);  // a group kind with no voices
  CHECK(!voicesForGroupKind(3) && voicesForGroupKind(1)->end == kVoicesPerHalf && voicesForGroupKind(2)->first == kVoicesPerHalf &&
        voicesForGroupKind(0)->end == kVoiceCount);
  CHECK(pick(0, 5) == -1);  // nothing to take: every voice is in a group of priority 1, not over 5
  // busy voices in a group of larger priority number than the request are taken, the one of the largest number, the first on a tie
  voices[4].groupPriority = 5;
  voices[9].groupPriority = 9;
  voices[11].groupPriority = 7;
  voices[13].groupPriority = 9;
  CHECK(pick(0, 2) == 9);
  CHECK(pick(0, 5) == 9 && pick(0, 9) == -1);
  CHECK(pick(2, 2) == -1);  // those voices are in the first half
  // an ending voice outranks them, wherever it is in the walk; a voice that is stealable after it does not replace it
  voices[20].voiceState = kKeyOff;
  voices[25].groupPriority = 9;
  CHECK(pick(0, 2) == 20);
  CHECK(pick(2, 2) == 25);  // in the last half the stealable voice is the only one
  voices[6].tableState = kStatusEnded;  // an ending voice before 20 wins by being first
  CHECK(pick(0, 2) == 6);
  // then the group's use on the other bank, idle voices, free voices and the group's own voice on the same bank
  voices[22].inGroupAndUsed = true;
  CHECK(pick(0, 2) == 22);
  voices[30].tableState = 0;
  CHECK(pick(0, 2) == 30);
  voices[33].free = true;
  voices[34].free = true;
  CHECK(pick(0, 2) == 33);  // the first of equal rank
  voices[40].inGroupAndUsed = true;
  voices[40].sameBank = true;
  CHECK(pick(0, 2) == 40 && pick(2, 2) == 40);
  CHECK(pick(1, 2) == 22);  // the first half has the group's use on the other bank as its best
  voices[40].locked = true;  // a locked voice is never taken
  CHECK(pick(0, 2) == 33);
  for (VoiceCandidate& v : voices) v.locked = true;
  CHECK(pick(0, 2) == -1);
}

}  // namespace

int main() {
  testHandles();
  testVoiceTests();
  testRamp();
  testChannels();
  testRing();
  testLevels();
  testPick();
  std::printf(g_failures ? "%d check(s) failed\n" : "sound kernel tests passed\n", g_failures);
  return g_failures ? 1 : 0;
}
