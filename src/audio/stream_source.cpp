#include "audio/stream_source.h"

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

}  // namespace

std::unique_ptr<StreamFeed> openDecodedStream(std::shared_ptr<const std::vector<std::uint8_t>> bytes, std::uint32_t channels) {
  if (!bytes) return nullptr;
  auto feed = std::make_unique<DecodedStreamFeed>(std::move(bytes));
  if (!feed->begin(channels)) return nullptr;
  return feed;
}

}  // namespace kamata::audio
