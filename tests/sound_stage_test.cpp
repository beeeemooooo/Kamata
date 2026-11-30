// The sound stages of src/sim (sound_voice_stage.h, sound_ramp_stage.h, sound_channel_stage.h) over in-memory records: the handles and voices, the ramps, the levels of a voice, the channels and
// the small tables. Hand-worked values and the branches; the kernels they call are tested in sound_voice_test.cpp, the comparison with the game's
// own code is the V0 test.
#include <array>
#include <cstdint>
#include <cstdio>
#include <map>
#include <variant>
#include <vector>

#include "assets/sound/sound_envelope.h"
#include "check.h"
#include "sim/sound_record.h"
#include "sim/random.h"
#include "sim/sound_channel_stage.h"
#include "sim/race_music_stage.h"
#include "sim/sound_ramp_stage.h"
#include "sim/sound_request_stage.h"
#include "sim/sound_start_stage.h"
#include "sim/sound_tables.h"
#include "sim/sound_voice_stage.h"

using namespace kamata::sim;

int g_failures = 0;

namespace {

// The records a stage asks for, held by value.
struct Tables {
  std::array<SoundVoice, kVoiceCount> voices{};
  std::array<VoiceStateWord, kVoiceCount> stateWords{};
  std::array<SoundRamp, 8> ramps{};
  std::array<SoundGroup, 8> groups{};
  StreamState streamState{};
  std::array<RequestSlot, 8> slots{};
  std::array<SoundEntry, 32> entries{};
  std::map<HandleRef, SoundHandle> handles;
  SoundGlobals state{};
  std::array<SoundReverb, 2> reverbs{};
  SoundCommon commonRecord{};
  static constexpr HandleRef kGameHandle = 0x500;

