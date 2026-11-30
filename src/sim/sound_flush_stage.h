#pragma once
// The sound flush (0x294F08, with 0x294B00, 0x294230, 0x294C98 and 0x294EA8; docs/behaviour/fields-sound.md 15 to 17): the function the main loop runs at the end of the
// cars' sound, before the update tree, every tick. It turns what the tree and the cars' sound code left in the voices (the key a voice is asked for, the fields that changed,
// the reverb requests, the reverb's and the master volume's records) into the events a consumer plays, moves the voices' levels, the reverb depth and the ramps one step, and
// lets go the voices the mixer no longer plays. The original packs this into a command buffer for its driver; here every command is a `SoundEvent` by meaning, in the
// order the original builds them: for each half of the voices its reverb, the master volume, the fields of each voice, then the keys off and the keys on.
//
// Not here, and to come: the streams (0x298008 and 0x2971F8, which the original runs before it closes the buffer: K4 piece Q4) and the cars' sound in space, which runs
// before it (0x29F990 up to its call: piece Q3, which leaves its results in the voice records this stage reads).
#include <cstdint>

#include "sim/sim_fault.h"
#include "sim/sound_event.h"
#include "sim/sound_flush.h"
#include "sim/sound_levels.h"
#include "sim/sound_record.h"
#include "sim/sound_report.h"
#include "sim/sound_state.h"
#include "sim/sound_tables.h"
#include "sim/sound_voice.h"
#include "sim/sound_voice_stage.h"

