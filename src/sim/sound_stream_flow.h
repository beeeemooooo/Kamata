#pragma once
// What the game's flow asks of the music (docs/behaviour/streams.md 4): start the stream of an id on the pair of slots 0 and 1 (`0x2A1118`, with the start `0x298390`, the ramp numbers
// `0x2982F8` and the levels `0x2A1010`), stop it (`0x2A13A0`, `0x2981D8`), tell a paused stream to go (`0x2A1360`, `0x298348`) and choose which two channels of a four-channel stream
// are heard (`0x2A12F0`, `0x2982B0`). The calls come from the screens and, in a race, from the flyover (intro_stage.h). What the driver is told is a `SoundEvent` by meaning
// (StreamDiscStart and the others); the original's disc reads at a stream's start are the state of the two reads (`StreamState::discRead`) and nothing else here.
#include <array>
#include <cstdint>
#include <span>

#include "sim/sim_fault.h"
#include "sim/sound_channel_stage.h"
#include "sim/sound_stream.h"
#include "sim/sound_stream_callbacks.h"
#include "sim/sound_stream_data.h"
#include "sim/sound_tables.h"
#include "sim/sound_voice_stage.h"

namespace kamata::sim {

// The slots of the music pair. The original keeps their numbers in two words the sound's set-up writes (0 and 1 in every run seen); the port takes them as these.
inline constexpr std::size_t kMusicSlotLeft = 0, kMusicSlotRight = 1;
// The ramp numbers the music's voices take by the id of the stream (0x2A1118): the fade ramp 4 for id 0x17, 3 for 0x16 and 0x18 to 0x25, 0 for 0x26, 2 for the others.
inline constexpr std::int32_t kMusicRampOfId23 = 4, kMusicRampFaded = 3, kMusicRampOfCue = 0, kMusicRampDefault = 2;
// The full scale of the options' words and of a ramp's level: what the music's level is for the ids that have no option, and where the fade of id 0x17 starts.
inline constexpr std::int32_t kFullLevelWord = 0xFFFF;

namespace stream_flow_detail {

inline std::int32_t channelsOfId(std::int32_t id) { return id == 3 || id == 5 ? 4 : 2; }

// The ramp a stream's voices take (0x2A1118).
inline std::int32_t rampOfId(std::int32_t id) {
  if (id == 0x17) return kMusicRampOfId23;
  if (id == 0x16 || static_cast<std::uint32_t>(id - 0x18) < 0xE) return kMusicRampFaded;
  if (id == 0x26) return kMusicRampOfCue;
  return kMusicRampDefault;
}

// The level word of a stream id (0x2A1010): the options' words, by the id's range. Ids from 0x2A on take full scale.
inline std::int32_t levelOfId(const StreamState& s, std::int32_t id) {
  if (id < 0x18) {
    if (id < 1 || static_cast<std::size_t>(id) > s.trackLevels.size()) throw SimFault("stream: an id below the table of levels");
    return s.trackLevels[static_cast<std::size_t>(id - 1)];
  }
  if (id <= 0x25) return s.musicLevel;
  if (id == 0x26) return s.cueLevel;
  if (id == 0x27 || id == 0x29) return s.trackLevels[1];
  if (id == 0x28) return s.trackLevels[4];
  return kFullLevelWord;
}

inline bool pairIsOpen(const StreamState& s) { return s.slots[kMusicSlotLeft].open != 0 && s.slots[kMusicSlotRight].open != 0; }

// 0x298390's size of a buffer half in sectors: `pages * channels / 16`, as the original rounds it (a shift, with 15 added first for a negative number).
inline std::int32_t halfSectors(std::int32_t pages, std::int32_t channels) {
  const std::int32_t product = pages * channels;
  return (product >= 0 ? product : product + 15) >> 4;
}

// What 0x298390 is given.
struct MusicPairStart {
  std::int32_t channels;       // a2: the channels of the stream
  std::int32_t channelLeft;    // a3: which channel of a row the left slot plays
  std::int32_t channelRight;   // t0: the right slot's
  std::uint32_t bufferBase;    // t1
  std::int32_t bufferPages;    // t2: the buffer's pages for a channel
  std::int32_t firstSector;    // the ninth argument: the stream's first sector
  std::int32_t sectors;        // the tenth: its length
  std::uint8_t run;            // the eleventh: whether it plays at once
  std::int32_t loopTo;         // the twelfth: where its cursor goes at its end
};

}  // namespace stream_flow_detail

// 0x298390: the pair of slots is set to play a disc stream. False (the original's 0) when a slot is not open.
inline bool startMusicPair(StreamState& streams, std::uint32_t token, const stream_flow_detail::MusicPairStart& a) {
  if (!stream_flow_detail::pairIsOpen(streams)) return false;  // 0x298390's test of the pair's open bytes: its result 0
  StreamSlot& left = streams.slots[kMusicSlotLeft];
  StreamSlot& right = streams.slots[kMusicSlotRight];
  if (left.disc == 1 && left.readHalf > 1) throw SimFault("stream: the half of a disc buffer is past the second");
  const std::int32_t half = left.disc == 1 ? left.readHalf ^ 1 : 0;
  const std::int32_t stride = a.channels << 8;
  const std::int32_t sectors = stream_flow_detail::halfSectors(a.bufferPages, a.channels);
  const auto common = [&](StreamSlot& s) {
    toSilence(s, token);
    s.position = 0;
    s.half = 0;
    s.changed = 0;
    s.disc = 1;
    s.bufferBase = a.bufferBase;
    s.phase = static_cast<std::int16_t>((half * a.bufferPages) / 2);
    s.phaseLength = static_cast<std::int16_t>(a.bufferPages);
    s.startStride = stride;
    s.readHalf = static_cast<std::uint8_t>(half);
    s.bufferPages = sectors;
    s.loopTo = a.loopTo;
    s.run = a.run;
  };
  common(left);
  left.stride = stride;
  left.readStart = a.firstSector;  // the right slot takes neither: it follows the left one's cursor in the original's callbacks only by the buffer it shares
  left.end = a.sectors;
  left.cursor = sectors;
  left.channelOffset = static_cast<std::int8_t>(a.channelLeft);
  common(right);
  right.stride = a.channels << 9;
  right.cursor = -1;
  right.channelOffset = static_cast<std::int8_t>(a.channelRight);
  askRead(streams, ReadRequest{half, a.firstSector, sectors, half * sectors});
  streams.discRead[static_cast<std::size_t>(half ^ 1)] = -2;
  return true;
}

// 0x2981D8: the pair goes silent and the reads are forgotten. False when a slot is not open.
inline bool stopMusicPair(StreamState& streams, std::uint32_t token) {
  if (!stream_flow_detail::pairIsOpen(streams)) return false;  // 0x2981D8's test of the pair's open bytes: its result 0
  for (const std::size_t index : {kMusicSlotLeft, kMusicSlotRight}) {
    StreamSlot& s = streams.slots[index];
    toSilence(s, token);
    s.position = 0;
    s.half = 0;
    s.changed = 0;
    s.disc = 0;
  }
  streams.discRead = {-2, -2};
  return true;
}

// 0x2982F8: the voice of an open slot takes ramp number `ramp`.
template <SoundTables Tables>
void setSlotRamp(Tables& tables, std::size_t slot, std::int32_t ramp) {
  if (tables.streams().slots[slot].open == 0) return;  // 0x2982F8's test of the record's open byte: a slot that is not open keeps its voice's ramp
  tables.voice(kStreamFirstVoice - static_cast<std::int32_t>(slot)).ramp = static_cast<std::uint8_t>(ramp);
}

// 0x2A1010: the levels of the music's two voices from the options' word of the id: the left voice takes it on the left, the right on the right.
template <SoundTables Tables, class PanTable>
void updateMusicLevels(Tables& tables, PanTable panTable) {
  StreamState& streams = tables.streams();
  if (streams.streamId == kNoStream) return;  // 0x2A1010's test of the stream id: with no stream started the levels are left
  if (!stream_flow_detail::pairIsOpen(streams)) throw SimFault("stream: the levels of a music pair that is not open");
  const std::int32_t level = stream_flow_detail::levelOfId(streams, streams.streamId);
  const std::uint16_t scaled = static_cast<std::uint16_t>((level << 14) >> 16);
  setVoicePair(tables, kStreamFirstVoice - static_cast<std::int32_t>(kMusicSlotLeft), scaled, 0, panTable);
  setVoicePair(tables, kStreamFirstVoice - static_cast<std::int32_t>(kMusicSlotRight), 0, scaled, panTable);
}

// 0x2A1118: stream id `id` of the table (archive entry `id - 1`) starts on the music pair, paused when `paused` (the flag is not 0). With no disc buffer it does nothing.
template <SoundTables Tables, class PanTable, class Sink>
void startMusicStream(Tables& tables, std::span<const StreamExtent> extents, std::int32_t id, bool paused, PanTable panTable, Sink&& sink) {
  StreamState& streams = tables.streams();
  if (streams.bufferBase == 0 || streams.bufferSize <= 0) return;  // 0x2A1118's test of the disc buffer: with none the call does nothing
  const std::int32_t channels = stream_flow_detail::channelsOfId(id);
  if (id < 1 || static_cast<std::size_t>(id) > extents.size()) throw SimFault("stream: an id beyond the table of streams");
  const StreamExtent& extent = extents[static_cast<std::size_t>(id - 1)];
  streams.streamId = id;
  const stream_flow_detail::MusicPairStart arguments{channels, 0, 1, streams.bufferBase, streams.bufferSize / channels,
                                                          static_cast<std::int32_t>(streams.archiveBase) + extent.firstSector, extent.sectors,
                                                          static_cast<std::uint8_t>(paused ? 0 : 1), 0};
  if (startMusicPair(streams, tables.globals().channelToken, arguments)) sink(SoundEvent{StreamDiscStart{static_cast<std::uint32_t>(id - 1), static_cast<std::uint32_t>(channels), !paused}});
  const std::int32_t ramp = stream_flow_detail::rampOfId(id);
  if (id == 0x17) tables.ramp(kMusicRampOfId23).current = static_cast<std::uint16_t>(kFullLevelWord);
  setSlotRamp(tables, kMusicSlotLeft, ramp);
  setSlotRamp(tables, kMusicSlotRight, ramp);
  updateMusicLevels(tables, panTable);
}

// 0x2A13A0: the music is stopped.
template <SoundTables Tables, class Sink>
void stopMusicStream(Tables& tables, Sink&& sink) {
  if (stopMusicPair(tables.streams(), tables.globals().channelToken)) sink(SoundEvent{StreamDiscStop{}});
  tables.streams().streamId = kNoStream;
}

// 0x2A13A0 then 0x2A1118: what the game does to change the music: the stream playing stops, and the stream of `id` starts (paused when `paused`).
template <SoundTables Tables, class PanTable, class Sink>
void restartMusic(Tables& tables, std::span<const StreamExtent> extents, std::int32_t id, bool paused, PanTable panTable, Sink&& sink) {
  stopMusicStream(tables, sink);
  startMusicStream(tables, extents, id, paused, panTable, sink);
}

// 0x2A1360: a paused stream is told to go; nothing when no stream was started.
template <SoundTables Tables, class Sink>
void runMusicStream(Tables& tables, Sink&& sink) {
  StreamState& streams = tables.streams();
  if (streams.streamId == kNoStream || !stream_flow_detail::pairIsOpen(streams)) return;  // 0x2A1360's tests of the stream id and the pair: nothing to tell to go
  streams.slots[kMusicSlotLeft].run = 1;
  streams.slots[kMusicSlotRight].run = 1;
  sink(SoundEvent{StreamDiscRun{}});
}

// 0x2A12F0: for the two ids that have four channels the pair heard is `pair % 2` (the original's remainder, which is negative for a negative number).
template <SoundTables Tables, class Sink>
void chooseMusicPair(Tables& tables, std::int32_t pair, Sink&& sink) {
  StreamState& streams = tables.streams();
  if (streams.streamId != 3 && streams.streamId != 5) return;  // 0x2A12F0's test of the stream id: only the two four-channel streams have a pair to choose
  if (!stream_flow_detail::pairIsOpen(streams)) return;  // and 0x2982B0's test of the pair's open bytes
  const std::int32_t first = (pair % 2) << 1;
  streams.slots[kMusicSlotLeft].channelOffset = static_cast<std::int8_t>(first);
  streams.slots[kMusicSlotRight].channelOffset = static_cast<std::int8_t>(first | 1);
  sink(SoundEvent{StreamDiscPair{static_cast<std::uint32_t>(first >> 1)}});
}

}  // namespace kamata::sim
