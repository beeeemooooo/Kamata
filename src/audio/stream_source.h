#pragma once
// Where the stream player gets a stream from (docs/behaviour/audio-mixer.md 9). The host gives the mixer a `StreamSource` that opens a stream as a feed of decoded blocks, a test gives it a made-up one.
//
// The contract (decision of 2026-12-04, replacing "the mixer never reads the disc"): `open` and `next` are called from inside `Mixer::render`, on the thread that renders, and may read the disc there,
// synchronously, as the game's driver reads the next pages of a stream from the CD as they are used: a read completes before the mixer goes on, so the blocks a feed hands out, the players' read-back and the
// audio hash are a function of the stream's bytes and the order of the calls, never of how long a read took. They never wait on another thread and never run on the audio device's callback, which only
// reads the host's ring (host/audio_ring.h). Who renders: a race's sound on the race stage's tail worker (the tick thread does not touch the sound until `joinTail`); the menus' sound on its own `worker_` (every other call of
// `MenuSound` joins it first); the flow's music (`FlowMusic`) on the tick thread. Never two at once for one mixer, so a reader behind a source needs no lock but must not be shared with another owner. A source that cannot read says so by failing the call (a feed that fails ends its slot, `StreamPlayer::failures`).
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

#include "assets/sound/sound_stream.h"
#include "core/outcome.h"
#include "core/status.h"

namespace kamata::audio {

// A stream as it is read: the next blocks of every channel, on demand.
class StreamFeed {
 public:
  virtual ~StreamFeed() = default;

  virtual std::uint32_t channels() const = 0;

  // The next `blocks` blocks of every channel, or what is left when it is less; no frames at all once the stream has ended. Fails for a block the decoder refuses or a read that failed.
  virtual core::Outcome<assets::StreamPcm> next(std::size_t blocks) = 0;
};

class StreamSource {
 public:
  virtual ~StreamSource() = default;

  // Opens an archive entry of `channels` channels from its first block; null when the source has no such entry or it is not a stream of that many channels.
  virtual std::unique_ptr<StreamFeed> open(std::uint32_t entry, std::uint32_t channels) const = 0;
};

// An entry's bytes by range, from wherever the entry is kept (the disc's archive, a test's made-up bytes). Called on the rendering thread only (see above), one caller at a time.
class StreamEntryReader {
 public:
  virtual ~StreamEntryReader() = default;

  // The entry's size in bytes; fails for an entry the source does not have or cannot read.
  virtual core::Outcome<std::uint64_t> size(std::uint32_t entry) = 0;
  // Fills `out` with the entry's bytes from `offset`; the range lies inside the entry. Fails when the read does.
  virtual core::Status read(std::uint32_t entry, std::uint64_t offset, std::span<std::uint8_t> out) = 0;
};

// The size of a feed's read-ahead window: 64 KB, which is about 1.2 seconds of a stereo music stream at its 48 kHz pitch (65,536 / 54.9 KB a second; about 0.9 KB a tick for a pair), so a music reads about once a
// second and a clip of a few KB reads once; small enough that a read is a few tens of microseconds from the extracted folder and 4 or 5 CHD hunks (32 sectors, 19,584 bytes each) from an image, whose reader
// keeps the last hunk.
inline constexpr std::size_t kStreamReadAheadBytes = 64 * 1024;

// A feed over entry `entry` of `reader`, read in pieces of at least `readAheadBytes` (rounded down to whole rows, one row at least) as the decoder needs them. Null when the reader has no such entry, or the entry
// is not a stream of that many channels. The feed keeps `reader`.
std::unique_ptr<StreamFeed> openStreamedEntry(std::shared_ptr<StreamEntryReader> reader, std::uint32_t entry, std::uint32_t channels, std::size_t readAheadBytes = kStreamReadAheadBytes);

// The same over the bytes [`offset`, `offset + bytes`) of entry `entry` (a clip that lies inside a bigger entry, such as the music player's DJ package), cut at the entry's end. Null as above, or when the range
// starts past the entry's end. The feed keeps `reader` and reads through it on the same thread, so it shares the reader's owner.
std::unique_ptr<StreamFeed> openStreamedRange(std::shared_ptr<StreamEntryReader> reader, std::uint32_t entry, std::uint64_t offset, std::uint64_t bytes, std::uint32_t channels,
                                              std::size_t readAheadBytes = kStreamReadAheadBytes);

// A feed over the bytes of a stream entry held whole, decoded block by block as the player asks. Null when the bytes are not a stream of that many channels (or there are none). The bytes are shared, not
// copied: a source that holds an entry opens a feed over it as often as it is played, with no copy of the entry (K4 I).
std::unique_ptr<StreamFeed> openDecodedStream(std::shared_ptr<const std::vector<std::uint8_t>> bytes, std::uint32_t channels);

}  // namespace kamata::audio
