#pragma once
// The streamed channels, the game's request slots and the table of sounds over the records (0x296F70, 0x2A0858, 0x2A0898, 0x2A0730, 0x2A0A20).
// What is asked of the channel functions is a ChannelCall (sound_channel.h) that the caller applies (`applyChannelCall`: the clip and silence calls on a slot, 0x297F70 and 0x298668). Reads and writes the
// fields of the records as the original does and calls the kernels (sound_channel.h).
#include <cstddef>
#include <cstdint>
#include <optional>

#include "sim/sound_channel.h"
#include "sim/sound_event.h"
#include "sim/sound_record.h"
#include "sim/sound_stream.h"
#include "sim/sound_tables.h"
#include "sim/sound_voice_stage.h"

namespace kamata::sim {

// 0x296F70: the state of streamed channel `channel`.
template <SoundTables Tables>
std::int32_t channelStateAt(Tables& tables, std::int32_t channel) {
  const StreamSlot& c = streamSlot(tables.streams(), channel);
  return channelState(static_cast<std::int8_t>(c.state), c.base, tables.globals().channelToken);
}

// 0x2A0858: whether the current channel is running: the game's handle holds no voice and the channel is silent.
template <SoundTables Tables>
bool currentChannelRunning(Tables& tables) {
  const std::uint32_t handleWord = tables.handle(tables.gameHandle()).word;
  return channelRunning(handleWord, channelStateAt(tables, tables.globals().currentChannel));
}

// 0x2A0898: the game's handle is stopped when it holds a voice; then, if the current channel is sounding, the channel is asked to stop (the result).
template <SoundTables Tables>
std::optional<ChannelStop> stopCurrentSound(Tables& tables) {
  if ((tables.handle(tables.gameHandle()).word & kHandleHolds) != 0) stopHandleAt(tables, tables.gameHandle());
  const std::int32_t channel = tables.globals().currentChannel;
  return stopRequestFor(static_cast<std::uint32_t>(channel), channelStateAt(tables, channel));
}

// 0x2A0730: the first of the game's eight request slots that is not in use, none when all are.
template <SoundTables Tables>
std::optional<std::int32_t> firstFreeRequestSlotAt(Tables& tables) {
  for (std::size_t slot = 0; slot < kRequestSlotCount; ++slot)
    if (tables.requestSlot(static_cast<std::int32_t>(slot)).inUse == 0) return static_cast<std::int32_t>(slot);
  return std::nullopt;
}

// 0x2A0A20: the field of the entry of sound `id` (0 for an id below the table).
template <SoundTables Tables>
std::int32_t soundWaitLimitAt(Tables& tables, std::int32_t id) {
  return soundEntryIndex(id) ? tables.entry(id).waitLimit : 0;
}

// 0x297F70 for channel `channel`: the slot plays the clip at `place`, `pages` long, once (the repeat flag 0, the page stride 0x100: the two values the tree always passes). A slot that is not
// open is left: false.
template <class Sink>
bool restartClip(StreamState& streams, std::uint32_t channel, std::uint32_t place, std::uint32_t pages, Sink&& sink) {
  StreamSlot& slot = streamSlot(streams, static_cast<std::int32_t>(channel));
  if (slot.open == 0) return false;  // 0x297F70's test of the record's open byte: a slot that is not open is left
  slot.position = 0;
  slot.half = 0;
  slot.base = place;
  slot.length = static_cast<std::int16_t>(pages);
  slot.repeat = 0;
  slot.changed = 0;
  slot.stride = kSilencePageStride;
  sink(SoundEvent{StreamClip{channel, place, static_cast<std::uint32_t>(static_cast<std::uint16_t>(pages))}});
  return true;
}

// 0x2986F0 for channel `channel`: the slot plays the clip the game keeps in its memory at `place`, `blocks` long (blocks of 0x800 bytes; once: the repeat flag 0, the page stride 0x100).
// The original copies the first two blocks into the slot's buffer (the machine's DMA, not carried), into the other half when a memory clip is playing and its next block goes to the
// second half; the slot then plays the buffer's 16 pages, and `runMemoryClipSeam` loads the rest as the pages cross a half. A slot that is not open is left: false.
template <class Sink>
bool restartMemoryClip(StreamState& streams, std::uint32_t channel, std::uint32_t place, std::uint32_t blocks, Sink&& sink) {
  StreamSlot& slot = streamSlot(streams, static_cast<std::int32_t>(channel));
  if (slot.open == 0) return false;  // 0x2986F0's test of the record's open byte: a slot that is not open is left (its result 0)
  const bool continuesInSecondHalf = slot.memoryClip != 0 && slot.state == kStreamPlaying && slot.half != 0;
  slot.clipPlace = place;
  slot.blocksLoaded = kMemoryClipBlocksAtStart;
  slot.blocks = static_cast<std::int16_t>(blocks);
  slot.repeat = 0;
  slot.position = 0;
  slot.half = continuesInSecondHalf ? 1 : 0;
  slot.base = slot.buffer;
  slot.length = kMemoryClipBufferPages;
  slot.memoryClip = 1;
  slot.stride = kSilencePageStride;
  slot.changed = 0;
  sink(SoundEvent{StreamMemoryClip{channel, place, blocks}});
  return true;
}

// 0x2971F8 (each slot through 0x297180 and 0x297070), which the original runs in the flush: a slot that plays a memory clip and whose pages have crossed a half takes the next block into
// that half (the machine's DMA), counts it, and at the last block starts over the count and, the clip not repeating, stops being a memory clip, so that its next end is the silence's.
inline void runMemoryClipSeam(StreamState& streams) {
  for (StreamSlot& slot : streams.slots) {
    if (slot.open == 0 || slot.changed == 0 || slot.memoryClip == 0 || slot.state != kStreamPlaying) continue;  // 0x2971F8's tests of a slot, and 0x297070's of the open and clip bytes
    slot.blocksLoaded = static_cast<std::int16_t>(slot.blocksLoaded + 1);
    if (slot.blocks <= slot.blocksLoaded) {
      slot.blocksLoaded = 0;
      if (slot.repeat == 0) slot.memoryClip = 0;
    }
    slot.half = slot.half == 0 ? 1 : 0;
    slot.changed = 0;
  }
}

// 0x298668: the channel's slot goes to the silence block. False when it is not open.
template <class Sink>
bool silenceSlot(StreamState& streams, std::uint32_t channel, std::uint32_t token, Sink&& sink) {
  StreamSlot& slot = streamSlot(streams, static_cast<std::int32_t>(channel));
  if (slot.open == 0) return false;  // 0x298668's test of the record's open byte: a slot that is not open is left
  toSilence(slot, token);
  slot.memoryClip = 0;
  slot.half = 0;
  slot.position = 0;
  slot.changed = 0;
  sink(SoundEvent{StreamStop{channel}});
  return true;
}

// What the callee of a channel call does to the slot it names (0x297F70, 0x2986F0, 0x298668). The events the callee makes go to `sink`.
template <SoundTables Tables, class Sink>
void applyChannelCall(Tables& tables, const ChannelCall& call, Sink&& sink) {
  if (const auto* stop = std::get_if<ChannelStop>(&call)) {
    silenceSlot(tables.streams(), stop->channel, tables.globals().channelToken, sink);
    return;
  }
  const ChannelRestart& restart = std::get<ChannelRestart>(call);
  if (restart.source == ChannelRestart::Source::GameMemory) restartMemoryClip(tables.streams(), restart.channel, restart.id, restart.value, sink);
  else restartClip(tables.streams(), restart.channel, restart.id, restart.value, sink);
}

}  // namespace kamata::sim
