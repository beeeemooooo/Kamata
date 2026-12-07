#include "audio/stream_source.h"

#include <algorithm>
#include <string>
#include <utility>

namespace kamata::audio {
namespace {

class DecodedStreamFeed final : public StreamFeed {
 public:
  explicit DecodedStreamFeed(std::shared_ptr<const std::vector<std::uint8_t>> bytes) : bytes_(std::move(bytes)) {}
  // The decoder holds a view of the bytes, which the feed shares and never changes; a copy or a move of the feed is not needed.
  DecodedStreamFeed(const DecodedStreamFeed&) = delete;
  DecodedStreamFeed& operator=(const DecodedStreamFeed&) = delete;
  DecodedStreamFeed(DecodedStreamFeed&&) = delete;
  DecodedStreamFeed& operator=(DecodedStreamFeed&&) = delete;

  // The decoder reads `bytes_` in place, so it is made after the bytes have their place; false when the bytes are not a stream.
  bool begin(std::uint32_t channels) {
    auto decoder = assets::SoundStreamDecoder::open(*bytes_, channels);
    if (!decoder.ok()) return false;
    decoder_ = std::move(decoder.value);
    return true;
  }

  std::uint32_t channels() const override { return decoder_.channels(); }
  core::Outcome<assets::StreamPcm> next(std::size_t blocks) override { return decoder_.decodeNext(blocks); }

 private:
  std::shared_ptr<const std::vector<std::uint8_t>> bytes_;
  assets::SoundStreamDecoder decoder_;
};

// A feed that holds a window of its entry (the last piece it read) and reads the next piece when the decoder needs bytes past it. The decoder's blocks are the same as over the whole entry's bytes: only where
// the bytes come from differs.
class StreamedEntryFeed final : public StreamFeed {
 public:
  StreamedEntryFeed(std::shared_ptr<StreamEntryReader> reader, std::uint32_t entry, std::uint64_t totalBytes, std::size_t readAheadBytes, assets::SoundStreamDecoder decoder)
      : reader_(std::move(reader)), entry_(entry), totalBytes_(totalBytes), readAheadBytes_(readAheadBytes), decoder_(std::move(decoder)) {}

  std::uint32_t channels() const override { return decoder_.channels(); }

  core::Outcome<assets::StreamPcm> next(std::size_t blocks) override {
    using Result = core::Outcome<assets::StreamPcm>;
    const assets::StreamByteRange needed = decoder_.nextRange(blocks);
    if (needed.end > needed.first && (needed.first < windowStart_ || needed.end > windowStart_ + window_.size())) {
      if (const core::Status filled = fill(needed); !filled.ok()) return Result::failure(filled.error);
    }
    return decoder_.decodeNext(blocks, window_, windowStart_);
  }

 private:
  // Reads from the first byte needed: the read-ahead, rounded down to whole rows (and not less than one row, nor than what is needed), up to the end of the entry.
  core::Status fill(const assets::StreamByteRange& needed) {
    const std::uint64_t row = assets::kStreamInterleaveBytes * decoder_.channels();
    const std::uint64_t wanted = std::max<std::uint64_t>(needed.end - needed.first, std::max<std::uint64_t>(readAheadBytes_ / row, 1) * row);
    const std::uint64_t length = std::min(wanted, totalBytes_ - needed.first);
    window_.resize(static_cast<std::size_t>(length));
    windowStart_ = needed.first;
    if (const core::Status read = reader_->read(entry_, windowStart_, window_); !read.ok()) {
      window_.clear();   // nothing of it is the entry's bytes now
      return core::failed("stream entry " + std::to_string(entry_) + ": " + read.error);
    }
    return core::done();
  }

  std::shared_ptr<StreamEntryReader> reader_;
  std::uint32_t entry_;
  std::uint64_t totalBytes_;
  std::size_t readAheadBytes_;
  assets::SoundStreamDecoder decoder_;
  std::vector<std::uint8_t> window_;
  std::uint64_t windowStart_ = 0;
};

// A range of an entry seen as an entry of its own: its size is the range's, a read at `offset` reads the entry at the range's start plus `offset`.
class EntryRangeReader final : public StreamEntryReader {
 public:
  EntryRangeReader(std::shared_ptr<StreamEntryReader> reader, std::uint32_t entry, std::uint64_t first, std::uint64_t bytes)
      : reader_(std::move(reader)), entry_(entry), first_(first), bytes_(bytes) {}

  core::Outcome<std::uint64_t> size(std::uint32_t) override { return core::Outcome<std::uint64_t>::success(bytes_); }
  core::Status read(std::uint32_t, std::uint64_t offset, std::span<std::uint8_t> out) override { return reader_->read(entry_, first_ + offset, out); }

 private:
  std::shared_ptr<StreamEntryReader> reader_;
  std::uint32_t entry_;
  std::uint64_t first_, bytes_;
};

}  // namespace

std::unique_ptr<StreamFeed> openStreamedRange(std::shared_ptr<StreamEntryReader> reader, std::uint32_t entry, std::uint64_t offset, std::uint64_t bytes, std::uint32_t channels, std::size_t readAheadBytes) {
  if (!reader) return nullptr;
  const core::Outcome<std::uint64_t> size = reader->size(entry);
  if (!size.ok() || offset >= size.value) return nullptr;
  const std::uint64_t length = std::min(bytes, size.value - offset);
  return openStreamedEntry(std::make_shared<EntryRangeReader>(std::move(reader), entry, offset, length), entry, channels, readAheadBytes);
}

std::unique_ptr<StreamFeed> openDecodedStream(std::shared_ptr<const std::vector<std::uint8_t>> bytes, std::uint32_t channels) {
  if (!bytes) return nullptr;
  auto feed = std::make_unique<DecodedStreamFeed>(std::move(bytes));
  if (!feed->begin(channels)) return nullptr;
  return feed;
}

std::unique_ptr<StreamFeed> openStreamedEntry(std::shared_ptr<StreamEntryReader> reader, std::uint32_t entry, std::uint32_t channels, std::size_t readAheadBytes) {
  if (!reader) return nullptr;
  const core::Outcome<std::uint64_t> size = reader->size(entry);
  if (!size.ok()) return nullptr;
  auto decoder = assets::SoundStreamDecoder::openSized(size.value, channels);
  if (!decoder.ok()) return nullptr;
  return std::make_unique<StreamedEntryFeed>(std::move(reader), entry, size.value, readAheadBytes, std::move(decoder.value));
}

}  // namespace kamata::audio
