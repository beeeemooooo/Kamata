// V0 cases of the ports of the sound voices and what asks for them (sim/sound_voice.h, docs/behaviour/fields-sound.md): each case is the
// shape of a ported function and the fixup that puts the voice tables, the handles, the channels and the game's words where the function
// reads them. The functions that jump to channel functions outside the tree (0x297F70, 0x2986F0, 0x298668) get a recorder in the registry of
// both sides: it writes the registers the original passes (up to eight) into the event log in the window, which the case compares.
#include "tree_machine.h"
#include "v0_case.h"

namespace kamata::v1::v0case {

namespace {

// The state words, the voices, the request words and the ramps lie together (0x01D72340 to 0x01D73D40); the groups start inside it (0x01D73B70) and end at 0x01D73DC0.
constexpr std::uint32_t kSoundRegion = 0x1D72340u, kSoundRegionBytes = 0x1A80u;  // up to the end of the four groups (0x01D73DC0)
constexpr std::uint32_t kGroupTable = 0x1D73B70u, kGroupTableBytes = 0x240u;
constexpr std::uint32_t kChannelTable = 0x1D7BD80u, kChannelTableBytes = 16u * 0x50u;
constexpr std::uint32_t kRequestSlotTable = 0x1D9C730u, kRequestSlotBytes = 8u * 0x1Cu;
constexpr std::uint32_t kSoundEntryTable = 0x1E31E40u, kSoundEntryBytes = 80u * 0x14u;
constexpr std::uint32_t kVoices = 0x1D72570u, kVoiceStride = 0x70u, kVoiceCount = 48u;
constexpr std::uint32_t kStateTable = 0x1D72340u, kPanTable = 0x310958u, kPanTableBytes = 0x100u;
constexpr std::uint32_t kEventLog = kWindow + 0x3F00u;  // the id of the function reached, then the registers it was entered with
constexpr std::uint32_t kOwnerWords = kWindow + 0x1000u;  // where a voice's owner may point
constexpr std::uint32_t kRampTable = 0x1D73AD0u, kBusyBytes = 0x1E373D0u;

void recordRequest(PS2Runtime* runtime, std::uint8_t* rdram, R5900Context* ctx, std::uint32_t id, unsigned registers) {
  runtime->guestStore<std::uint32_t>(rdram, kEventLog, id);
  for (unsigned n = 0; n < registers; ++n) runtime->guestStore<std::uint32_t>(rdram, kEventLog + 4 + 4 * n, GPR_U32(ctx, 4 + n));
  if (registers <= 5) {
    // A channel function reads and writes what the code that asks it has stored and goes on to read: what it finds is logged (the game's handle word
    // and a sum over the voices), and it adds one to the third word of every sound entry, which the request reads again afterwards.
    const std::uint32_t gp = GPR_U32(ctx, 28);
    runtime->guestStore<std::uint32_t>(rdram, kEventLog + 4 * 6, runtime->guestLoad<std::uint32_t>(rdram, gp - 0x5A10u));
    std::uint32_t sum = 0;
    for (std::uint32_t voice = 0; voice < kVoiceCount; ++voice) {
      const std::uint32_t base = kVoices + voice * kVoiceStride;
      for (const std::uint32_t at : {0x04u, 0x40u, 0x44u, 0x48u}) sum = sum * 31u + runtime->guestLoad<std::uint32_t>(rdram, base + at);
    }
    runtime->guestStore<std::uint32_t>(rdram, kEventLog + 4 * 7, sum);
    for (std::uint32_t entry = 0; entry < kSoundEntryBytes / 0x14u; ++entry) {
      const std::uint32_t third = kSoundEntryTable + entry * 0x14u + 8u;
      runtime->guestStore<std::uint32_t>(rdram, third, runtime->guestLoad<std::uint32_t>(rdram, third) + 1u);
    }
  }
  ctx->pc = GPR_U32(ctx, 31);
}
void recordRestart(std::uint8_t* rdram, R5900Context* ctx, PS2Runtime* runtime) { recordRequest(runtime, rdram, ctx, 0x297F70u, 5); }
void recordRestartFading(std::uint8_t* rdram, R5900Context* ctx, PS2Runtime* runtime) { recordRequest(runtime, rdram, ctx, 0x2986F0u, 5); }
void recordStop(std::uint8_t* rdram, R5900Context* ctx, PS2Runtime* runtime) { recordRequest(runtime, rdram, ctx, 0x298668u, 1); }
// 0x296078, which 0x2963F0 enters with eight registers: recorded by the case of 0x2963F0, whose jump it tests (its own case is separate, and the
// requests, which start sounds through it, run the real function on both sides).
void recordStartSound(std::uint8_t* rdram, R5900Context* ctx, PS2Runtime* runtime) { recordRequest(runtime, rdram, ctx, 0x296078u, 8); }

void soundEnvironment(Side& side) {
  v1::registerTree(side.runtime);  // the real functions again: an earlier case may have left a recorder where the next one needs the function
  SET_GPR_U32(&side.ctx, 28, kGlobals);
  side.runtime.registerFunction(0x297F70u, &recordRestart);
  side.runtime.registerFunction(0x2986F0u, &recordRestartFading);
  side.runtime.registerFunction(0x298668u, &recordStop);
  for (std::uint32_t i = 0; i < 9; ++i) side.mem.write32(kEventLog + 4 * i, 0);
}

std::uint32_t argumentAddress(const Side& side, unsigned n) { return GPR_U32(&side.ctx, 4 + n); }

// The lock byte of a voice (+0x66, the third byte of the word at +0x64): clear, or not.
void setLock(Side& side, Rng& rng, std::uint32_t voice, bool locked) {
  side.mem.write32(kVoices + voice * kVoiceStride + 0x64u, (rng.u32() & 0xFF00FFFFu) | (locked ? (1u + rng.below(255)) << 16 : 0u));
}

// A handle word at `handle` that holds `voice` (or not), plays (or not), and a voice record that names the handle as its owner (or not).
void setHandle(Side& side, Rng& rng, std::uint32_t handle, std::uint32_t voice, bool holds, bool playing, bool owned) {
  side.mem.write32(handle, (rng.u32() & 0xFFFFFF00u) | (voice << 2) | (holds ? 1u : 0u) | (playing ? 2u : 0u));
  side.mem.write32(kVoices + voice * kVoiceStride + 0x48u, owned ? handle : handle + 16u);
}

void handleFixup(Side& side, Rng& rng) {
  soundEnvironment(side);
  const std::uint32_t handle = argumentAddress(side, 0);
  const std::uint32_t voice = rng.below(kVoiceCount);
  setHandle(side, rng, handle, voice, rng.below(8) != 0, rng.coin(), rng.below(4) != 0);
  setLock(side, rng, voice, rng.below(4) == 0);
  if (rng.below(10) == 0) SET_GPR_U32(&side.ctx, 4, 0);
}
// A voice to release: its lock byte, its owner (a handle word in the window, or none) and the owner's word.
void releaseFixup(Side& side, Rng& rng) {
  soundEnvironment(side);
  const std::uint32_t voice = rng.below(kVoiceCount);
  SET_GPR_U32(&side.ctx, 4, voice);
  side.mem.write32(kVoices + voice * kVoiceStride + 0x48u, rng.below(4) == 0 ? 0u : kOwnerWords + 16u * rng.below(8));
  setLock(side, rng, voice, rng.coin());
}
void voiceGroupFixup(Side& side, Rng& rng) {
  soundEnvironment(side);
  const std::uint32_t voice = rng.below(kVoiceCount);
  static const std::uint32_t groups[] = {0, 1, 2, 3, 0x8001, 0xFFFF};  // a halfword, some negative: the group is compared sign-extended
  const std::uint32_t group = groups[rng.below(6)];
  SET_GPR_U32(&side.ctx, 4, voice);
  SET_GPR_S32(&side.ctx, 5, static_cast<std::int16_t>(group));
  side.mem.write32(kVoices + voice * kVoiceStride + 0x4Cu, (rng.u32() & 0xFFFF0000u) | (rng.below(3) != 0 ? group : (group + 1) & 0xFFFFu));
  side.mem.write32(kVoices + voice * kVoiceStride + 0x40u, rng.coin() ? 2u : rng.below(5));
  side.mem.write32(kStateTable + voice * 8u, rng.coin() ? 2u : rng.below(5));
}
void requestBitFixup(Side& side, Rng& rng) {
  soundEnvironment(side);
  SET_GPR_U32(&side.ctx, 4, rng.below(kVoiceCount));
  SET_GPR_U32(&side.ctx, 5, rng.below(3));
}
void channelFixup(Side& side, Rng& rng) {
  soundEnvironment(side);
  side.mem.fill_noise(kChannelTable, kChannelTableBytes, rng);
  const std::uint32_t channel = rng.below(3);  // the three streamed slots: the port refuses a channel past them (the original reads past the records, which no caller makes)
  const std::uint32_t token = rng.u32();
  setGlobal(side, -0x5624, token);
  const std::uint32_t flags[] = {1u, 0u, 0xFFu, 2u};
  side.mem.write32(kChannelTable + channel * 0x50u + 0x24u, (flags[rng.below(4)] << 24) | (rng.u32() & 0x00FFFFFFu));
  side.mem.write32(kChannelTable + channel * 0x50u + 0xCu, rng.coin() ? token : token ^ 1u);
  SET_GPR_U32(&side.ctx, 4, channel);
}
// The game's current channel and its handle word, for the three functions that read them.
void currentChannelFixup(Side& side, Rng& rng) {
  channelFixup(side, rng);
  const std::uint32_t channel = GPR_U32(&side.ctx, 4);
  setGlobal(side, -0x62D4, channel);
  const std::uint32_t voice = rng.below(kVoiceCount);
  const std::uint32_t handle = kGlobals - 0x5A10u;
  setHandle(side, rng, handle, voice, rng.below(4) != 0, rng.coin(), rng.below(4) != 0);
  if (rng.below(3) == 0) side.mem.write32(handle, side.mem.read32(handle) & ~1u);
  setLock(side, rng, voice, rng.below(4) == 0);
}
void restartFixup(Side& side, Rng& rng) {
  soundEnvironment(side);
  setGlobal(side, -0x62D4, rng.below(16));
  SET_GPR_U32(&side.ctx, 4, rng.u32());
  SET_GPR_U32(&side.ctx, 5, rng.u32());
}
std::int32_t rampFrames(Rng& rng) {
  static const std::int32_t frames[] = {-5, -1, 0, 1, 2, 7, 30, 59, 0x7FFFFFFF};  // the last wraps the counter
  return frames[rng.below(9)];
}
void rampFixup(Side& side, Rng& rng) {
  soundEnvironment(side);
  SET_GPR_U32(&side.ctx, 4, rng.below(8));
  SET_GPR_U32(&side.ctx, 5, rng.u32());
  SET_GPR_S32(&side.ctx, 6, rampFrames(rng));
}
void flaggedRampFixup(Side& side, Rng& rng) {
  soundEnvironment(side);
  SET_GPR_U32(&side.ctx, 4, rng.below(5));
  SET_GPR_S32(&side.ctx, 5, rampFrames(rng));
  setGlobal(side, -0x62D0, rng.u32());
}
void requestSlotFixup(Side& side, Rng& rng) {
  soundEnvironment(side);
  for (std::uint32_t slot = 0; slot < 8; ++slot) side.mem.write32(kRequestSlotTable + slot * 0x1Cu, rng.coin() ? 0u : 1u + rng.below(100));
  if (rng.below(6) == 0)
    for (std::uint32_t slot = 0; slot < 8; ++slot) side.mem.write32(kRequestSlotTable + slot * 0x1Cu, 1u + rng.below(100));
}
void soundEntryFixup(Side& side, Rng& rng) {
  soundEnvironment(side);
  static const std::int32_t ids[] = {0, 0x1F3F, 0x1F40, 0x1F41, 0x1F40 + 7, 0x1F40 + 63, -3};
  SET_GPR_S32(&side.ctx, 4, ids[rng.below(7)]);
}
void nodeRangeFixup(Side& side, Rng& rng) {
  soundEnvironment(side);
  const std::uint32_t count = 2 + rng.below(40);
  setGlobal(side, -0x592C, count);
  SET_GPR_U32(&side.ctx, 4, rng.below(count));
  SET_GPR_U32(&side.ctx, 5, rng.below(count));
  SET_GPR_U32(&side.ctx, 6, rng.below(count));
}
void pairFixup(Side& side, Rng& rng) {
  soundEnvironment(side);
  SET_GPR_U32(&side.ctx, 4, rng.below(0x100));
  SET_GPR_U32(&side.ctx, 5, rng.below(0x100));
}
void groupFixup(Side& side, Rng& rng) {
  soundEnvironment(side);
  SET_GPR_U32(&side.ctx, 4, rng.below(24));
}

// A voice with the fields the levels and the choice of a voice read: in use or free (one in `freeOneIn`, 0: never), a group below `groupLimit`, a
// pan under 256, a lock, a ramp, and a state-table word of 0 (one in `idleOneIn`, 0: never) or 1 or 2.
void setVoice(Side& side, Rng& rng, std::uint32_t voice, std::uint32_t freeOneIn, std::uint32_t idleOneIn, std::uint32_t groupLimit) {
  const std::uint32_t record = kVoices + voice * kVoiceStride;
  const bool free = freeOneIn != 0 && rng.below(freeOneIn) == 0;
  side.mem.write32(record + 0x44u, free ? 0xFFFFFFFFu : 1u + rng.below(5));
  side.mem.write32(record + 0x4Cu, (rng.u32() & 0xFFFF0000u) | rng.below(groupLimit));
  side.mem.write32(record + 0x54u, (rng.u32() & 0x0000FF00u) | rng.below(3) | (rng.below(256) << 16));  // the pan mode (a byte), the pan (the halfword at +0x56)
  side.mem.write32(record + 0x64u, (rng.u32() & 0xFF0000FFu) | (rng.below(8) << 8) | (rng.below(4) == 0 ? (1u + rng.below(255)) << 16 : 0u));
  side.mem.write32(record + 0x40u, rng.coin() ? 2u : rng.below(5));
  side.mem.write32(kStateTable + voice * 8u, idleOneIn != 0 && rng.below(idleOneIn) == 0 ? 0u : 1u + rng.below(2));
}
// The groups 0 to 3: a priority byte (at +1) under 6, a kind byte (at +2) under 4, a volume halfword (at +0xA). `equalPriorities` gives groups 1 to 3 the
// same priority, above group 0's, so that the voices of the other groups tie.
void groupTable(Side& side, Rng& rng, bool equalPriorities = false) {
  for (std::uint32_t group = 0; group < 4; ++group) {
    const std::uint32_t priority = equalPriorities ? (group == 0 ? 1u : 4u) : rng.below(6);
    side.mem.write32(kGroupTable + group * 0x18u, (rng.u32() & 0xFF0000FFu) | (rng.below(4) << 16) | (priority << 8));
  }
}
void levelsFixup(Side& side, Rng& rng) {
  soundEnvironment(side);
  side.mem.fill_noise(kPanTable, kPanTableBytes, rng);
  groupTable(side, rng);
  const std::uint32_t voice = rng.below(kVoiceCount);
  SET_GPR_U32(&side.ctx, 4, voice);
  setVoice(side, rng, voice, 6, 3, 4);
  setGlobal(side, -0x6330, rng.coin() ? 1u : 0u);
}
void setLevelsFixup(Side& side, Rng& rng) {
  levelsFixup(side, rng);
  SET_GPR_U32(&side.ctx, 5, rng.u32());
  SET_GPR_U32(&side.ctx, 6, rng.u32());
}
// The choice of a voice, in modes that make each rank decide: 0 all voices locked; 1 a mix with free and idle voices (the high ranks); 2 none free
// and none idle (ranks 3, 2 and 1 decide); 3 as 2 with no voice ending and the groups of equal priority, so that only the steal rule decides
// (and its tie); 4 as 3 with one voice that is ending.
// Returns the group the voices were made for.
std::uint32_t voiceWorld(Side& side, Rng& rng, std::uint32_t mode) {
  groupTable(side, rng, mode >= 6);
  const std::uint32_t group = mode >= 6 ? 0u : rng.below(4);
  for (std::uint32_t voice = 0; voice < kVoiceCount; ++voice) {
    const bool high = mode == 1 || mode == 5;
    setVoice(side, rng, voice, high ? 8 : 0, high ? 3 : 0, 4);
    const std::uint32_t lockWord = kVoices + voice * kVoiceStride + 0x64u;
    if (mode == 0) side.mem.write32(lockWord, side.mem.read32(lockWord) | 0x00010000u);
    else if (mode < 6) side.mem.write32(lockWord, side.mem.read32(lockWord) & 0xFF00FFFFu);
    if (mode >= 6) {  // nothing ending, voices in groups 1 to 3 only
      side.mem.write32(kVoices + voice * kVoiceStride + 0x40u, 1u);
      side.mem.write32(kStateTable + voice * 8u, 1u);
      side.mem.write32(kVoices + voice * kVoiceStride + 0x4Cu, 1u + rng.below(3));
    }
  }
  if (mode == 9) side.mem.write32(kVoices + rng.below(kVoiceCount) * kVoiceStride + 0x40u, 2u);  // one voice ending
  return group;
}
void pickFixup(Side& side, Rng& rng) {
  soundEnvironment(side);
  SET_GPR_U32(&side.ctx, 4, voiceWorld(side, rng, rng.below(10)));
  SET_GPR_U32(&side.ctx, 5, rng.below(256));
}
void newSoundFixup(Side& side, Rng& rng) {
  pickFixup(side, rng);
  side.runtime.registerFunction(0x296078u, &recordStartSound);
  SET_GPR_U32(&side.ctx, 6, rng.u32());
  SET_GPR_U32(&side.ctx, 7, rng.below(256));  // a3: the value the voice is chosen with
  SET_GPR_U32(&side.ctx, 8, rng.u32());
  SET_GPR_U32(&side.ctx, 10, rng.u32());
  std::uint32_t handle = 0;
  if (rng.below(4) != 0) {
    handle = kOwnerWords + 16u * rng.below(8);
    setHandle(side, rng, handle, rng.below(kVoiceCount), rng.below(4) != 0, rng.coin(), rng.below(4) != 0);
  }
  SET_GPR_U32(&side.ctx, 9, handle);
}

// The C library's state, behind the word at 0x3182CC, in the window.
void libraryRandom(Side& side, Rng& rng) {
  side.mem.write32(0x3182CCu, kOwnerWords + 0x200u);
  side.mem.write32(kOwnerWords + 0x200u + 0x58u, rng.u32());
}
// The record of sound group `group` (the record a sound id names): a start kind (+3), a spread (+4, one in three zero), a base pitch (+8) and the
// priority byte (+1) and kind byte (+2) the choice of a voice reads.
void setSoundGroup(Side& side, Rng& rng, std::uint32_t group) {
  const std::uint32_t record = kGroupTable + group * 0x18u;
  side.mem.write32(record, (rng.below(3) << 24) | (rng.below(4) << 16) | (rng.below(6) << 8) | (rng.u32() & 0xFFu));  // start kind +3, kind +2, priority +1
  side.mem.write32(record + 4u, rng.below(3) == 0 ? 0u : rng.below(6));
  side.mem.write32(record + 8u, (rng.u32() & 0xFFFF0000u) | rng.below(0x9000));  // the base pitch is the low half; the group's volume (+0xA) is noise
}
void startSoundFixup(Side& side, Rng& rng) {
  soundEnvironment(side);
  const std::uint32_t group = rng.below(4);
  voiceWorld(side, rng, rng.below(10));
  setSoundGroup(side, rng, group);
  libraryRandom(side, rng);
  side.mem.fill_noise(kPanTable, kPanTableBytes, rng);
  for (std::uint32_t ramp = 0; ramp < 8; ++ramp)  // the ramp records: the byte at +2 mutes the voice, half the time
    side.mem.write32(kRampTable + ramp * 10u, (rng.u32() & 0xFF00FFFFu) | (rng.coin() ? 0u : (1u + rng.below(255)) << 16));
  static const std::int32_t pitches[] = {-1, -1, 0, 0x3000, 0x7F00, 0x8000, 0x12345};
  SET_GPR_U32(&side.ctx, 4, group);
  SET_GPR_S32(&side.ctx, 5, pitches[rng.below(7)]);
  SET_GPR_U32(&side.ctx, 6, rng.u32());
  SET_GPR_U32(&side.ctx, 7, rng.u32());
  SET_GPR_U32(&side.ctx, 8, rng.u32());
  const std::uint32_t voice = rng.below(kVoiceCount);
  SET_GPR_U32(&side.ctx, 10, voice);
  SET_GPR_U32(&side.ctx, 11, rng.below(8));
  // the handle of the caller (or none), and the owner the voice had (the handle, another one in the window, or none)
  std::uint32_t handle = 0;
  if (rng.below(4) != 0) {
    handle = kOwnerWords + 16u * rng.below(8);
    setHandle(side, rng, handle, rng.below(kVoiceCount), rng.below(4) != 0, rng.coin(), rng.below(4) != 0);
  }
  SET_GPR_U32(&side.ctx, 9, handle);
  const std::uint32_t before = rng.below(4);
  const std::uint32_t owner = before == 0 ? 0u : before == 1 ? handle : kOwnerWords + 0x80u + 16u * rng.below(4);
  if (owner != 0 && owner != handle) setHandle(side, rng, owner, rng.coin() ? voice : rng.below(kVoiceCount), rng.below(4) != 0, rng.coin(), true);
  side.mem.write32(kVoices + voice * kVoiceStride + 0x48u, owner);
  setLock(side, rng, voice, false);
}

// The voice API (0x296E78, 0x296E00, 0x296BF8, 0x296E40, 0x296A30, 0x2968A8): the voices, the four groups with their sounds' records, the ramps, the pan weights, the
// generator's state, the voices' owners (handles in the window, or none: a word of noise is no pointer the game would leave) and the stereo word.
void voiceApiWorld(Side& side, Rng& rng) {
  soundEnvironment(side);
  voiceWorld(side, rng, rng.below(10));
  for (std::uint32_t group = 0; group < 4; ++group) setSoundGroup(side, rng, group);
  libraryRandom(side, rng);
  side.mem.fill_noise(kPanTable, kPanTableBytes, rng);
  for (std::uint32_t ramp = 0; ramp < 8; ++ramp) side.mem.write32(kRampTable + ramp * 10u, (rng.u32() & 0xFF00FFFFu) | (rng.coin() ? 0u : (1u + rng.below(255)) << 16));
  setGlobal(side, -0x6330, rng.coin() ? 1u : 0u);
  for (std::uint32_t voice = 0; voice < kVoiceCount; ++voice)
    side.mem.write32(kVoices + voice * kVoiceStride + 0x48u, rng.below(3) == 0 ? 0u : kOwnerWords + 16u * rng.below(8));
}
// A handle of the window (or none) that holds one voice, mostly playing and mostly owned by the voice.
std::uint32_t apiHandle(Side& side, Rng& rng, std::uint32_t voice) {
  if (rng.below(10) == 0) return 0;
  const std::uint32_t handle = kOwnerWords + 16u * rng.below(8);
  setHandle(side, rng, handle, voice, rng.below(8) != 0, rng.below(5) != 0, rng.below(5) != 0);
  return handle;
}
void groupPitchFixup(Side& side, Rng& rng) {
  voiceApiWorld(side, rng);
  SET_GPR_U32(&side.ctx, 4, rng.below(24));
}
void handleSetFixup(Side& side, Rng& rng) {
  voiceApiWorld(side, rng);
  SET_GPR_U32(&side.ctx, 4, apiHandle(side, rng, rng.below(kVoiceCount)));
  SET_GPR_U32(&side.ctx, 5, rng.u32());
  SET_GPR_U32(&side.ctx, 6, rng.u32());
}
void handlePanFixup(Side& side, Rng& rng) {
  voiceApiWorld(side, rng);
  const std::uint32_t voice = rng.below(kVoiceCount);
  SET_GPR_U32(&side.ctx, 4, apiHandle(side, rng, voice));
  SET_GPR_U32(&side.ctx, 5, rng.below(256));
  if (rng.below(4) != 0) {  // a voice that can be moved: not ending, in use
    side.mem.write32(kVoices + voice * kVoiceStride + 0x40u, 1u);
    side.mem.write32(kStateTable + voice * 8u, 1u);
  }
  writeByte(side, 0x1E37440u, rng.below(4) == 0 ? 1u : rng.below(3));
}
void swapFixup(Side& side, Rng& rng) {
  voiceApiWorld(side, rng);
  const std::uint32_t from = apiHandle(side, rng, rng.below(kVoiceCount)), to = apiHandle(side, rng, rng.below(kVoiceCount));
  SET_GPR_U32(&side.ctx, 4, rng.below(10) == 0 ? from : to);
  SET_GPR_U32(&side.ctx, 5, from);
}

// The game's sound requests (0x2A08E0, 0x2A0A50): the sound ids of each route, the tables the ids name, the request slots, the queue, the playing
// sound, the busy bytes and the range tables.
void requestWorld(Side& side, Rng& rng, std::int32_t id) {
  soundEnvironment(side);
  libraryRandom(side, rng);
  const std::uint32_t count = 2 + rng.below(40);
  setGlobal(side, -0x592C, count);
  side.mem.fill_noise(kSoundEntryTable, kSoundEntryBytes, rng);
  side.mem.fill_noise(0x1E36580u, 0xC40u + 0x700u, rng);  // the range table, the busy bytes and the node
  if (rng.below(4) != 0) side.mem.write32(kBusyBytes, 0u);
  if (rng.below(4) != 0) side.mem.write32(kBusyBytes + 0x70u, 0u);
  side.mem.write32(0x1DBFCF0u, rng.below(2));
  side.mem.write32(0x1E36810u, rng.below(6));
  for (std::uint32_t slot = 0; slot < 8; ++slot) side.mem.write32(kRequestSlotTable + slot * 0x1Cu, rng.below(5) == 0 ? 0u : 1u + rng.below(100));
  if (rng.below(8) == 0) side.mem.write32(kRequestSlotTable + rng.below(8) * 0x1Cu, 0u);
  if (id >= 0x1F40) side.mem.write32(kSoundEntryTable + static_cast<std::uint32_t>(id - 0x1F40) * 0x14u + 8u, rng.coin() ? 0u : rng.u32() | 1u);
  // the playing sound, its channel and handle, and the queue's start and end (pointers into the window, or none)
  channelFixup(side, rng);
  setGlobal(side, -0x62D4, GPR_U32(&side.ctx, 4));
  setGlobal(side, -0x5A04, static_cast<std::uint32_t>(static_cast<std::int32_t>(rng.below(12)) - 6));  // the playing sound's field, below and above the entries'
  setGlobal(side, -0x5A0C, rng.coin() ? 0u : rng.u32() | 1u);
  const std::uint32_t tail = rng.below(3) == 0 ? 0u : kOwnerWords + 0x100u + 0x20u * rng.below(4);
  setGlobal(side, -0x5A18, tail);
  setGlobal(side, -0x5A1C, tail == 0 ? 0u : rng.coin() ? tail : 0u);
  voiceWorld(side, rng, rng.below(10));
  // The requests start sounds through the ported 0x2963F0 and 0x296078 now, which read what the game keeps: the owner of every voice is a handle in
  // the window or none (a word of noise is no pointer the game would leave), and the ramp a request names is one of the eight.
  for (std::uint32_t voice = 0; voice < kVoiceCount; ++voice)
    side.mem.write32(kVoices + voice * kVoiceStride + 0x48u, rng.below(3) == 0 ? 0u : kOwnerWords + 16u * rng.below(8));
  // the game's handle, and the voice it holds with the owner that names it (after the owners above, which would overwrite that link)
  setHandle(side, rng, kGlobals - 0x5A10u, rng.below(kVoiceCount), rng.below(4) != 0, rng.coin(), rng.below(4) != 0);
  if (id >= 0 && id < 0x1F40) setSoundGroup(side, rng, static_cast<std::uint32_t>(id));  // after the groups 0 to 3 of the voice world
}
// A request for one of `ids` with random value and ramp.
template <std::size_t N>
void requestFixup(Side& side, Rng& rng, const std::int32_t (&ids)[N]) {
  const std::int32_t id = ids[rng.below(N)];
  requestWorld(side, rng, id);
  SET_GPR_S32(&side.ctx, 4, id);
  SET_GPR_U32(&side.ctx, 5, rng.u32());
  SET_GPR_U32(&side.ctx, 6, rng.below(8));
}
void startRequestFixup(Side& side, Rng& rng) {
  static const std::int32_t ids[] = {5, 0x1F3F, 0x1F40, 0x1F41, 0x1F46, 0x1F47, 0x1F48, 0x1F49, 0x1F50, 0x1F40 + 60};
  requestFixup(side, rng, ids);
}
void soundRequestFixup(Side& side, Rng& rng) {
  static const std::int32_t ids[] = {3, 0x10D, 0x10E, 0x120, 0x13C, 0x13D, 0x500, 0x1F3F, 0x1F40, 0x1F46, 0x1F4E, 0x1F4F, 0x1F50, 0x1F40 + 60};
  requestFixup(side, rng, ids);
}

// Whether a car has gone past a node (0x2138F0): a ring of 8 to 100 nodes, the node, two car nodes near it (the quarter of the ring is 2 to 25),
// the direction.
void crossingFixup(Side& side, Rng& rng) {
  soundEnvironment(side);
  static const std::uint32_t counts[] = {8, 16, 40, 100};
  const std::uint32_t count = counts[rng.below(4)];
  setGlobal(side, -0x592C, count);
  const std::uint32_t node = rng.below(count), reach = count / 3 + 1;
  const auto closeTo = [&](std::uint32_t center) { return (center + count + rng.below(2 * reach + 1) - reach) % count; };
  SET_GPR_U32(&side.ctx, 4, node);
  SET_GPR_U32(&side.ctx, 5, closeTo(node));
  SET_GPR_U32(&side.ctx, 6, closeTo(node));
  SET_GPR_U32(&side.ctx, 7, rng.coin() ? 0u : 1u + rng.below(2));
}

// The sound record and the calls of a player (0x216CC8): the car, the race and game words, the state words and the floats, with the nodes near the
// ones the calls check so that both outcomes of the crossing happen. The sound tables are those of a request (the calls ask 0x2A0A50).
void playerSoundFixup(Side& side, Rng& rng) {
  requestWorld(side, rng, 0x1F44);
  const std::uint32_t player = rng.below(2);  // the race's list of players holds two (the stage refuses a player beyond it)
  SET_GPR_U32(&side.ctx, 4, player);
  const std::uint32_t car = kCar;
  side.mem.write32(0x1DBFD18u + 4u * player, car);
  side.mem.write32(0x1DBFD54u + 4u * player, car);  // the race's list, which the snapshot reads
  const std::uint32_t count = side.mem.read32(kGlobals - 0x592Cu);
  const auto pick = [&](const auto& values) { return values[rng.below(static_cast<std::uint32_t>(std::size(values)))]; };
  const auto setCar = [&](std::uint32_t offset, std::uint32_t bits) { side.mem.write32(car + offset, bits); };
  const auto setFloat = [&](std::uint32_t offset, float value) { setCar(offset, f32_bits(value)); };
  static const std::uint32_t modes[] = {0, 0, 1, 1, 2};
  static const float slips[] = {-2000.0f, -996.0f, -1.0f, 0.5f}, laterals[] = {0.0f, 0.3f, -0.7f, 5.0f}, heights[] = {0.5f, 2.0f, 4.0f, 5.0f, -1.0f};
  static const float firsts[] = {-0.5f, 0.0f, 0.5f};
  static const std::uint32_t restarts[] = {0, 1, 2, 3, 4, 6, 0xA, 0x24, 0x82, 0x80000000u}, strengths[] = {0, 0x40, 0x1FF}, contacts[] = {0, 1, 2, 3, 6, 5};
  static const std::uint32_t gaps[] = {0, 2400, 2600, 5000}, laps[] = {1, 1, 2, 3, 4};
  setCar(0xE20, pick(modes));
  setFloat(0xD50, rng.coin() ? 0.0f : 3.0f);
  setFloat(0xD54, pick(slips));
  setFloat(0xD90, pick(laterals));
  setCar(0x3DA, rng.coin() ? 0u : 1u);
  setCar(0xE0C, pick(restarts));
  setCar(0x1E6, rng.coin() ? 0u : 1u);
  setCar(0xD5C, pick(strengths));
  setFloat(0x21C, 3.0f * static_cast<float>(1 + rng.below(8)));
  setFloat(0x1DC, pick(heights));
  setFloat(0x1D4, pick(firsts));
  setCar(0x1E4, rng.coin() ? 0u : 1u);
  setCar(0xC44, rng.below(5));
  for (std::uint32_t wheel = 0; wheel < 4; ++wheel) setCar(0x574u + wheel * 0x1E0u, pick(contacts));
  setCar(0xC64, rng.below(6));
  setCar(0xC68, rng.below(6));
  setCar(0xDB4, pick(gaps));
  setCar(0x204, pick(laps));
  setCar(0x208, 1 + rng.below(3));
  setCar(0x210, 1 + rng.below(3));
  const std::uint32_t lapsTotal = 1 + rng.below(5);
  side.mem.write32(0x1DBFD0Cu, lapsTotal);
  if (rng.below(3) == 0) setCar(0x204, lapsTotal);
  setCar(0x218, rng.coin() ? lapsTotal - 1 : rng.below(6));
  static const std::uint32_t raceModes[] = {0, 0, 0, 0, 1, 3, 6};
  side.mem.write32(0x1DBFCE0u, pick(raceModes));
  side.mem.write32(0x1DBFCF8u, rng.coin() ? 6u : 1u);
  side.mem.write32(0x1DBFD8Cu, rng.coin() ? 1u : 0u);
  side.mem.write32(0x1DC0044u, rng.coin() ? 0u : 5u);
  side.mem.write32(0x1DC004Cu, f32_bits(2.0f + static_cast<float>(rng.below(4))));
  const std::uint32_t direction = rng.coin() ? 0u : 1u;
  side.mem.write32(0x1DBFCF0u, direction);
  static const std::uint32_t gameModes[] = {3, 3, 3, 3, 2, 5};
  side.mem.write32(0x1DC0140u, pick(gameModes));
  side.mem.write32(0x1DC0BD8u, rng.below(8) == 0 ? 1u : 0u);
  for (std::uint32_t word = 0; word < 4; ++word) side.mem.write32(0x1DC0B40u + 4u * word, rng.below(3) == 0 ? 1u + rng.below(2) : 0u);
  for (std::uint32_t p = 0; p < 4; ++p) side.mem.write32(0x1DC0B50u + 4u * p, rng.below(3) == 0 ? 0x258u + rng.below(3) : rng.below(100));
  setGlobal(side, -0x79BC, f32_bits(255.0f));
  setGlobal(side, -0x79B8, f32_bits(3.0f));
  setGlobal(side, -0x79B4, f32_bits(0.05f));
  setGlobal(side, -0x79B0, f32_bits(128.0f));
  setGlobal(side, -0x79C0, f32_bits(0.5f));  // the snapshot's threshold
  const std::uint32_t start = rng.below(count);
  side.mem.write32(0x1DBFD00u, start);
  // the nodes: near the one the halfway call checks (start + half the ring) or the one the final call checks (start + the ring less or plus 200)
  const std::uint32_t halfway = (start + count / 2 + count) % count;
  const std::uint32_t last = (start + (direction != 0 ? count - 200u % count : count + 200u % count)) % count;
  const std::uint32_t target = rng.coin() ? halfway : last;
  const auto closeTo = [&](std::uint32_t center) { return (center + count + rng.below(5) - 2) % count; };
  setCar(0x1C0, closeTo(target));
  setCar(0x1BC, closeTo(target));
  if (rng.below(4) == 0) {  // the second halfway call: the first made, first standing, past the half of the laps, the place kept for about 600 ticks
    side.mem.write32(0x1DBFCE0u, 0u);
    side.mem.write32(0x1DC0140u, 3u);
    side.mem.write32(0x1DC0BD8u, 0u);
    side.mem.write32(0x1DC0B4Cu, 1u);
    side.mem.write32(0x1DC0B50u + 4u * player, 0x257u + rng.below(4));
    side.mem.write32(0x1DBFD0Cu, lapsTotal);
    setCar(0x204, lapsTotal);
    setCar(0x208, 1u);
    setCar(0x210, 1u);
    setCar(0xC68, 3u);
    setCar(0xC64, 3u);
  }
}

// The small helpers of the sound levels (sim/sound_master.h, slice Q3d-1): the master volume, the ramps' level and activity, the level the options give a ramp, the reverb
// depth targets, the level of a voice a handle holds, a fading handle and the music's ramp.
constexpr std::uint32_t kFadingHandles = kGlobals - 0x5A00u, kLevelChoices = kGlobals - 0x62F0u, kLevelTable = 0x1E37468u;  // the handles and the choices are gp's words

void writeHalfword(Side& side, std::uint32_t address, std::uint32_t value) {
  writeByte(side, address, value);
  writeByte(side, address + 1, value >> 8);
}
void masterVolumeFixup(Side& side, Rng& rng) {
  voiceApiWorld(side, rng);
  SET_GPR_U32(&side.ctx, 4, rng.u32());
  SET_GPR_U32(&side.ctx, 5, rng.u32());
}
void rampLevelFixup(Side& side, Rng& rng) {
  voiceApiWorld(side, rng);
  SET_GPR_U32(&side.ctx, 4, rng.below(8));
  SET_GPR_U32(&side.ctx, 5, rng.u32());
}
void optionTable(Side& side, Rng& rng) {
  for (std::uint32_t ramp = 0; ramp < 4; ++ramp) {
    writeByte(side, kLevelChoices + ramp, rng.below(16));
    for (std::uint32_t choice = 0; choice < 16; ++choice) side.mem.write32(kLevelTable + ramp * 0x40u + choice * 4u, rng.u32());
  }
}
void optionLevelFixup(Side& side, Rng& rng) {
  soundEnvironment(side);
  optionTable(side, rng);
  SET_GPR_U32(&side.ctx, 4, rng.below(5));
}
void reverbDepthFixup(Side& side, Rng& rng) {
  voiceApiWorld(side, rng);
  SET_GPR_U32(&side.ctx, 4, rng.below(2));
  SET_GPR_U32(&side.ctx, 5, rng.u32());
  SET_GPR_U32(&side.ctx, 6, rng.u32());
  SET_GPR_U32(&side.ctx, 7, rng.below(3) == 0 ? 0xFFFFFFFFu : rng.below(4) == 0 ? rng.u32() : rng.below(8));
}
// A voice that a handle in the window holds, with a pan mode and levels near the fade's step.
std::uint32_t levelHandle(Side& side, Rng& rng, std::uint32_t handle, std::uint32_t fade) {
  const std::uint32_t voice = rng.below(kVoiceCount);
  setHandle(side, rng, handle, voice, rng.below(8) != 0, rng.below(6) != 0, rng.below(5) != 0);
  side.mem.write32(handle, (side.mem.read32(handle) & 0xFFFFFu) | (fade << 20));
  const std::uint32_t at = kVoices + voice * kVoiceStride;
  writeByte(side, at + 0x54u, rng.coin() ? 0u : 1u);
  const std::uint32_t volumes[] = {rng.below(0x200), 0xFFFFu - rng.below(0x200), rng.below(0x10000), 0x16Cu, 0xFE93u + rng.below(0x100)};
  side.mem.write32(at + 0x58u, (rng.u32() & 0xFFFF0000u) | volumes[rng.below(5)]);
  side.mem.write32(at + 0x5Cu, (rng.u32() & 0xFFFF0000u) | volumes[rng.below(5)]);
  return voice;
}
std::uint32_t someFade(Rng& rng) {
  static const std::uint32_t fades[] = {1, 1, 2, 2, 0, 3, 0xFFF};
  return fades[rng.below(7)];
}
void handleLevelFixup(Side& side, Rng& rng) {
  voiceApiWorld(side, rng);
  const std::uint32_t handle = kOwnerWords + 16u * rng.below(8);
  levelHandle(side, rng, handle, someFade(rng));
  SET_GPR_U32(&side.ctx, 4, rng.below(10) == 0 ? 0u : handle);
}
void fadingHandleFixup(Side& side, Rng& rng) {
  handleLevelFixup(side, rng);
}
void fadingHandlesFixup(Side& side, Rng& rng) {
  voiceApiWorld(side, rng);
  for (std::uint32_t n = 0; n < 5; ++n) levelHandle(side, rng, kFadingHandles + 8u * n, someFade(rng));
}
void musicLevelFixup(Side& side, Rng& rng) {
  currentChannelFixup(side, rng);
  optionTable(side, rng);
  static const std::uint32_t ids[] = {0x136, 0x139, 0x13C, 0x13D, 0x135, 0x1F4D, 0x1F4E, 0x1F4F, 0x100, 0x1F4C};
  setGlobal(side, -0x5A08, ids[rng.below(10)]);
  setGlobal(side, -0x62D0, rng.below(3) == 0 ? 1u : rng.below(4));
  const float scale = 0.3f + static_cast<float>(rng.below(120)) / 100.0f;
  setGlobal(side, -0x6D2C, f32_bits(scale));
  const std::uint32_t choice = rng.below(3) == 0 ? rng.below(16) : 3u + rng.below(8);
  writeByte(side, kLevelChoices + 1u, choice);
  const std::uint32_t option = side.mem.read32(kLevelTable + 2u * 0x40u + ((side.mem.read32(kLevelChoices) >> 16) & 0xFFu) * 4u) & 0xFFFFu;
  const std::uint32_t level = rng.below(3) == 0 ? option : rng.below(3) == 0 ? static_cast<std::uint32_t>(static_cast<float>(option) * scale) & 0xFFFFu : rng.u32() & 0xFFFFu;
  side.mem.write32(kRampTable + 20u, (side.mem.read32(kRampTable + 20u) & 0x00FF0000u) | (rng.coin() ? 0u : (1u + rng.below(255)) << 24) | level);
}

// The announcer's queue (sim/announcer_queue.h, 0x2A0C90 and the slot's removal 0x2A0768): a doubly linked list of request slots (0x1D9C730, 0x1C bytes each), the queue's start and
// end (gp - 0x5A1C, gp - 0x5A18), the idle count (gp - 0x5A04), the sound entries (0x1E31E40, 0x14 bytes: the third word and the field) and the groups' priorities and waits (the
// halfword at +6). The request to start (0x2A08E0) is a recorder on both sides.
constexpr std::uint32_t kGroupWaitCount = 24u;

void recordStartRequest(std::uint8_t* rdram, R5900Context* ctx, PS2Runtime* runtime) {
  const std::uint32_t count = runtime->guestLoad<std::uint32_t>(rdram, kEventLog + 4 * 8);
  if (count < 3) {
    for (unsigned n = 0; n < 3; ++n) runtime->guestStore<std::uint32_t>(rdram, kEventLog + 4 * (9 + 3 * count + n), GPR_U32(ctx, 4 + n));
  }
  runtime->guestStore<std::uint32_t>(rdram, kEventLog + 4 * 8, count + 1u);
  ctx->pc = GPR_U32(ctx, 31);
}

// The groups' waits and priorities and the entries' third words and fields, small so that both sides of each comparison are met.
void queueTables(Side& side, Rng& rng) {
  for (std::uint32_t group = 0; group < kGroupWaitCount; ++group) {
    const std::uint32_t at = kGroupTable + group * 0x18u;
    writeHalfword(side, at + 6u, rng.below(14));
    writeByte(side, at + 1u, rng.coin() ? 0u : 1u + rng.below(3));
  }
  for (std::uint32_t entry = 0; entry < 80; ++entry) {
    const std::uint32_t at = kSoundEntryTable + entry * 0x14u;
    side.mem.write32(at + 8u, rng.coin() ? 0u : rng.u32() | 1u);
    side.mem.write32(at + 0xCu, rng.below(14));  // the wait limit the queue reads
    side.mem.write32(at + 0x10u, rng.below(14));  // the field 0x2A0A20 returns
  }
}

// A queue of `count` slots in a random order of the eight, linked both ways, the start and end of the queue and the others free; the ids of groups or of entries, the ages small.
void queueFixup(Side& side, Rng& rng) {
  voiceApiWorld(side, rng);
  queueTables(side, rng);
  std::uint32_t order[8] = {0, 1, 2, 3, 4, 5, 6, 7};
  for (std::uint32_t i = 7; i > 0; --i) std::swap(order[i], order[rng.below(i + 1)]);
  const std::uint32_t count = rng.below(9);
  const auto slot = [](std::uint32_t n) { return kRequestSlotTable + n * 0x1Cu; };
  for (std::uint32_t n = 0; n < 8; ++n) {
    side.mem.write32(slot(n), 0);
    side.mem.write32(slot(n) + 0x14u, 0);
    side.mem.write32(slot(n) + 0x18u, 0);
  }
  for (std::uint32_t i = 0; i < count; ++i) {
    const std::uint32_t at = slot(order[i]);
    side.mem.write32(at, 1);
    side.mem.write32(at + 4u, rng.coin() ? rng.below(kGroupWaitCount) : 8000u + rng.below(80));
    side.mem.write32(at + 8u, rng.below(14));
    side.mem.write32(at + 0xCu, rng.u32());
    side.mem.write32(at + 0x10u, rng.u32());
    side.mem.write32(at + 0x14u, i == 0 ? 0u : slot(order[i - 1]));
    side.mem.write32(at + 0x18u, i + 1 == count ? 0u : slot(order[i + 1]));
  }
  setGlobal(side, -0x5A1C, count == 0 ? 0u : slot(order[0]));
  setGlobal(side, -0x5A18, count == 0 ? 0u : slot(order[count - 1]));
  static const std::uint32_t idles[] = {0, 1, 3, 7, 12, 0xFFFE, 0xFFFF};
  setGlobal(side, -0x5A04, idles[rng.below(7)]);
}

void queueStepFixup(Side& side, Rng& rng) {
  queueFixup(side, rng);
  currentChannelFixup(side, rng);
  queueTables(side, rng);
  side.runtime.registerFunction(0x2A08E0u, &recordStartRequest);
  side.mem.write32(kEventLog + 4 * 8, 0);
}

// One slot taken out of a queue.
void queueUnlinkFixup(Side& side, Rng& rng) {
  queueFixup(side, rng);
  SET_GPR_U32(&side.ctx, 4, kRequestSlotTable + rng.below(8) * 0x1Cu);  // a slot that is in the queue or is not: the free ones have no neighbours
}

}  // namespace

void soundWorldFixup(Side& side, Rng& rng) {
  voiceApiWorld(side, rng);
}
void soundHandleFixup(Side& side, Rng& rng, std::uint32_t handle, std::uint32_t voice, bool holds, bool playing, bool owned) {
  setHandle(side, rng, handle, voice, holds, playing, owned);
}

bool soundShape(std::uint32_t address, Shape* shape) {
  switch (address) {
    case 0x293f20:
      *shape = {.fixup = &groupFixup, .result_gprs = 1u << 2, .regions = {{{kGroupTable, kGroupTableBytes}}}};
      return true;
    case 0x293f00:
      *shape = {.fixup = &groupFixup, .result_gprs = 1u << 2, .regions = {{{kGroupTable, kGroupTableBytes}}}};
      return true;
    case 0x295cc8:
      *shape = {.fixup = &pairFixup, .result_gprs = 1u << 2};
      return true;
    case 0x295d00:
      *shape = {.fixup = &voiceGroupFixup, .result_gprs = 1u << 2, .regions = {{{kSoundRegion, kSoundRegionBytes}}}};
      return true;
    case 0x295fb8:
      *shape = {.fixup = &requestBitFixup, .regions = {{{kSoundRegion, kSoundRegionBytes}}}};
      return true;
    case 0x296710:
      *shape = {.pointer_arguments = 1, .fixup = &handleFixup, .result_gprs = 1u << 2, .regions = {{{kSoundRegion, kSoundRegionBytes}}}};
      return true;
    case 0x296760:
      *shape = {.fixup = &releaseFixup, .result_gprs = 1u << 2, .regions = {{{kSoundRegion, kSoundRegionBytes}}}};
      return true;
    case 0x296848: case 0x2967d8:
      *shape = {.pointer_arguments = 1, .fixup = &handleFixup, .result_gprs = 1u << 2, .regions = {{{kSoundRegion, kSoundRegionBytes}}}};
      return true;
    case 0x294440:
      *shape = {.fixup = &masterVolumeFixup, .regions = {{{kSoundRegion, kSoundRegionBytes}}}};
      return true;
    case 0x294d20:
      *shape = {.fixup = &rampLevelFixup, .regions = {{{kSoundRegion, kSoundRegionBytes}}}};
      return true;
    case 0x294e68: case 0x294e88:
      *shape = {.fixup = &rampLevelFixup, .result_gprs = 1u << 2, .regions = {{{kSoundRegion, kSoundRegionBytes}}}};
      return true;
    case 0x299388:
      *shape = {.fixup = &optionLevelFixup, .result_gprs = 1u << 2};
      return true;
    case 0x295c58:
      *shape = {.fixup = &reverbDepthFixup, .regions = {{{kSoundRegion, kSoundRegionBytes}}}};
      return true;
    case 0x2a0818:
      *shape = {.fixup = &currentChannelFixup, .result_gprs = 1u << 2, .regions = {{{kSoundRegion, kSoundRegionBytes}, {kChannelTable, kChannelTableBytes}}}};
      return true;
    case 0x294e00:
      *shape = {.fixup = &handleLevelFixup, .result_gprs = 1u << 2, .regions = {{{kSoundRegion, kSoundRegionBytes}}}};
      return true;
    case 0x2a2238:
      *shape = {.fixup = &fadingHandleFixup, .regions = {{{kSoundRegion, kSoundRegionBytes}}}};
      return true;
    case 0x2a2308:
      *shape = {.fixup = &fadingHandlesFixup, .regions = {{{kSoundRegion, kSoundRegionBytes}}}};
      return true;
    case 0x2a0590:
      *shape = {.fixup = &musicLevelFixup, .regions = {{{kSoundRegion, kSoundRegionBytes}, {kChannelTable, kChannelTableBytes}}}};
      return true;
    case 0x2a0c90:
      *shape = {.fixup = &queueStepFixup, .regions = {{{kSoundRegion, kSoundRegionBytes}, {kChannelTable, kChannelTableBytes}, {kRequestSlotTable, kRequestSlotBytes}}}};
      return true;
    case 0x2a0768:
      *shape = {.fixup = &queueUnlinkFixup, .regions = {{{kRequestSlotTable, kRequestSlotBytes}}}};
      return true;
    case 0x296f70:
      *shape = {.fixup = &channelFixup, .result_gprs = 1u << 2, .regions = {{{kChannelTable, kChannelTableBytes}}}};
      return true;
    case 0x294d40:
      *shape = {.fixup = &rampFixup, .regions = {{{kSoundRegion, kSoundRegionBytes}}}};
      return true;
    case 0x299418:
      *shape = {.fixup = &flaggedRampFixup, .regions = {{{kSoundRegion, kSoundRegionBytes}}}};
      return true;
    case 0x2a0730:
      *shape = {.fixup = &requestSlotFixup, .result_gprs = 1u << 2, .regions = {{{kRequestSlotTable, kRequestSlotBytes}}}};
      return true;
    case 0x2a0a20:
      *shape = {.fixup = &soundEntryFixup, .result_gprs = 1u << 2, .regions = {{{kSoundEntryTable, kSoundEntryBytes}}}};
      return true;
    case 0x2a0858:
      *shape = {.fixup = &currentChannelFixup, .result_gprs = 1u << 2, .regions = {{{kChannelTable, kChannelTableBytes}}}};
      return true;
    case 0x2a0898:
      *shape = {.fixup = &currentChannelFixup, .regions = {{{kSoundRegion, kSoundRegionBytes}, {kChannelTable, kChannelTableBytes}}}};
      return true;
    case 0x2a13d0: case 0x2a13f0:
      *shape = {.fixup = &restartFixup};
      return true;
    case 0x299108:
      *shape = {.fixup = &nodeRangeFixup, .result_gprs = 1u << 2};
      return true;
    case 0x294038:
      *shape = {.fixup = &levelsFixup, .regions = {{{kSoundRegion, kSoundRegionBytes}}}};
      return true;
    case 0x295d60:
      *shape = {.fixup = &pickFixup, .result_gprs = 1u << 2, .regions = {{{kSoundRegion, kSoundRegionBytes}}}};
      return true;
    case 0x296d30:
      *shape = {.fixup = &setLevelsFixup, .result_gprs = 1u << 2, .regions = {{{kSoundRegion, kSoundRegionBytes}}}};
      return true;
    case 0x2963f0:
      *shape = {.fixup = &newSoundFixup, .result_gprs = 1u << 2, .regions = {{{kSoundRegion, kSoundRegionBytes}}}};
      return true;
    case 0x296078:
      *shape = {.fixup = &startSoundFixup, .result_gprs = 1u << 2, .regions = {{{kSoundRegion, kSoundRegionBytes}}}};
      return true;
    case 0x2a08e0:
      *shape = {.fixup = &startRequestFixup, .result_gprs = 1u << 2, .regions = {{{kSoundRegion, kSoundRegionBytes}}}};
      return true;
    case 0x2a0a50:
      *shape = {.fixup = &soundRequestFixup, .result_gprs = 1u << 2, .regions = {{{kSoundRegion, kSoundRegionBytes}, {kRequestSlotTable, kRequestSlotBytes}}}};
      return true;
    case 0x296e78:
      *shape = {.fixup = &groupPitchFixup, .result_gprs = 1u << 2, .regions = {{{kGroupTable, kGroupTableBytes}}}};
      return true;
    case 0x296e00: case 0x296bf8: case 0x296e40:
      *shape = {.fixup = &handleSetFixup, .regions = {{{kSoundRegion, kSoundRegionBytes}}}};
      return true;
    case 0x296a30:
      *shape = {.fixup = &handlePanFixup, .regions = {{{kSoundRegion, kSoundRegionBytes}}}};
      return true;
    case 0x2968a8:
      *shape = {.fixup = &swapFixup, .regions = {{{kSoundRegion, kSoundRegionBytes}}}};
      return true;
    case 0x2138f0:
      *shape = {.fixup = &crossingFixup, .result_gprs = 1u << 2};
      return true;
    case 0x216cc8:
      *shape = {.fixup = &playerSoundFixup, .regions = {{{0x1E36820u, 0x240u}, {0x1E373B0u, 0x1C0u}, {0x1DC0B40u, 0x20u}, {kSoundRegion, kSoundRegionBytes}}}, };
      return true;
    default: return false;
  }
}

// The extra entry of 0x296D30 (0x296DA0: a voice and a volume).
bool soundExtraEntryShape(std::uint32_t address, unsigned index, Shape* shape) {
  if (address != 0x296d30 || index != 0) return false;
  *shape = {.fixup = &setLevelsFixup, .result_gprs = 1u << 2, .entry_pc = 0x296DA0u, .regions = {{{kSoundRegion, kSoundRegionBytes}}}};
  return true;
}

}  // namespace kamata::v1::v0case