  SoundVoice& voice(std::int32_t n) { return voices[static_cast<std::size_t>(n)]; }
  VoiceStateWord& stateWord(std::int32_t n) { return stateWords[static_cast<std::size_t>(n)]; }
  SoundRamp& ramp(std::int32_t n) { return ramps[static_cast<std::size_t>(n)]; }
  const SoundGroup& group(std::int32_t n) { return groups[static_cast<std::size_t>(n) % groups.size()]; }  // the test's table repeats every 8
  StreamState& streams() { return streamState; }
  RequestSlot& requestSlot(std::int32_t n) { return slots[static_cast<std::size_t>(n)]; }
  const SoundEntry& entry(std::int32_t id) { return entries[static_cast<std::size_t>(id - kSoundTableFirstId)]; }
  SoundHandle& handle(HandleRef ref) { return handles[ref]; }
  SoundGlobals& globals() { return state; }
  SoundReverb& reverb(std::int32_t half) { return reverbs[static_cast<std::size_t>(half)]; }
  SoundCommon& common() { return commonRecord; }
  HandleRef gameHandle() const { return kGameHandle; }
  SlotRef slotRef(std::int32_t n) const { return 0x1000u + 0x100u * static_cast<std::uint32_t>(n); }
  RequestSlot& slotAt(SlotRef ref) { return slots[(ref - 0x1000u) / 0x100u]; }
};
static_assert(SoundTables<Tables>);

constexpr std::uint32_t kHolds = 1u, kPlaying = 2u;
constexpr std::uint32_t held(std::uint32_t voice, std::uint32_t bits) { return (voice << 2) | bits; }

void testHandlesAndVoices() {
  Tables t;
  t.voice(5).owner = 0x100;
  t.handle(0x100).word = held(5, kHolds | kPlaying) | 0xFFFFFF00u;
  CHECK(voiceHeldBy(t, 0x100) == 5);
  CHECK(!voiceHeldBy(t, 0));                              // no handle
  t.handle(0x110).word = held(5, kHolds);
  CHECK(!voiceHeldBy(t, 0x110));                          // the voice names another handle
  t.handle(0x120).word = held(5, 0);
  t.voice(5).owner = 0x120;
  CHECK(!voiceHeldBy(t, 0x120));                          // holds nothing

  // a group and a state
  t.voice(7).group = 3;
  t.voice(7).key = 2;
  t.stateWord(7).word = 0;
  CHECK(voiceInGroupAndUsedAt(t, 7, 3) && !voiceInGroupAndUsedAt(t, 7, 4));
  t.voice(7).key = 1;
  CHECK(!voiceInGroupAndUsedAt(t, 7, 3));
  t.stateWord(7).word = 2;
  CHECK(voiceInGroupAndUsedAt(t, 7, 3));
  t.voice(8).group = -2;  // a negative group is compared sign-extended
  t.voice(8).key = 2;
  CHECK(voiceInGroupAndUsedAt(t, 8, -2));

  // releasing: a locked voice is left alone; otherwise the state and the bits change and the owner stops playing
  t.voice(9).owner = 0x200;
  t.voice(9).locked = 1;
  t.voice(9).updateBits = 0x77;
  t.handle(0x200).word = held(9, kHolds | kPlaying);
  CHECK(!releaseVoiceAt(t, 9) && t.voice(9).updateBits == 0x77 && t.handle(0x200).word == held(9, kHolds | kPlaying));
  t.voice(9).locked = 0;
  CHECK(releaseVoiceAt(t, 9));
  CHECK(t.voice(9).key == kKeyOff && t.voice(9).updateBits == 0 && t.handle(0x200).word == held(9, kHolds));
  t.voice(10).updateBits = 5;
  CHECK(releaseVoiceAt(t, 10) && t.voice(10).key == kKeyOff && t.voice(10).updateBits == 0);  // no owner: no handle touched

  // stopping releases the voice of a handle that plays; a handle that does not play releases nothing
  t.voice(11).owner = 0x300;
  t.handle(0x300).word = held(11, kHolds);
  CHECK(!stopHandleAt(t, 0x300) && t.voice(11).key == 0);
  t.handle(0x300).word = held(11, kHolds | kPlaying);
  CHECK(stopHandleAt(t, 0x300) && t.voice(11).key == kKeyOff && t.handle(0x300).word == held(11, kHolds));
  CHECK(!stopHandleAt(t, 0));

  // unlinking: both ways
  t.voice(12).owner = 0x400;
  t.handle(0x400).word = held(12, kHolds | kPlaying) | 0xFFFFFF00u;
  CHECK(unlinkHandleAt(t, 0x400));
  CHECK(t.voice(12).owner == 0 && t.handle(0x400).word == (held(12, 0) | 0xFFFFFF00u));
  CHECK(!unlinkHandleAt(t, 0x400));
}

void testRamps() {
  Tables t;
  t.ramp(3).current = 100;
  startSoundRamp(t, 3, 0x1234, 9);  // ten steps: the whole division of the distance
  CHECK(t.ramp(3).active == 1 && t.ramp(3).target == 0x1234 && t.ramp(3).counter == 10 && t.ramp(3).step == (0x1234 - 100) / 10);
  t.ramp(4).current = 500;
  startSoundRamp(t, 4, 7, -1);  // a negative frame count sets up nothing
  CHECK(t.ramp(4).active == 0 && t.ramp(4).counter == 0);
  fadeSoundRamp(t, 4, 4);
  CHECK(t.ramp(4).target == 0 && t.ramp(4).counter == 5 && t.ramp(4).step == -100 && t.state.musicHeld == 0);
  t.ramp(2).current = 10;
  fadeSoundRamp(t, 2, 0);  // ramp 2 raises the flag word first, even when nothing else happens
  CHECK(t.state.musicHeld == 1 && t.ramp(2).step == -10 && t.ramp(2).counter == 1);
  t.state.musicHeld = 0;
  fadeSoundRamp(t, 2, -3);
  CHECK(t.state.musicHeld == 1);

  // 0x299438: the ramp is raised to the level of its setting; ramp 2 clears the flag word, ramp 4 is always full.
  RampLevels levels;
  levels.table[0][13] = 40000;
  levels.table[2][5] = 0x1234;
  levels.selector = {13, 0, 5, 0};
  t.ramp(0).current = 0;
  raiseSoundRamp(t, levels, 0, 15);
  CHECK(t.ramp(0).active == 1 && t.ramp(0).target == 40000 && t.ramp(0).counter == 16 && t.ramp(0).step == 40000 / 16 && t.state.musicHeld == 1);
  raiseSoundRamp(t, levels, 2, 15);
  CHECK(t.state.musicHeld == 0 && t.ramp(2).target == 0x1234);
  t.state.musicHeld = 1;
  raiseSoundRamp(t, levels, 4, 3);
  CHECK(t.ramp(4).target == 0xFFFF && t.state.musicHeld == 1);
  CHECK(rampLevel(levels, 1) == 0 && rampLevel(levels, 4) == kFullRampLevel);

  // 0x29A3F0: every ramp's current is set to its level, ramp 4 to full, and nothing else of the record moves.
  levels.table[1][0] = 7;
  levels.table[3][0] = 0xAB18;
  for (std::int32_t r = 0; r <= 4; ++r) t.ramp(r).current = 99, t.ramp(r).active = 0;
  resetSoundRamps(t, levels);
  CHECK(t.ramp(0).current == 40000 && t.ramp(1).current == 7 && t.ramp(2).current == 0x1234 && t.ramp(3).current == 0xAB18 && t.ramp(4).current == kFullRampLevel);
  CHECK(t.ramp(0).active == 0 && t.ramp(3).active == 0);
}

// The countdown's raise of the ramps at frame 0xB5 does not wait for a second car (the go of the music does), and only that frame makes it.
void testCountdownRaise() {
  Race race{};
  race.modeSeen = race.gameMode = kModeCountdown;
  race.frameCounter = kCountdownGoFrame;
  race.carCount = 1;
  RaceMusicCalls calls = raceMusicCalls(race, RaceEnd{});
  CHECK(calls.raiseRamps && !calls.go && !calls.swapToTrack);
  race.carCount = 14;
  calls = raceMusicCalls(race, RaceEnd{});
  CHECK(calls.raiseRamps && calls.go);
  race.frameCounter = kCountdownGoFrame + 1;
  CHECK(!raceMusicCalls(race, RaceEnd{}).raiseRamps);
  race.frameCounter = kCountdownGoFrame;
  race.padsHeld = 1;  // the mode machine does not run
  CHECK(!raceMusicCalls(race, RaceEnd{}).raiseRamps);
  CHECK(kCountdownRamps[0] == 3 && kCountdownRamps[1] == 2 && kCountdownRamps[2] == 0 && kCountdownRamps[3] == 1 && kCountdownRampFrames == 15);
}

void testLevels() {
  Tables t;
  std::array<std::uint16_t, 128> pans{};
  for (std::size_t i = 0; i < pans.size(); ++i) pans[i] = static_cast<std::uint16_t>(0x8000 + i);
  const auto panTable = [&pans](std::uint32_t i) { return pans[i]; };
  t.state.stereo = 1;
  t.groups[2].volume = 64;
  t.ramps[1].current = 0x8000;
  SoundVoice& v = t.voice(4);
  v.slot = -1;  // not in use: nothing changes
  v.volume = 1000;
  v.group = 2;
  v.ramp = 1;
  updateVoiceLevels(t, 4, panTable);
  CHECK(v.left == 0 && v.updateBits == 0);
  v.slot = 1;
  v.pan = 10;
  updateVoiceLevels(t, 4, panTable);
  const std::uint32_t left = (1000u * pans[10]) >> 16, right = (1000u * pans[127 - 10]) >> 16;
  CHECK(v.left == static_cast<std::int16_t>(((left * 64u) >> 7) * 0x8000u >> 16) && v.right == static_cast<std::int16_t>(((right * 64u) >> 7) * 0x8000u >> 16));
  CHECK(v.updateBits == kLevelsUpdateBits);
  // a locked voice is not scaled by its group, and a mono game mixes the two down
  v.locked = 1;
  t.state.stereo = 0;
  updateVoiceLevels(t, 4, panTable);
  const std::int32_t l = static_cast<std::int32_t>((left * 0x8000u) >> 16), r = static_cast<std::int32_t>((right * 0x8000u) >> 16);
  CHECK(v.left == (l + r) / 2 && v.right == v.left);
}

void testChoiceAndSetters() {
  Tables t;
  const auto panTable = [](std::uint32_t i) { return static_cast<std::uint16_t>(0x4000 + i); };
  t.groups[1].priority = 4;
  CHECK(groupPriorityAt(t, 1) == 4);
  // a group of kind 1 may use the first 24 voices: the free one wins over an idle one
  t.groups[1].kind = 1;
  for (SoundVoice& v : t.voices) v.slot = 1;  // all in use, nothing in the state table, in group 0
  t.voice(30).slot = -1;                      // free, but in the second half
  t.voice(20).slot = -1;
  CHECK(pickVoiceFor(t, 1, 0x40) == 20);
  t.groups[1].kind = 2;                       // the last 24: the free voice 30 now
  CHECK(pickVoiceFor(t, 1, 0x40) == 30);
  t.groups[1].kind = 7;                       // another kind: none
  CHECK(!pickVoiceFor(t, 1, 0x40));
  t.groups[1].kind = 0;
  t.voice(20).locked = 1;
  t.voice(30).locked = 1;
  CHECK(pickVoiceFor(t, 1, 0x40) == 0);       // locked voices are skipped; the first idle voice then (rank 7: slot in use, state table 0)

  // the setters: nothing for a voice not in use; otherwise the stores, the levels and the slot word
  t.voice(5).slot = -1;
  CHECK(!setVoicePair(t, 5, 9, 11, panTable) && t.voice(5).targetLeft == 0 && t.voice(5).panMode == 0);
  CHECK(!setVoiceGivenVolume(t, 5, 9, panTable) && t.voice(5).targetVolume == 0);
  t.voice(5).slot = 3;
  t.voice(5).givenLeft = 100;
  t.voice(5).givenRight = 200;
  t.voice(5).locked = 1;
  t.state.stereo = 1;
  t.ramps[0].current = 0x10000 - 1;
  CHECK(setVoicePair(t, 5, 9, 11, panTable));
  CHECK(t.voice(5).targetLeft == 9 && t.voice(5).targetRight == 11 && t.voice(5).panMode == kPanGiven && t.voice(5).slot == kVoiceSlotUsed);
  CHECK(t.voice(5).left == 99 && t.voice(5).right == 199 && t.voice(5).updateBits == kLevelsUpdateBits);  // the given levels, times the ramp
  t.voice(5).slot = 3;
  CHECK(setVoiceGivenVolume(t, 5, 321, panTable) && t.voice(5).targetVolume == 321 && t.voice(5).slot == kVoiceSlotUsed);
}

// What a request takes from the course: busy or not, and whether the position is in the range.
struct Course {
  bool isBusy = false;
  bool inRange = false;
  bool busy() { return isBusy; }
  bool positionInRange() { return inRange; }
};

// The events a stage gave its sink, in order.
struct Sink {
  std::vector<ChannelCall> events;  // what the stages ask of the channel functions
  void operator()(const ChannelCall& event) { events.push_back(event); }
};

void setChannel(Tables& t, std::size_t n, std::uint32_t base, std::uint8_t state) {
  t.streamState.slots[n].base = base;
  t.streamState.slots[n].state = state;
}

void testStartingASound() {
  Tables t;
  const auto panTable = [](std::uint32_t i) { return static_cast<std::uint16_t>(0x4000 + i); };
  Sink sink;
  kamata::core::LibraryRandomStream random{0};
  t.groups[2] = {};
  t.groups[2].startKind = 1;
  t.groups[2].basePitch = 0x300;
  t.groups[2].baseNote = 11;
  t.groups[2].sample = {22, 0};
  t.groups[2].envelope = kamata::assets::decodeEnvelopeWords(33, 44);
  t.ramps[1].mutes = 1;
  t.voice(6).slot = -1;
  t.voice(6).owner = 0x700;  // an old owner that still names the voice lets go
  t.handle(0x700).word = held(6, kHolds | kPlaying);
  t.handle(0x800).word = held(9, kHolds | kPlaying);  // the caller's handle holds another voice, playing: it is stopped and unlinked first
  t.voice(9).owner = 0x800;
  NewSound sound{};
  sound.group = 2;
  sound.givenPitch = kNoGivenPitch;
  sound.volume = 1234;
  sound.pan = 5;
  sound.flag = 1;
  sound.voice = 6;
  sound.ramp = 1;
  startVoiceOn(t, sound, 0x800, random, panTable);
  const SoundVoice& v = t.voice(6);
  const kamata::core::SampleRef groupSample{22, 0};
  CHECK(v.updateBits == (kStartedUpdateBits | kLevelsUpdateBits) && v.pitch == 0x300 && v.baseNote == 11 && v.sample == groupSample && v.envelope == kamata::assets::decodeEnvelopeWords(33, 44));
  CHECK(v.key == kKeyOn && v.slot == kVoiceSlotUsed && v.group == 2 && v.pan == 5 && v.ramp == 1 && v.targetVolume == 1234 && v.volume == 0);
  CHECK(t.handle(0x700).word == held(6, 0));  // the old owner still named voice 6: it holds and plays nothing now
  CHECK(t.voice(9).owner == 0 && t.voice(9).key == kKeyOff);
  CHECK(v.owner == 0x800 && t.handle(0x800).word == claimedHandle(held(9, 0), 6, 2));
  CHECK(t.stateWord(6).word == kStatusOn && random.state == 0);  // no spread: no draw
  CHECK(t.reverb(0).voicesOn == (1u << 6) && t.reverb(0).voicesOff == 0 && sink.events.empty());  // the group asks for the reverb on (its start kind is 1)

  // a spread draws from the library's generator
  t.groups[2].pitchSpread = 3;
  t.voice(7).slot = -1;
  sound.voice = 7;
  startVoiceOn(t, sound, 0, random, panTable);
  CHECK(random.state != 0 && t.voice(7).owner == 0);

  // choosing: a free voice is found; with none the handle is let go of by what it holds
  Tables u;
  u.groups[3].kind = 0;
  for (SoundVoice& x : u.voices) x.locked = 1;  // nothing can serve
  VoiceChoice none = chooseVoiceOrDrop(u, 3, 0x40, 0);
  CHECK(!none.voice && none.drop.kind == HandleDrop::Kind::NoHandle);
  u.handle(0x900).word = 0x1234;  // holds nothing
  none = chooseVoiceOrDrop(u, 3, 0x40, 0x900);
  CHECK(none.drop.kind == HandleDrop::Kind::HoldsNothing && none.drop.shiftedWord == 0x1234u >> 1 && u.handle(0x900).word == 0x1234);
  u.handle(0x910).word = held(4, kHolds | kPlaying);
  u.voice(4).owner = 0x910;
  none = chooseVoiceOrDrop(u, 3, 0x40, 0x910);
  CHECK(none.drop.kind == HandleDrop::Kind::Unlinked && u.handle(0x910).word == held(4, 0) && u.voice(4).owner == 0 && u.voice(4).key == 0);  // locked: not released
  u.handle(0x920).word = held(5, kHolds);  // holds a voice that does not name it
  none = chooseVoiceOrDrop(u, 3, 0x40, 0x920);
  CHECK(none.drop.kind == HandleDrop::Kind::NotHeld && u.handle(0x920).word == held(5, kHolds));  // nothing to unlink
  u.voice(10).locked = 0;
  u.voice(10).slot = -1;
  CHECK(chooseVoiceOrDrop(u, 3, 0x40, 0).voice == 10);
}

void testRequests() {
  Tables t;
  Course course;
  const auto panTable = [](std::uint32_t i) { return static_cast<std::uint16_t>(0x4000 + i); };
  kamata::core::LibraryRandomStream random{0};
  t.groups[5].priority = 9;
  t.groups[5].startKind = 1;
  t.voice(3).slot = -1;
  for (SoundVoice& v : t.voices) v.locked = v.slot == -1 ? 0 : 1;

  // an id below the table starts a voice, noted in the game's words; the handle then holds it and its given levels follow the volume
  {
    Sink sink;
    requestSoundStart(t, course, 5, 0x1000, 0, random, panTable, sink);
    CHECK(t.state.waitWord == 9 && t.state.soundId == 5);
    CHECK(t.voice(3).key == kKeyOn && t.voice(3).targetLeft == 0x400 && t.voice(3).panMode == kPanGiven);
    CHECK(sink.events.empty() && t.reverb(0).voicesOn == (1u << 3));
  }
  // a table id with nothing busy and the position out of range asks the first channel function; busy, or in range, it does nothing
  {
    Sink sink;
    t.state.currentChannel = 1;
    t.entries[1] = {10, 20, 30, 7};
    requestSoundStart(t, course, kSoundTableFirstId + 1, 77, 0, random, panTable, sink);
    CHECK(sink.events.size() == 1 && std::get<ChannelRestart>(sink.events[0]).channel == 1 && std::get<ChannelRestart>(sink.events[0]).id == 10 &&
          std::get<ChannelRestart>(sink.events[0]).value == 20);
    CHECK(t.state.soundId == kSoundTableFirstId + 1 && t.state.waitWord == 30);
    t.state.soundId = 0;
    course.isBusy = true;
    Sink busy;
    requestSoundStart(t, course, kSoundTableFirstId + 1, 77, 0, random, panTable, busy);
    CHECK(busy.events.empty() && t.state.soundId == 0);
    // not busy, but the position is in the range: nothing either
    course.isBusy = false;
    course.inRange = true;
    Sink inside;
    requestSoundStart(t, course, kSoundTableFirstId + 1, 77, 0, random, panTable, inside);
    CHECK(inside.events.empty() && t.state.soundId == 0);
  }
  // the queued request: a free slot is needed (none: false)
  {
    Sink sink;
    for (RequestSlot& slot : t.slots) slot.inUse = 1;
    CHECK(!requestSoundQueued(t, course, 0x120, 55, 0, random, panTable, sink) && sink.events.empty());
  }
  // with a request already waiting it joins the end of the queue when its entry says to wait (the group's priority below the table)
  {
    Sink sink;
    t.slots[2].inUse = 0;
    t.slots[5].inUse = 1;
    t.state.queueStart = t.slotRef(5);
    t.state.queueEnd = t.slotRef(5);
    t.groups[0x120 % 8].priority = 1;
    CHECK(requestSoundQueued(t, course, 0x120, 55, 0, random, panTable, sink) && sink.events.empty());
    CHECK(t.slots[2].inUse == 1 && t.slots[2].id == 0x120 && t.slots[2].volume == 55 && t.slots[2].ramp == 1 && t.slots[2].next == 0);
    CHECK(t.slots[2].previous == t.slotRef(5) && t.slots[5].next == t.slotRef(2) && t.state.queueEnd == t.slotRef(2) && t.state.queueStart == t.slotRef(5));
  }
  // the first waiting request is both the start and the end
  {
    Sink sink;
    t.slots[2].inUse = 0;
    t.state.queueStart = 0;
    t.state.queueEnd = 0;
    t.state.waitWord = 0;
    t.handle(Tables::kGameHandle).word = held(1, kHolds);  // the game's handle holds a voice: the current channel does not count as running
    CHECK(requestSoundQueued(t, course, 0x120, 56, 0, random, panTable, sink) && sink.events.empty());
    CHECK(t.state.queueStart == t.slotRef(2) && t.state.queueEnd == t.slotRef(2) && t.slots[2].previous == 0);
  }
  // an entry that does not wait, with a sound playing that does: the playing sound is stopped (the channel is idle) and the new one starts
  {
    Sink sink;
    t.slots[2].inUse = 0;
    t.groups[0x120 % 8].priority = 0;
    t.state.queueStart = 0;
    t.state.queueEnd = 0;
    t.state.waitWord = 1;
    t.state.currentChannel = 1;
    setChannel(t, 1, t.state.channelToken, 1);  // idle
    t.voice(1).owner = Tables::kGameHandle;
    t.handle(Tables::kGameHandle).word = held(1, kHolds | kPlaying);
    for (SoundVoice& v : t.voices) v.locked = 1;
    t.voice(1).locked = 0;  // the playing sound's voice can be released
    t.voice(11).slot = -1;
    t.voice(11).locked = 0;
    CHECK(requestSoundQueued(t, course, 0x120, 57, 0, random, panTable, sink));
    CHECK(sink.events.size() == 1 && std::get<ChannelStop>(sink.events[0]).channel == 1 && t.reverb(0).voicesOff == (1u << 11));
    CHECK(t.voice(1).key == kKeyOff && t.voice(11).key == kKeyOn && t.voice(11).ramp == 1);
  }
  // an id from 0x1F4F asks the second channel function (a clip from the game's memory) with the entry's first two words
  {
    Sink sink;
    t.entries[0x1F4F - kSoundTableFirstId] = {7, 8, 9, 0};
    CHECK(requestSoundQueued(t, course, 0x1F4F, 1, 0, random, panTable, sink));
    CHECK(sink.events.size() == 1 && std::get<ChannelRestart>(sink.events[0]).source == ChannelRestart::Source::GameMemory &&
          std::get<ChannelRestart>(sink.events[0]).id == 7 && std::get<ChannelRestart>(sink.events[0]).value == 8);
  }
}

void testChannelsAndTables() {
  Tables t;
  t.state.channelToken = 77;
  setChannel(t, 0, 77, 0);
  setChannel(t, 1, 77, 1);
  setChannel(t, 2, 76, 0);
  CHECK(channelStateAt(t, 0) == kChannelSilent && channelStateAt(t, 1) == kChannelSounding && channelStateAt(t, 2) == kChannelSounding);
  t.state.currentChannel = 0;
  t.handle(Tables::kGameHandle).word = held(1, 0);
  CHECK(currentChannelRunning(t));
  t.handle(Tables::kGameHandle).word = held(1, kHolds);  // the game's handle holds a voice: not running
  CHECK(!currentChannelRunning(t));
  t.handle(Tables::kGameHandle).word = 0;
  t.state.currentChannel = 1;
  CHECK(!currentChannelRunning(t));

  // stopping the current sound: the game's handle is stopped when it holds a voice, the channel is asked to stop when it is idle
  t.state.currentChannel = 1;
  t.voice(2).owner = Tables::kGameHandle;
  t.handle(Tables::kGameHandle).word = held(2, kHolds | kPlaying);
  const std::optional<ChannelStop> stop = stopCurrentSound(t);
  CHECK(stop && stop->channel == 1 && t.voice(2).key == kKeyOff && t.handle(Tables::kGameHandle).word == held(2, kHolds));
  t.state.currentChannel = 0;
  CHECK(!stopCurrentSound(t));  // channel 0 is live

  for (RequestSlot& slot : t.slots) slot.inUse = 5;
  CHECK(!firstFreeRequestSlotAt(t));
  t.slots[6].inUse = 0;
  t.slots[2].inUse = 0;
  CHECK(firstFreeRequestSlotAt(t) == 2);

  CHECK(soundWaitLimitAt(t, kSoundTableFirstId + 7) == 0);  // entry 7 holds 0
  t.entries[7].waitLimit = -9;
  CHECK(soundWaitLimitAt(t, kSoundTableFirstId + 7) == -9 && soundWaitLimitAt(t, kSoundTableFirstId - 1) == 0);
}

}  // namespace

int main() {
  testHandlesAndVoices();
  testRamps();
  testCountdownRaise();
  testLevels();
  testChoiceAndSetters();
  testStartingASound();
  testRequests();
  testChannelsAndTables();
  std::printf(g_failures ? "%d check(s) failed\n" : "sound stage tests passed\n", g_failures);
  return g_failures ? 1 : 0;
}
