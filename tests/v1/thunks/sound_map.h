#pragma once
// The field maps of the sound allocator's records (docs/behaviour/fields-sound.md, simstate.md 4 and 7): where each member of the records of
// sim/sound_record.h sits in the game's memory, built on the offsets of sound_fields.h, and GuestSoundTables, the view the stages are given:
// each record is read from guest memory when a stage first asks for it and the fields that changed are stored when the thunk is done. The
// classes are the best known (assumed): what the tree only reads and nothing in it writes is External (the sound bank, the channel functions and
// the driver write it) or Data (the sound bank's constants).
#include <array>

#include "field_map.h"
#include "lazy_records.h"
#include "record_io.h"
#include "segment_record.h"
#include "sim/course.h"
#include "sim/sound_channel_stage.h"
#include "sim/sound_ramp_stage.h"
#include "sim/sound_request_stage.h"
#include "sim/sound_record.h"
#include "sim/sound_start_stage.h"
#include "sim/sound_tables.h"
#include "sim/sound_voice_stage.h"
#include "sound_fields.h"

namespace kamata::v1 {

namespace sound_map_detail {
constexpr std::uint32_t kGlobalsBase = 0x6330;  // the block of the globals starts at gp - this
constexpr std::uint32_t at(std::uint32_t fromGp) { return kGlobalsBase - fromGp; }
}  // namespace sound_map_detail

// The block starts this many bytes below the global pointer (the data-section words of global_words_map.h lie inside it: records_test).
inline constexpr std::uint32_t kSoundGlobalsBelowGp = sound_map_detail::kGlobalsBase;

// The bytes of the globals' block: from gp - 0x6330 to the last word, the cars' sound count (gp - 0x5620).
inline constexpr std::uint32_t kSoundGlobalsBlockBytes = sound_map_detail::kGlobalsBase - sound_memory::kFollowCount + 4;

inline constexpr auto kSoundVoiceMap = std::to_array<FieldEntry>({
    KAMATA_FIELD(sim::SoundVoice, updateBits, sound_memory::kVoiceUpdateBits, State),
    KAMATA_FIELD(sim::SoundVoice, left, sound_memory::kVoiceLeft, State),
    KAMATA_FIELD(sim::SoundVoice, right, sound_memory::kVoiceRight, State),
    KAMATA_FIELD(sim::SoundVoice, pitch, sound_memory::kVoicePitch, Output),
    KAMATA_FIELD(sim::SoundVoice, baseNote, sound_memory::kVoiceBaseNote, Output),
    KAMATA_FIELD(sim::SoundVoice, sample.bank, sound_memory::kVoiceSample, Output),  // the four bytes of the sound memory address in a loaded image (a reference is made of them by the V4 test)
    KAMATA_FIELD(sim::SoundVoice, sample.sample, sound_memory::kVoiceSample + 2, Output),
    KAMATA_ENVELOPE(sim::SoundVoice, envelope, sound_memory::kVoiceEnvelope, Output),  // the two words the driver reads, decoded
    KAMATA_FIELD(sim::SoundVoice, key, sound_memory::kVoiceKey, State),
    KAMATA_FIELD(sim::SoundVoice, slot, sound_memory::kVoiceSlot, State),
    KAMATA_FIELD(sim::SoundVoice, owner, sound_memory::kVoiceOwner, State),
    KAMATA_FIELD(sim::SoundVoice, silentTicks, sound_memory::kVoiceSilentTicks, State),
    KAMATA_FIELD(sim::SoundVoice, group, sound_memory::kVoiceGroup, State),
    KAMATA_FIELD(sim::SoundVoice, pan, sound_memory::kVoicePan, State),
    KAMATA_FIELD(sim::SoundVoice, targetVolume, sound_memory::kVoiceTargetVolume, Output),
    KAMATA_FIELD(sim::SoundVoice, volume, sound_memory::kVoiceVolume, State),
    KAMATA_FIELD(sim::SoundVoice, targetLeft, sound_memory::kVoiceTargetLeft, Output),
    KAMATA_FIELD(sim::SoundVoice, targetRight, sound_memory::kVoiceTargetRight, Output),
    KAMATA_FIELD(sim::SoundVoice, givenLeft, sound_memory::kVoiceGivenLeft, State),
    KAMATA_FIELD(sim::SoundVoice, givenRight, sound_memory::kVoiceGivenRight, State),
    KAMATA_FIELD(sim::SoundVoice, panMode, sound_memory::kVoicePanMode, State),
    KAMATA_FIELD(sim::SoundVoice, flag, sound_memory::kVoiceFlag, Output),
    KAMATA_FIELD(sim::SoundVoice, ramp, sound_memory::kVoiceRamp, State),
    KAMATA_FIELD(sim::SoundVoice, locked, sound_memory::kVoiceLocked, External),
});
static_assert(validMap<sound_memory::kVoiceStride>(kSoundVoiceMap, sizeof(sim::SoundVoice), alignof(sim::SoundVoice)));

inline constexpr auto kVoiceStateWordMap = std::to_array<FieldEntry>({
    KAMATA_FIELD(sim::VoiceStateWord, word, 0, State),
    KAMATA_FIELD(sim::VoiceStateWord, age, sound_memory::kStateAge, State),
});
static_assert(validMap<sound_memory::kStateStride>(kVoiceStateWordMap, sizeof(sim::VoiceStateWord), alignof(sim::VoiceStateWord)));

inline constexpr auto kSoundRampMap = std::to_array<FieldEntry>({
    KAMATA_FIELD(sim::SoundRamp, current, sound_memory::kRampCurrent, External),
    KAMATA_FIELD(sim::SoundRamp, mutes, sound_memory::kRampMutes, External),
    KAMATA_FIELD(sim::SoundRamp, active, sound_memory::kRampActive, Output),
    KAMATA_FIELD(sim::SoundRamp, counter, sound_memory::kRampCounter, Output),
    KAMATA_FIELD(sim::SoundRamp, step, sound_memory::kRampStep, Output),
    KAMATA_FIELD(sim::SoundRamp, target, sound_memory::kRampTarget, Output),
});
static_assert(validMap<sound_memory::kRampStride>(kSoundRampMap, sizeof(sim::SoundRamp), alignof(sim::SoundRamp)));

inline constexpr auto kSoundReverbMap = std::to_array<FieldEntry>({
    KAMATA_FIELD(sim::SoundReverb, flags, sound_memory::kReverbFlags, State),
    KAMATA_FIELD(sim::SoundReverb, mode, sound_memory::kReverbMode, State),
    KAMATA_FIELD(sim::SoundReverb, depthLeft, sound_memory::kReverbDepthLeft, State),
    KAMATA_FIELD(sim::SoundReverb, depthRight, sound_memory::kReverbDepthRight, State),
    KAMATA_FIELD(sim::SoundReverb, delay, sound_memory::kReverbDelay, State),
    KAMATA_FIELD(sim::SoundReverb, feedback, sound_memory::kReverbFeedback, State),
    KAMATA_FIELD(sim::SoundReverb, targetLeft, sound_memory::kReverbTargetLeft, State),
    KAMATA_FIELD(sim::SoundReverb, targetRight, sound_memory::kReverbTargetRight, State),
    KAMATA_FIELD(sim::SoundReverb, voicesOff, sound_memory::kReverbVoicesOff, State),
    KAMATA_FIELD(sim::SoundReverb, voicesOn, sound_memory::kReverbVoicesOn, State),
});
static_assert(validMap<sound_memory::kReverbStride>(kSoundReverbMap, sizeof(sim::SoundReverb), alignof(sim::SoundReverb)));

inline constexpr auto kSoundCommonMap = std::to_array<FieldEntry>({
    KAMATA_FIELD(sim::SoundCommon, fields, sound_memory::kCommonFields, State),
    KAMATA_FIELD(sim::SoundCommon, left, sound_memory::kCommonLeft, State),
    KAMATA_FIELD(sim::SoundCommon, right, sound_memory::kCommonRight, State),
});
static_assert(validMap<8>(kSoundCommonMap, sizeof(sim::SoundCommon), alignof(sim::SoundCommon)));

inline constexpr auto kSoundGroupMap = std::to_array<FieldEntry>({
    KAMATA_FIELD(sim::SoundGroup, priority, sound_memory::kGroupPriority, Data),
    KAMATA_FIELD(sim::SoundGroup, kind, sound_memory::kGroupKind, Data),
    KAMATA_FIELD(sim::SoundGroup, startKind, sound_memory::kGroupStartKind, Data),
    KAMATA_FIELD(sim::SoundGroup, pitchSpread, sound_memory::kGroupPitchSpread, Data),
    KAMATA_FIELD(sim::SoundGroup, waitLimit, sound_memory::kGroupWaitLimit, Data),
    KAMATA_FIELD(sim::SoundGroup, sample.bank, sound_memory::kGroupSample, Data),
    KAMATA_FIELD(sim::SoundGroup, sample.sample, sound_memory::kGroupSample + 2, Data),
    KAMATA_FIELD(sim::SoundGroup, basePitch, sound_memory::kGroupBasePitch, Data),
    KAMATA_FIELD(sim::SoundGroup, volume, sound_memory::kGroupVolume, External),
    KAMATA_FIELD(sim::SoundGroup, baseNote, sound_memory::kGroupBaseNote, Data),
    KAMATA_ENVELOPE(sim::SoundGroup, envelope, sound_memory::kGroupEnvelope, Data),  // the two words of the bank's tone, decoded
});
static_assert(validMap<sound_memory::kGroupStride>(kSoundGroupMap, sizeof(sim::SoundGroup), alignof(sim::SoundGroup)));

// The record of a streamed slot (docs/behaviour/streams.md 2): the fields the callbacks and the channel functions read and write; the others of its 0x50 bytes are the driver's.
inline constexpr auto kSoundChannelMap = std::to_array<FieldEntry>({
    KAMATA_FIELD(sim::StreamSlot, stride, 0x04, State),
    KAMATA_FIELD(sim::StreamSlot, base, 0x0C, State),
    KAMATA_FIELD(sim::StreamSlot, buffer, 0x10, State),
    KAMATA_FIELD(sim::StreamSlot, clipPlace, 0x18, State),
    KAMATA_FIELD(sim::StreamSlot, blocksLoaded, 0x1C, State),
    KAMATA_FIELD(sim::StreamSlot, blocks, 0x1E, State),
    KAMATA_FIELD(sim::StreamSlot, cursor, 0x2C, State),
    KAMATA_FIELD(sim::StreamSlot, readStart, 0x30, State),
    KAMATA_FIELD(sim::StreamSlot, end, 0x34, State),
    KAMATA_FIELD(sim::StreamSlot, bufferPages, 0x38, State),
    KAMATA_FIELD(sim::StreamSlot, bufferBase, 0x3C, State),
    KAMATA_FIELD(sim::StreamSlot, startStride, 0x40, State),
    KAMATA_FIELD(sim::StreamSlot, loopTo, 0x44, State),
    KAMATA_FIELD(sim::StreamSlot, position, 0x22, State),
    KAMATA_FIELD(sim::StreamSlot, length, 0x24, State),
    KAMATA_FIELD(sim::StreamSlot, phase, 0x48, State),
    KAMATA_FIELD(sim::StreamSlot, phaseLength, 0x4A, State),
    KAMATA_FIELD(sim::StreamSlot, open, 0x00, State),
    KAMATA_FIELD(sim::StreamSlot, repeat, 0x14, State),
    KAMATA_FIELD(sim::StreamSlot, memoryClip, 0x15, State),
    KAMATA_FIELD(sim::StreamSlot, half, 0x20, State),
    KAMATA_FIELD(sim::StreamSlot, changed, 0x26, State),
    KAMATA_FIELD(sim::StreamSlot, state, 0x27, State),
    KAMATA_FIELD(sim::StreamSlot, disc, 0x28, State),
    KAMATA_FIELD(sim::StreamSlot, readHalf, 0x4D, State),
    KAMATA_FIELD(sim::StreamSlot, channelOffset, 0x4E, State),
    KAMATA_FIELD(sim::StreamSlot, run, 0x4F, State),
});
static_assert(validMap<sound_memory::kChannelStride>(kSoundChannelMap, sizeof(sim::StreamSlot), alignof(sim::StreamSlot)));

inline constexpr auto kRequestSlotMap = std::to_array<FieldEntry>({
    KAMATA_FIELD(sim::RequestSlot, inUse, sound_memory::kSlotInUse, State),
    KAMATA_FIELD(sim::RequestSlot, id, sound_memory::kSlotId, State),
    KAMATA_FIELD(sim::RequestSlot, age, sound_memory::kSlotCleared, State),
    KAMATA_FIELD(sim::RequestSlot, volume, sound_memory::kSlotVolume, State),
    KAMATA_FIELD(sim::RequestSlot, ramp, sound_memory::kSlotRamp, State),
    KAMATA_FIELD(sim::RequestSlot, previous, sound_memory::kSlotPrevious, State),
    KAMATA_FIELD(sim::RequestSlot, next, sound_memory::kSlotNext, State),
});
static_assert(validMap<sound_memory::kRequestSlotStride>(kRequestSlotMap, sizeof(sim::RequestSlot), alignof(sim::RequestSlot)));

inline constexpr auto kSoundEntryMap = std::to_array<FieldEntry>({
    KAMATA_FIELD(sim::SoundEntry, firstWord, sound_memory::kEntryFirstWord, Data),
    KAMATA_FIELD(sim::SoundEntry, secondWord, sound_memory::kEntrySecondWord, Data),
    KAMATA_FIELD(sim::SoundEntry, uncuttable, sound_memory::kEntryThirdWord, Data),
    KAMATA_FIELD(sim::SoundEntry, ageLimit, sound_memory::kEntryAgeLimit, Data),
    KAMATA_FIELD(sim::SoundEntry, waitLimit, sound_memory::kSoundEntryField, Data),
});
static_assert(validMap<sound_memory::kSoundEntryStride>(kSoundEntryMap, sizeof(sim::SoundEntry), alignof(sim::SoundEntry)));

inline constexpr auto kSoundHandleMap = std::to_array<FieldEntry>({
    KAMATA_FIELD(sim::SoundHandle, word, 0, State),
});
static_assert(validMap<4>(kSoundHandleMap, sizeof(sim::SoundHandle), alignof(sim::SoundHandle)));

// The globals: words of the data section addressed from gp, the block starting at gp - 0x6330. The game's handle word (gp - 0x5A10) is not
// in it: it is a handle like the others.
inline constexpr auto kSoundGlobalsMap = std::to_array<FieldEntry>({
    KAMATA_FIELD(sim::SoundGlobals, stereo, sound_map_detail::at(sound_memory::kStereo), External),
    KAMATA_FIELD(sim::SoundGlobals, currentChannel, sound_map_detail::at(sound_memory::kCurrentChannel), State),
    KAMATA_FIELD(sim::SoundGlobals, musicHeld, sound_map_detail::at(sound_memory::kFlagWord), State),
    KAMATA_FIELD(sim::SoundGlobals, channelToken, sound_map_detail::at(sound_memory::kChannelToken), External),
    KAMATA_FIELD(sim::SoundGlobals, queueStart, sound_map_detail::at(sound_memory::kQueueStart), State),
    KAMATA_FIELD(sim::SoundGlobals, queueEnd, sound_map_detail::at(sound_memory::kQueueEnd), State),
    KAMATA_FIELD(sim::SoundGlobals, waitWord, sound_map_detail::at(sound_memory::kCurrentWaitWord), State),
    KAMATA_FIELD(sim::SoundGlobals, soundId, sound_map_detail::at(sound_memory::kCurrentSoundId), State),
    KAMATA_FIELD(sim::SoundGlobals, idleTicks, sound_map_detail::at(sound_memory::kCurrentEntryField), State),
    KAMATA_FIELD(sim::SoundGlobals, driverOff, sound_map_detail::at(sound_memory::kDriverOff), External),
    KAMATA_FIELD(sim::SoundGlobals, followCount, sound_map_detail::at(sound_memory::kFollowCount), External),
});
static_assert(validMap<kSoundGlobalsBlockBytes>(kSoundGlobalsMap, sizeof(sim::SoundGlobals), alignof(sim::SoundGlobals)));

// The game's table of 128 pan weights (halfwords), read as the levels ask for them.
inline auto soundPanTable(Call& call) {
  return [&call](std::uint32_t i) -> std::uint16_t { return call.readU16(sound_memory::kPanTable + 2 * i); };
}

// The tables as the stages ask for them (sim/sound_tables.h). A handle can be anywhere a caller keeps one, except on the bytes of another record
// of the call: the stages would see two copies of them (simstate.md 7.5), which the alias guard reports.
class GuestSoundTables {
 public:
  explicit GuestSoundTables(Call& call)
      : call_(call), guard_(call), voices_(call, guard_), stateWords_(call, guard_), ramps_(call, guard_), groups_(call, guard_), channels_(call, guard_),
        slots_(call, guard_), entries_(call, guard_), handles_(call, guard_), globals_(call, guard_), reverbs_(call, guard_), common_(call, guard_) {}

