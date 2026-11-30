#pragma once
// The game's streamed channels, as the game decides them (docs/behaviour/streams.md; K4 piece Q4): the state and what the mixer reports of it. Three slots, each a record of the original's
// (0x50 bytes at 0x1D7BD80) that drives one of the three stream voices (voices 47, 46 and 45): the music is a pair (slots 0 and 1, the left and right channel of a disc stream) and slot 2
// plays the announcer's clips. What the original does with the records on its callbacks is in sound_stream_callbacks.h, what the tree and the flow ask of them in sound_channel_stage.h and
// sound_stream_flow.h. The pages the driver is told to play, the transfers into its buffers and the disc reads are the machine's and are not carried (a disc read is a `ReadRequest`, given to a
// hook the V0 check uses; the program reads the stream from the disc itself). The fields that nothing reads but the callbacks' arithmetic are listed in the register row D665.
#include <array>
#include <cstddef>
#include <cstdint>

#include "sim/sim_fault.h"

namespace kamata::sim {

inline constexpr std::size_t kStreamSlotCount = 3;
// The stream voices are the last three of the 48: the voice of slot s is 47 - s.
inline constexpr std::int32_t kStreamFirstVoice = 47;

// The byte at +0x27 of a record, as the callbacks leave it (assumed roles, from the arithmetic). The refill sets 1 or 2 each time (2 when the page the driver was last given was
// the silence block), the prepared callback likewise, a finished stream 4; 0x298C38 (not ported yet) sets 3 and 0x298B40 0.
inline constexpr std::uint8_t kStreamPlaying = 1, kStreamSilent = 2, kStreamClosed = 4;

// A record of the original's, the fields the callbacks read and write (the others are the driver's: the buffers' addresses and the page counters of a clip that comes from the
// game's memory, whose DMA is the machine's). Offsets in the comments. The roles are assumed. [D665] marks a field that nothing reads but the callbacks' own arithmetic (the disc
// stream's reading): the register row D665 lists them and says when they go.
struct StreamSlot {
  std::int32_t stride;         // +0x04 the bytes from one page to the next
  std::uint32_t base;          // +0x0C where the pages are (the silence block's address when the slot is silent): a clip's place, the disc buffer or the memory clip's buffer
  std::uint32_t buffer;        // +0x10 the slot's buffer in the sound memory, where a clip from the game's memory is copied to (its blocks, one half at a time); the driver's, kept for `base`
  std::uint32_t clipPlace;     // +0x18 [D665] where a clip from the game's memory lies in it: the machine's (the program has no such memory), kept as the clip's identity
  std::int32_t cursor;         // +0x2C [D665] the next sector of the disc stream to read, -1 when it needs none
  std::int32_t readStart;      // +0x30 [D665] the stream's first sector
  std::int32_t end;            // +0x34 [D665] the stream's end, in the same units as `cursor`
  std::int32_t bufferPages;    // +0x38 [D665] how many sectors a half of the buffer holds
  std::uint32_t bufferBase;    // +0x3C [D665] the buffer's address
  std::int32_t startStride;    // +0x40 [D665] the page stride a running stream takes
  std::int32_t loopTo;         // +0x44 [D665] where the cursor goes at the end
  std::int16_t blocksLoaded;   // +0x1C how many blocks of the memory clip are in the buffer (2 at the start; the seam loads the next, and the count wraps to 0 at the end)
  std::int16_t blocks;         // +0x1E the memory clip's length in blocks of 0x800 bytes (8 pages of 0x100)
  std::int16_t position;       // +0x22 pages played of `length`
  std::int16_t length;         // +0x24 pages in the run
  std::int16_t phase;          // +0x48 [D665] the position in the buffer, in pages
  std::int16_t phaseLength;    // +0x4A [D665] the buffer's length in pages
  std::uint8_t open;           // +0x00 the slot is in use (0x297CC0 opens it, a finished stream closes it)
  std::uint8_t repeat;         // +0x14 the pages repeat (1: the disc streams and the silence); a clip does not
  std::uint8_t memoryClip;     // +0x15 the slot plays a clip from the game's memory (0x2986F0): the callbacks treat its end as one that does not become silence until the last block is in
  std::uint8_t half;           // +0x20 which half of the buffer the next block of a memory clip goes to
  std::uint8_t changed;        // +0x26 the pages of a memory clip have crossed a half: the seam (0x2971F8) loads the next block
  std::uint8_t state;          // +0x27 the callbacks' state (`kStreamPlaying`, `kStreamSilent`, `kStreamClosed`)
  std::uint8_t disc;           // +0x28 the slot plays a disc stream
  std::uint8_t readHalf;       // +0x4D [D665] which half of the disc buffer is read next (0 or 1)
  std::int8_t channelOffset;   // +0x4E which channel of a row of the stream the slot plays (the pair's channel numbers)
  std::uint8_t run;            // +0x4F the stream may run (a stream started with the flag is paused until it is told to go)
  std::uint8_t tailPadding[2]; // [D665] not a field: the bytes the alignment of the record would leave unnamed, so that a copy, a comparison and a hash see them
};

// What the original has besides the records: the page address the driver was last told to stream for each slot (the driver's record), the one before (0x310A58: the refill
// compares it with the silence block), and the state of the two disc reads (0x334370 and 0x334374: -2 asked and not started, -1 started, 1 done).
struct StreamState {
  std::array<StreamSlot, kStreamSlotCount> slots;
  std::array<std::uint32_t, kStreamSlotCount> sent;
  std::array<std::uint32_t, kStreamSlotCount> previousSent;
  std::array<std::int32_t, 2> discRead;
  // The music the flow started (sound_stream_flow.h) and the words it works from. The levels are the options' words (the screens of K8 write them: `External`), the buffer and the archive's
  // base are the machine's (what the disc driver was given), kept so that a started slot holds what the original's does.
  std::int32_t streamId;                       // 0x3343D0 the id of the stream the pair plays, -1 when none
  std::uint32_t archiveBase;                   // gp - 0x5A84 the first sector of the archive as the game's disc driver counts them
  std::uint32_t bufferBase;                    // 0x3343D8 the music's disc buffer
  std::int32_t bufferSize;                     // 0x3343D4 its size in pages
  std::array<std::int32_t, 23> trackLevels;    // 0x1E36798 the level of the streams of ids 1 to 23 (ids 0x27 and 0x29 take the second, 0x28 the fifth)
  std::int32_t musicLevel;                     // gp - 0x62E4 the level of ids 0x18 to 0x25
  std::int32_t cueLevel;                       // gp - 0x62E0 the level of id 0x26
};

// A disc read the stream asks for (0x298088): `half` of the buffer, `pages` sectors from `sector`, into the buffer at `offsetPages` pages from its start.
struct ReadRequest {
  std::int32_t half;
  std::int32_t sector;
  std::int32_t pages;
  std::int32_t offsetPages;
};

// What the mixer tells the game of the streams since the last tick (ORACLE_SOUND.md 6.2: the driver's callbacks, said by what they mean): per slot, how many pages the voice consumed, and
// which slots were prepared and which finished. The program applies it at the start of the tick in a fixed order (`stepSoundStreams`, sound_stream_step.h), not in the order the
// callbacks came. A disc read's completion is not here: the program's stream source does not block, so a read the game asked for is done by the next callback (D666).
struct StreamProgress {
  std::array<std::uint16_t, kStreamSlotCount> pagesPlayed{};  // the pages each slot's voice consumed
  std::uint8_t preparedMask = 0;                              // bit s: slot s was prepared (its stream is ready to start)
  std::uint8_t finishedMask = 0;                              // bit s: slot s finished (its stream ended and the voice stopped)
};

inline constexpr std::int32_t kSilencePageStride = 0x100;
// A clip from the game's memory plays from a buffer of two halves of 8 pages (one block of 0x800 bytes each); two blocks are in it at the start.
inline constexpr std::int16_t kMemoryClipBufferPages = 16, kMemoryClipBlocksAtStart = 2;
inline constexpr std::int32_t kNoStream = -1;  // `StreamState::streamId` when no stream was started

// The slot of streamed channel `channel`; the original reads the memory after the three records for a number past them, which no caller makes.
inline StreamSlot& streamSlot(StreamState& streams, std::int32_t channel) {
  if (channel < 0 || static_cast<std::size_t>(channel) >= kStreamSlotCount) throw SimFault("sound: a streamed channel beyond the three");
  return streams.slots[static_cast<std::size_t>(channel)];
}

// The slot goes on with the silence block (its address is the game's token): one page of 0x100 bytes that repeats. What the clip's end, a stop, a disc stream that is not ready and
// the music's stop have in common; each also sets what only it sets.
inline void toSilence(StreamSlot& slot, std::uint32_t token) {
  slot.base = token;
  slot.length = 1;
  slot.stride = kSilencePageStride;
  slot.repeat = 1;
}

}  // namespace kamata::sim
