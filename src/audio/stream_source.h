#pragma once
// Where the stream player gets a stream from (docs/behaviour/audio-mixer.md 9). The mixer never reads the disc: the host gives it a `StreamSource` that opens an archive entry
// as a feed of decoded blocks, a test gives it a made-up one.
//
// The contract: `open` and `next` are called from inside `Mixer::render`, on the thread that renders, and must not block (no disc read, no wait on another thread). A host whose
// archive is slow prefetches or caches the entry's bytes and decodes from memory, as `openDecodedStream` does; the mixer is a pure function of what the feed hands out. `DecodedStreamFeed` is the feed over the bytes of an entry, with the assets' progressive decoder.
#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

#include "assets/sound/sound_stream.h"
#include "core/outcome.h"

namespace kamata::audio {

// A stream as it is read: the next blocks of every channel, on demand.
class StreamFeed {
 public:
  virtual ~StreamFeed() = default;

  virtual std::uint32_t channels() const = 0;

  // The next `blocks` blocks of every channel, or what is left when it is less; no frames at all once the stream has ended. Fails for a block the decoder refuses.
  virtual core::Outcome<assets::StreamPcm> next(std::size_t blocks) = 0;
};

class StreamSource {
 public:
  virtual ~StreamSource() = default;

  // Opens an archive entry of `channels` channels from its first block; null when the source has no such entry or it is not a stream of that many channels.
  virtual std::unique_ptr<StreamFeed> open(std::uint32_t entry, std::uint32_t channels) const = 0;
};

// A feed over the bytes of a stream entry, decoded block by block as the player asks. Null when the bytes are not a stream of that many channels (or there are none). The bytes are
// shared, not copied: a source that holds an entry opens a feed over it as often as it is played, with no copy of the entry (K4 I).
std::unique_ptr<StreamFeed> openDecodedStream(std::shared_ptr<const std::vector<std::uint8_t>> bytes, std::uint32_t channels);

}  // namespace kamata::audio