  sim::SoundVoice& voice(std::int32_t n) { return voices_.at(sound_memory::voiceAddress(n)); }
  sim::VoiceStateWord& stateWord(std::int32_t n) { return stateWords_.at(sound_memory::stateWordAddress(n)); }
  sim::SoundRamp& ramp(std::int32_t n) { return ramps_.at(sound_memory::rampAddress(n)); }
  const sim::SoundGroup& group(std::int32_t n) { return groups_.at(sound_memory::groupAddress(n)); }
  // The three slots, read whole (the stages read a slot's state and word; the writes are the channel functions', which the thunks call). Read again after such a call.
  sim::StreamState& streams() {
    if (!streamsRead_) {
      for (std::size_t s = 0; s < sim::kStreamSlotCount; ++s) streams_.slots[s] = channels_.at(sound_memory::channelAddress(static_cast<std::int32_t>(s)));
      streamsRead_ = true;
    }
    return streams_;
  }
  sim::RequestSlot& requestSlot(std::int32_t n) { return slots_.at(sound_memory::requestSlotAddress(n)); }
  const sim::SoundEntry& entry(std::int32_t id) { return entries_.at(sound_memory::soundEntryAddress(id)); }
  sim::SoundHandle& handle(sim::HandleRef ref) { return handles_.at(ref); }
  sim::SoundGlobals& globals() { return globals_.at(call_.globalPointer() - sound_map_detail::kGlobalsBase); }
  sim::SoundReverb& reverb(std::int32_t half) { return reverbs_.at(sound_memory::reverbAddress(half)); }
  sim::SoundCommon& common() { return common_.at(sound_memory::kCommon); }
  sim::HandleRef gameHandle() const { return call_.globalPointer() - sound_memory::kCurrentHandle; }
  // A request slot of the queue is named by its guest address.
  sim::SlotRef slotRef(std::int32_t n) const { return sound_memory::requestSlotAddress(n); }
  sim::RequestSlot& slotAt(sim::SlotRef ref) { return slots_.at(ref); }

