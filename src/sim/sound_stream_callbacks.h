#pragma once
// What the original does to the slots when the driver calls back (docs/behaviour/streams.md 3): a stream is prepared (0x297908), a slot's voice consumed a page (0x297288), a stream
// finished (0x297858), and the disc read the game asked for is done (the CD driver's 0x296EB0). Pure functions of the records and values; the events they make go to a sink. In what order
// a tick applies them is `stepSoundStreams`'s (sound_stream_step.h).
#include <array>
#include <cstddef>
#include <cstdint>

#include "sim/sim_fault.h"
#include "sim/sound_event.h"
#include "sim/sound_stream.h"

namespace kamata::sim {

namespace stream_detail {
// The rule of the callbacks' order inside one callback: the original loops over the voices of the core from the lowest, which are the highest slots, so slot 2 comes first.
template <class Body>
void forSlotsHighestFirst(std::uint8_t slots, Body&& body) {
  for (std::size_t slot = kStreamSlotCount; slot-- > 0;)
    if (((slots >> slot) & 1u) != 0) body(slot);
}
}  // namespace stream_detail

// 0x298088 as the program has it: the read is asked and the disc takes it at once (the original's deferred and refused cases do not occur), so the half's read is under way.
inline void askRead(StreamState& streams, const ReadRequest& request) { streams.discRead[static_cast<std::size_t>(request.half)] = -1; }

// The CD driver's callback (0x296EB0): the reads that were under way are done.
inline void completeDiscReads(StreamState& streams) {
  for (std::int32_t& state : streams.discRead)
    if (state == -1) state = 1;
}

namespace stream_detail {
// The disc stream's branch of 0x297288: when the half just read is done and the stream may run, the slot takes the buffer's next page and, at the half's boundary, asks for the other half
// (one read, or two when the stream's end lies inside it); otherwise it takes the silence block. `discRead` is the state of the reads as it was when the callback began.
template <class ReadHook>
void refillDiscSlot(StreamState& streams, StreamSlot& s, std::uint32_t token, const std::array<std::int32_t, 2>& discRead, ReadHook&& read) {
  if (s.readHalf > 1) throw SimFault("stream: the half of a disc buffer is past the second");
  if (discRead[s.readHalf] != 1 || s.run == 0) {  // the original's branch to the silence block: the read is not done or the stream is paused
    toSilence(s, token);
    s.position = 0;
    return;
  }
  s.base = s.bufferBase + (static_cast<std::uint32_t>(static_cast<std::int32_t>(s.channelOffset)) << 8);
  s.position = s.phase;
  s.length = s.phaseLength;
  s.stride = s.startStride;
  s.repeat = 1;
  const std::int32_t other = s.readHalf ^ 1;
  if (s.phase == (static_cast<std::int32_t>(s.readHalf) * s.phaseLength) / 2 && s.cursor != -1) {
    const std::int32_t count = s.end - s.cursor < s.bufferPages ? s.end - s.cursor : s.bufferPages;
    const ReadRequest first{other, s.readStart + s.cursor, count, other * s.bufferPages};
    askRead(streams, first);
    read(first);
    s.cursor += count;
    if (s.end <= s.cursor) s.cursor = s.loopTo;
    if (count != s.bufferPages) {
      const ReadRequest second{other, s.readStart + s.cursor, s.bufferPages - count, other * s.bufferPages + count};
      askRead(streams, second);
      read(second);
      s.cursor += s.bufferPages - count;
      if (s.end <= s.cursor) s.cursor = s.loopTo;
    }
  }
  s.phase = static_cast<std::int16_t>(s.phase + 1);
  if (s.phaseLength <= s.phase) s.phase = 0;
  if (s.phase == (other * s.phaseLength) / 2) s.readHalf ^= 1;
}

template <class Sink, class ReadHook>
void refillOne(StreamState& streams, std::size_t index, std::uint32_t token, const std::array<std::int32_t, 2>& discRead, Sink&& sink, ReadHook&& read) {
  StreamSlot& s = streams.slots[index];
  if (s.open == 0) return;  // 0x297288's test of the record's open byte: a slot that is not open is passed over
  s.state = streams.previousSent[index] == token ? kStreamSilent : kStreamPlaying;
  streams.previousSent[index] = streams.sent[index];
  if (s.disc != 0) refillDiscSlot(streams, s, token, discRead, read);
  if (s.length <= s.position) {
    s.position = 0;
    if (s.repeat == 0 && s.memoryClip == 0) {  // the clip ran out: the slot goes on with the silence block
      toSilence(s, token);
      sink(SoundEvent{StreamStop{static_cast<std::uint32_t>(index)}});
    }
  }
  streams.sent[index] = s.base + static_cast<std::uint32_t>(static_cast<std::int32_t>(s.position) * s.stride);
  if (s.memoryClip != 0 && s.position == (s.half == 0 ? 8 : 0)) s.changed = 1;
  s.position = static_cast<std::int16_t>(s.position + 1);
}
}  // namespace stream_detail

// 0x297288: each slot of the mask has consumed a page. `read` is given each disc read the slot asks for, in order.
template <class Sink, class ReadHook>
void refillStreams(StreamState& streams, std::uint8_t slots, std::uint32_t token, Sink&& sink, ReadHook&& read) {
  const std::array<std::int32_t, 2> discRead = streams.discRead;  // as they were when the callback began
  stream_detail::forSlotsHighestFirst(slots, [&](std::size_t index) { stream_detail::refillOne(streams, index, token, discRead, sink, read); });
}

// 0x297908 (kind 4: the streams are prepared): the slots take a page, then each is playing or silent by where it points. A slot of the mask that is not open is refused (the original
// writes before the table).
template <class Sink, class ReadHook>
void prepareStreams(StreamState& streams, std::uint8_t slots, std::uint32_t token, Sink&& sink, ReadHook&& read) {
  refillStreams(streams, slots, token, sink, read);
  stream_detail::forSlotsHighestFirst(slots, [&](std::size_t index) {
    StreamSlot& s = streams.slots[index];
    if (s.open == 0) throw SimFault("stream: a stream is prepared on a slot that is not open");
    s.state = s.base == token ? kStreamSilent : kStreamPlaying;
  });
}

// 0x297858: the slots of the mask are closed and their voices are keyed off (`releaseVoice(voice)`: the voice's key becomes off and its pending changes are cleared).
template <class ReleaseVoice>
void finishStreams(StreamState& streams, std::uint8_t slots, ReleaseVoice&& releaseVoice) {
  stream_detail::forSlotsHighestFirst(slots, [&](std::size_t index) {
    StreamSlot& s = streams.slots[index];
    if (s.open == 0) return;  // 0x297858's test of the open byte: a slot that is already closed is passed over
    s.open = 0;
    s.state = kStreamClosed;
    releaseVoice(kStreamFirstVoice - static_cast<std::int32_t>(index));
  });
}

}  // namespace kamata::sim
