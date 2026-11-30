#pragma once
// The sound voices and what asks for them in guest memory: the layout (sim/sound_voice.h, docs/behaviour/fields-sound.md). 48 voice records of
// 0x70 bytes from 0x01D72570, a word of state for each voice from 0x01D72340 (8 bytes each), the words of start and stop request bits at
// 0x01D73A70, ramps of 10 bytes from 0x01D73AD0, the groups from 0x01D73B70 (0x18 bytes), the streamed channels from 0x01D7BD80 (0x50
// bytes), the request slots of the game from 0x01D9C730 (0x1C bytes) and the table of sound entries from 0x01E31E40 (0x14 bytes).
// The current channel, the playing sound and its handle word are game data reached through gp. The operations on this layout are in
// sound_map.h.
#include <cstdint>

#include "sim/sound_channel.h"

namespace kamata::v1 {

namespace sound_memory {
constexpr std::uint32_t kVoices = 0x1D72570, kVoiceStride = 0x70;
constexpr std::uint32_t kVoiceLeft = 0x08, kVoiceRight = 0x0A, kVoiceUpdateBits = 0x04, kVoiceKey = 0x40, kVoiceSlot = 0x44, kVoiceOwner = 0x48,
                        kVoiceGroup = 0x4C, kVoicePanMode = 0x54, kVoicePan = 0x56, kVoiceVolume = 0x5A, kVoiceGivenLeft = 0x60, kVoiceGivenRight = 0x62,
                        kVoiceRamp = 0x65, kVoiceLocked = 0x66;
constexpr std::uint32_t kVoiceTargetLeft = 0x5C, kVoiceTargetRight = 0x5E, kVoiceTargetVolume = 0x58;  // what 0x296D30 and 0x296DA0 store (the roles are open)
constexpr std::uint32_t kVoicePitch = 0x16, kVoiceBaseNote = 0x18, kVoiceSample = 0x1C, kVoiceEnvelope = 0x3A,  // the envelope's two words, side by side
                        kVoiceFlag = 0x64, kVoiceSilentTicks = 0x50;
constexpr std::uint32_t kStateTable = 0x1D72340, kStateStride = 8;
// The reverb of each half of the voices (0x30 bytes each; its `voicesOff` and `voicesOn` are where 0x295FB8 records a request) and the master volume record.
constexpr std::uint32_t kReverbs = 0x1D73A70, kReverbStride = 0x30;
constexpr std::uint32_t kReverbFlags = 0x00, kReverbMode = 0x04, kReverbDepthLeft = 0x08, kReverbDepthRight = 0x0A, kReverbDelay = 0x0C, kReverbFeedback = 0x10,
                        kReverbTargetLeft = 0x18, kReverbTargetRight = 0x1C, kReverbVoicesOff = 0x24, kReverbVoicesOn = 0x28;
constexpr std::uint32_t kCommon = 0x1D72540, kCommonFields = 0, kCommonLeft = 4, kCommonRight = 6;
constexpr std::uint32_t kStateAge = 4;
constexpr std::uint32_t kRamps = 0x1D73AD0, kRampStride = 10;
constexpr std::uint32_t kRampMutes = 2, kRampCurrent = 0, kRampActive = 3, kRampCounter = 4, kRampStep = 6, kRampTarget = 8;
constexpr std::uint32_t kGroups = 0x1D73B70, kGroupStride = 0x18, kGroupPriority = 1, kGroupKind = 2, kGroupVolume = 0xA, kGroupStartKind = 3, kGroupPitchSpread = 4, kGroupWaitLimit = 6, kGroupBasePitch = 8, kGroupBaseNote = 0xC,
                        kGroupSample = 0x10, kGroupEnvelope = 0x14;  // the envelope's two words, side by side
constexpr std::uint32_t kPanTable = 0x310958;  // 128 halfwords
constexpr std::uint32_t kChannels = 0x1D7BD80, kChannelStride = 0x50;
// What the streams keep beside the records: the driver's record the callbacks write the page address into (voice entries of 0x10 bytes, the address at +0x14: the entry of slot s is voice 23 - s of the core), the
// words the refill compares the page with (0x310A58, one for each slot) and the state of the two disc reads.
constexpr std::uint32_t kStreamTable = 0x30C258;  // the executable's table of archive entries: the streams' first sectors and lengths (16 bytes a row)
constexpr std::uint32_t kStreamDriverRecord = 0x1D7BE80, kStreamEntryStride = 0x10, kStreamEntryAddress = 0x14, kStreamPreviousSent = 0x310A58, kStreamDiscRead = 0x334370;
// The words the flow's start works from: the stream id, the disc buffer's size and address (absolute), the options' levels of the streams (a table, then gp - these), the archive's base (gp - this).
constexpr std::uint32_t kStreamId = 0x3343D0, kStreamBufferSize = 0x3343D4, kStreamBufferBase = 0x3343D8, kStreamTrackLevels = 0x1E36798, kStreamMusicLevel = 0x62E4, kStreamCueLevel = 0x62E0, kStreamArchiveBase = 0x5A84;
inline std::uint32_t streamSentAddress(std::uint32_t slot) { return kStreamDriverRecord + kStreamEntryStride * (23 - slot) + kStreamEntryAddress; }
constexpr std::uint32_t kRequestSlots = 0x1D9C730, kRequestSlotStride = 0x1C;
constexpr std::uint32_t kSoundEntries = 0x1E31E40, kSoundEntryStride = 0x14, kSoundEntryField = 0x10;
// gp - these: the token a channel's word is compared with, the current channel, the game's flag word, the handle word of the current
// channel.
constexpr std::uint32_t kRingCount = 0x592C;  // gp - this: the nodes of the course ring
constexpr std::uint32_t kDriverOff = 0x632C, kFollowCount = 0x5620;  // gp - these
constexpr std::uint32_t kChannelToken = 0x5624, kCurrentChannel = 0x62D4, kFlagWord = 0x62D0, kCurrentHandle = 0x5A10, kStereo = 0x6330;
// The sound the game is playing and the queue of requests (also gp - these): its entry's field, its id, the word set with it, the queue's start and end.
constexpr std::uint32_t kCurrentEntryField = 0x5A04, kCurrentSoundId = 0x5A08, kCurrentWaitWord = 0x5A0C, kQueueEnd = 0x5A18, kQueueStart = 0x5A1C;
// A request slot: [0] in use, [4] the sound id, [8] cleared, [0xC] the volume, [0x10] the ramp (assumed from what 0x2A08E0 does with them), [0x14] the link back, [0x18] the link forward.
constexpr std::uint32_t kSlotInUse = 0, kSlotId = 4, kSlotCleared = 8, kSlotVolume = 0xC, kSlotRamp = 0x10, kSlotPrevious = 0x14, kSlotNext = 0x18;
constexpr std::uint32_t kEntryFirstWord = 0, kEntrySecondWord = 4, kEntryThirdWord = 8, kEntryAgeLimit = 0xC;  // the words of a sound entry the requests use
constexpr std::uint32_t kRangeStride = 8;  // the two words of a range
// The bytes and the halfword that say (assumed) the course position is busy, and the table of ranges (0x1E36580 + direction * 0x38 + selector * 8).
constexpr std::uint32_t kBusyByte = 0x1E373D0, kBusySignedByte = 0x1E37440, kPositionNode = 0x1E373B4, kRangeSelector = 0x1E36810, kRanges = 0x1E36580, kRangeDirectionStride = 0x38;

inline std::uint32_t soundEntryAddress(std::int32_t id) { return kSoundEntries + static_cast<std::uint32_t>(id - sim::kSoundTableFirstId) * kSoundEntryStride; }
inline std::uint32_t voiceAddress(std::int32_t voice) { return kVoices + static_cast<std::uint32_t>(voice) * kVoiceStride; }
inline std::uint32_t stateWordAddress(std::int32_t voice) { return kStateTable + static_cast<std::uint32_t>(voice) * kStateStride; }
inline std::uint32_t requestSlotAddress(std::int32_t slot) { return kRequestSlots + static_cast<std::uint32_t>(slot) * kRequestSlotStride; }
inline std::uint32_t groupAddress(std::int32_t group) { return kGroups + static_cast<std::uint32_t>(group) * kGroupStride; }
inline std::uint32_t channelAddress(std::int32_t channel) { return kChannels + static_cast<std::uint32_t>(channel) * kChannelStride; }
inline std::uint32_t reverbAddress(std::int32_t half) { return kReverbs + static_cast<std::uint32_t>(half) * kReverbStride; }
inline std::uint32_t rampAddress(std::int32_t ramp) { return kRamps + static_cast<std::uint32_t>(ramp) * kRampStride; }
}  // namespace sound_memory

}  // namespace kamata::v1