  // The guard the records of this call are registered with (a draw of the library's random state is registered with it too).
  AliasGuard& guard() { return guard_; }

  void flush() {
    voices_.flush();
    stateWords_.flush();
    ramps_.flush();
    slots_.flush();
    handles_.flush();
    globals_.flush();
    reverbs_.flush();
    common_.flush();
  }  // the groups, channels and entries are only read

  // Every record read again, after a function outside the stages ran (flush first).
  void reload() {
    voices_.reload();
    stateWords_.reload();
    ramps_.reload();
    groups_.reload();
    channels_.reload();
    streamsRead_ = false;
    slots_.reload();
    entries_.reload();
    handles_.reload();
    globals_.reload();
    reverbs_.reload();
    common_.reload();
  }

 private:
  Call& call_;
  AliasGuard guard_;
  LazyRecords<sim::SoundVoice, kSoundVoiceMap> voices_;
  LazyRecords<sim::VoiceStateWord, kVoiceStateWordMap> stateWords_;
  LazyRecords<sim::SoundRamp, kSoundRampMap> ramps_;
  LazyRecords<sim::SoundGroup, kSoundGroupMap> groups_;
  LazyRecords<sim::StreamSlot, kSoundChannelMap> channels_;
  sim::StreamState streams_{};
  bool streamsRead_ = false;
  LazyRecords<sim::RequestSlot, kRequestSlotMap> slots_;
  LazyRecords<sim::SoundEntry, kSoundEntryMap> entries_;
  LazyRecords<sim::SoundHandle, kSoundHandleMap> handles_;
  LazyRecords<sim::SoundGlobals, kSoundGlobalsMap> globals_;
  LazyRecords<sim::SoundReverb, kSoundReverbMap> reverbs_;
  LazyRecords<sim::SoundCommon, kSoundCommonMap> common_;
};

static_assert(sim::SoundTables<GuestSoundTables>);

// What the game's requests take from the course and the front end (sim/sound_request_stage.h), read when asked for and never stored: the busy
// bytes, and whether the course position of the sound code is in the range the table gives for the course direction and the selector byte.
class GuestSoundCourse {
 public:
  explicit GuestSoundCourse(Call& call) : call_(call) {}

  bool busy() { return call_.readU8(sound_memory::kBusyByte) != 0 || call_.readS8(sound_memory::kBusySignedByte) != 0; }

  bool positionInRange() {
    using namespace sound_memory;
    const std::uint32_t range = kRanges + call_.readU32(kCourseDirectionWord) * kRangeDirectionStride + call_.readU8(kRangeSelector) * kRangeStride;
    const std::uint32_t first = call_.readU32(range), second = call_.readU32(range + 4);
    return sim::nodeInRingRange(call_.readU16(kPositionNode), static_cast<std::int32_t>(second), static_cast<std::int32_t>(first),
                                call_.readS32(call_.globalPointer() - kRingCount));
  }

 private:
  Call& call_;
};

}  // namespace kamata::v1