namespace kamata::sim {

namespace sound_flush_detail {

inline constexpr std::uint32_t kReverbModeBit = 1u << 0, kReverbLeftBit = 1u << 1, kReverbRightBit = 1u << 2;
inline constexpr std::uint32_t kCommonKnownFields = 0x1003;

// The voices of a half named by a mask of its bits, in ascending order.
template <class Emit>
void forEachVoice(std::int32_t half, std::uint32_t mask, Emit&& emit) {
  if ((mask >> kVoicesPerHalf) != 0) throw SimFault("sound flush: a mask names a voice beyond its half");
  for (std::int32_t bit = 0; bit < kVoicesPerHalf; ++bit)
    if ((mask >> bit & 1u) != 0) emit(half * kVoicesPerHalf + bit);
}

// 0x294B00: a half's reverb.
template <SoundTables Tables, class Sink>
void flushReverb(Tables& tables, std::int32_t half, Sink& sink) {
  SoundReverb& reverb = tables.reverb(half);
  if ((reverb.flags & kReverbModeBit) != 0) sink(SoundEvent{ReverbMode{half, reverb.mode, reverb.delay, reverb.feedback}});
  if (static_cast<std::int32_t>(reverb.depthLeft) != reverb.targetLeft) {
    reverb.flags |= kReverbLeftBit;
    reverb.depthLeft = steppedDepth(reverb.depthLeft, reverb.targetLeft);
  }
  if (static_cast<std::int32_t>(reverb.depthRight) != reverb.targetRight) {
    reverb.flags |= kReverbRightBit;
    reverb.depthRight = steppedDepth(reverb.depthRight, reverb.targetRight);
  }
  if ((reverb.flags & (kReverbLeftBit | kReverbRightBit)) != 0) sink(SoundEvent{ReverbDepth{half, reverb.depthLeft, reverb.depthRight}});
  const std::uint32_t off = reverb.voicesOff & ~reverb.voicesOn;
  reverb.voicesOff = 0;
  forEachVoice(half, off, [&](std::int32_t voice) { sink(SoundEvent{VoiceReverb{voice, false}}); });
  const std::uint32_t on = reverb.voicesOn;
  reverb.voicesOn = 0;
  forEachVoice(half, on, [&](std::int32_t voice) { sink(SoundEvent{VoiceReverb{voice, true}}); });
  reverb.flags = 0;
}

// 0x294230: a voice in use has its volume (pan mode 0) or its two given levels (mode 1) moved toward their targets, and its levels worked out (0x294038). False for a voice
// not in use.
template <SoundTables Tables, class PanTable>
bool followVoiceLevels(Tables& tables, std::int32_t voice, PanTable panTable) {
  SoundVoice& v = tables.voice(voice);
  if (!voiceInUse(v.slot)) return false;
  const bool muted = tables.ramp(v.ramp).mutes == 1;
  if (v.panMode == kPanFromPosition) {
    v.volume = followedVolume(v.volume, v.targetVolume, tables.globals().followCount, muted);
  } else if (v.panMode == kPanGiven) {
    const GivenLevels followed = followedGivenLevels({v.givenLeft, v.givenRight}, {v.targetLeft, v.targetRight}, muted);
    v.givenLeft = followed.left;
    v.givenRight = followed.right;
  }
  updateVoiceLevels(tables, voice, panTable);
  return true;
}

// The event for a voice's changed fields: the fields the game's pending-change word names, with the values the record holds.
inline VoiceChange changeOf(const SoundVoice& v, std::int32_t voice) {
  VoiceChange change{};
  change.voice = voice;
  change.fields = fieldsOfUpdateBits(v.updateBits);
  if (change.fields.left) change.left = v.left;
  if (change.fields.right) change.right = v.right;
  if (change.fields.note) change.note = v.pitch;
  if (change.fields.baseNote) change.baseNote = v.baseNote;
  if (change.fields.sample) change.sample = v.sample;
  change.envelope = core::withHalvesOf(change.envelope, v.envelope, change.fields.attackDecay, change.fields.sustainRelease);
  return change;
}

// The handle that owns a voice that is let go of lets go of it too, when it still holds this voice.
template <SoundTables Tables>
void unlinkOwnerOfEndedVoice(Tables& tables, SoundVoice& v, std::int32_t voice) {
  if (v.owner == 0) return;
  SoundHandle& owner = tables.handle(v.owner);
  if ((owner.word & kHandleHolds) == 0 || heldVoice(owner.word) != voice) return;
  owner.word = unlinkedHandle(owner.word);
  v.owner = 0;
}

// What the flush does about the end of voice `voice` (the code after its fields are sent). True when the voice is to be keyed off.
template <SoundTables Tables>
bool endOfVoice(Tables& tables, SoundVoice& v, std::int32_t voice) {
  const bool hasOwner = v.owner != 0;
  const bool ownerPlays = hasOwner && (tables.handle(v.owner).word & kHandlePlaying) != 0;
  const VoiceEnd end = voiceEndStep(v.locked != 0, tables.stateWord(voice).word, hasOwner, ownerPlays, v.flag, v.silentTicks);
  v.silentTicks = end.silentTicks;
  if (!end.release) return false;
  v.slot = kVoiceSlotFree;
  unlinkOwnerOfEndedVoice(tables, v, voice);
  return end.keyOff;
}

// 0x294C98: the voices of a mask are marked with what the flush asked of them, and their age starts again.
template <SoundTables Tables>
void markAsked(Tables& tables, std::int32_t half, std::uint32_t mask, std::int32_t status) {
  forEachVoice(half, mask, [&](std::int32_t voice) {
    tables.stateWord(voice).word = status;
    tables.stateWord(voice).age = 0;
  });
}

// A half's reverb and the master volume, which the original sends before the half's first voice.
template <SoundTables Tables, class Sink>
void flushHalfHeader(Tables& tables, std::int32_t half, Sink& sink) {
  flushReverb(tables, half, sink);
  SoundCommon& common = tables.common();
  if (common.fields == 0) return;
  if ((common.fields & ~kCommonKnownFields) != 0) throw SimFault("sound flush: the master volume's mask names a field this stage has no meaning for");
  sink(SoundEvent{MasterVolume{half, common.fields, common.left, common.right}});
  if (half == 1) common.fields = 0;
}

// The keys a half's voices were asked for, as bits of the half (bit n for its voice n).
struct KeyMasks {
  std::uint32_t on = 0, off = 0;
};

// One voice: its key joins the masks, its levels are followed, its changed fields are sent, its end is checked; the key and the pending-change word are cleared.
template <SoundTables Tables, class PanTable, class Sink>
void flushVoice(Tables& tables, std::int32_t voice, PanTable panTable, KeyMasks& keys, Sink& sink) {
  SoundVoice& v = tables.voice(voice);
  const std::uint32_t bit = std::uint32_t{1} << (voice % kVoicesPerHalf);
  if (v.key == kKeyOff) keys.off |= bit;
  else if (v.key == kKeyOn) keys.on |= bit;
  if (followVoiceLevels(tables, voice, panTable)) v.slot = kVoiceSlotUsed;
  if (v.slot == kVoiceSlotUsed && v.updateBits != 0 && v.key != kKeyOff) sink(SoundEvent{changeOf(v, voice)});
  v.updateBits = 0;
  if (voiceInUse(v.slot) && endOfVoice(tables, v, voice)) keys.off |= bit;
  v.key = 0;
  if (voiceInUse(v.slot)) v.slot = 0;
}

// The keys of a half: those off (less those on) and those on, and the state word of each voice set to what was asked of it.
template <SoundTables Tables, class Sink>
void flushKeys(Tables& tables, std::int32_t half, KeyMasks keys, Sink& sink) {
  keys.off &= ~keys.on;
  forEachVoice(half, keys.off, [&](std::int32_t voice) { sink(SoundEvent{VoiceKey{voice, false}}); });
  markAsked(tables, half, keys.off, kStatusEnded);
  forEachVoice(half, keys.on, [&](std::int32_t voice) { sink(SoundEvent{VoiceKey{voice, true}}); });
  markAsked(tables, half, keys.on, kStatusOn);
}

}  // namespace sound_flush_detail

// 0x294F08, from its start to its end, for a driver that takes commands (`SoundGlobals::driverOff` zero). `report` is what the mixer said of each voice in reply to the
// previous batch; `sink` takes each event in the order the original builds the commands.
template <SoundTables Tables, class PanTable, class Sink>
void flushSound(Tables& tables, const SoundReport& report, PanTable panTable, Sink&& sink) {
  using namespace sound_flush_detail;
  if (tables.globals().driverOff != 0) return;
  for (const std::uint8_t byte : report.voices)
    if (byte > kReportMax) throw SimFault("sound flush: the mixer's report holds a byte that is no state of a voice");
  for (std::int32_t half = 0; half < 2; ++half) {
    flushHalfHeader(tables, half, sink);
    KeyMasks keys;
    for (std::int32_t voice = half * kVoicesPerHalf; voice < (half + 1) * kVoicesPerHalf; ++voice) flushVoice(tables, voice, panTable, keys, sink);
    flushKeys(tables, half, keys, sink);
  }
  for (std::int32_t voice = 0; voice < kVoiceCount; ++voice) agedStatus(tables.stateWord(voice), report.voices[static_cast<std::size_t>(voice)]);
  for (std::int32_t ramp = 0; ramp < static_cast<std::int32_t>(kSoundRampCount); ++ramp) stepRamp(tables.ramp(ramp));
}

}  // namespace kamata::sim
