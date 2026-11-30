#include "assets/r5_compression.h"

#include <cstring>
#include <string>

#include "core/byte_io.h"

namespace kamata::assets {
namespace {

constexpr unsigned kLargestDistanceBits = 15;  // a reference is 16 bits: the length needs at least one
constexpr unsigned kLargestFlagBytes = 8;      // the flags are read as one 64-bit integer

}  // namespace

core::Outcome<std::vector<std::uint8_t>> unpackR5(std::span<const std::uint8_t> stored, std::uint32_t unpackedBytes) {
  using Result = core::Outcome<std::vector<std::uint8_t>>;
  core::ByteReader header(stored);
  const unsigned distanceBits = header.u8();
  const unsigned flagBytes = header.u8();
  const std::uint32_t headerUnpacked = header.u32();
  const std::uint32_t headerPacked = header.u32();
  if (!header.ok()) return Result::failure("compressed entry: " + std::to_string(stored.size()) + " bytes cannot hold the 10-byte header");
  if (distanceBits < 1 || distanceBits > kLargestDistanceBits) {
    return Result::failure("compressed entry: " + std::to_string(distanceBits) + " distance bits, the format means 1 to 15");
  }
  if (flagBytes < 1 || flagBytes > kLargestFlagBytes) {
    return Result::failure("compressed entry: " + std::to_string(flagBytes) + " flag bytes per group, the format means 1 to 8");
  }
  if (headerUnpacked != unpackedBytes) {
    return Result::failure("compressed entry: the header says " + std::to_string(headerUnpacked) + " unpacked bytes, the table " + std::to_string(unpackedBytes));
  }
  if (stored.size() != kR5PackedHeaderBytes + std::size_t{headerPacked}) {
    return Result::failure("compressed entry: " + std::to_string(stored.size()) + " bytes stored, but the header's packed size is " + std::to_string(headerPacked) + " after the 10-byte header");
  }

  const std::span<const std::uint8_t> packed = stored.subspan(kR5PackedHeaderBytes);
  const std::uint32_t distanceMask = (1u << distanceBits) - 1;
  const std::uint32_t longestMatch = 1u << (16 - distanceBits);  // what a length of zero means
  // Every packed byte yields at most `longestMatch` bytes, so a larger claim cannot be true; refusing it keeps a damaged table from
  // asking for gigabytes.
  if (std::uint64_t{unpackedBytes} > std::uint64_t{packed.size()} * longestMatch) {
    return Result::failure("compressed entry: " + std::to_string(packed.size()) + " packed bytes cannot unpack to " + std::to_string(unpackedBytes));
  }
  std::vector<std::uint8_t> out(unpackedBytes);
  std::size_t in = 0;
  std::size_t at = 0;
  while (at < out.size()) {
    if (packed.size() - in < flagBytes) return Result::failure("compressed entry: the stream ends inside a group's flags at output byte " + std::to_string(at));
    std::uint64_t flags = 0;
    for (unsigned i = 0; i < flagBytes; ++i) flags |= static_cast<std::uint64_t>(packed[in + i]) << (8 * i);
    in += flagBytes;
    for (unsigned item = 0; item < flagBytes * 8 && at < out.size(); ++item, flags >>= 1) {
      if (flags & 1) {
        if (in >= packed.size()) return Result::failure("compressed entry: the stream ends where a literal byte belongs, at output byte " + std::to_string(at));
        out[at++] = packed[in++];
        continue;
      }
      if (packed.size() - in < 2) return Result::failure("compressed entry: the stream ends inside a reference, at output byte " + std::to_string(at));
      const std::uint32_t word = std::uint32_t{packed[in]} << 8 | packed[in + 1];
      in += 2;
      const std::size_t length = (word >> distanceBits) ? (word >> distanceBits) : longestMatch;
      const std::size_t distance = (word & distanceMask) ? (word & distanceMask) : std::size_t{1} << distanceBits;
      if (distance > at) {
        return Result::failure("compressed entry: a reference at output byte " + std::to_string(at) + " reaches " + std::to_string(distance) + " bytes back");
      }
      if (length > out.size() - at) {
        return Result::failure("compressed entry: a reference at output byte " + std::to_string(at) + " of length " + std::to_string(length) + " passes the end of the output");
      }
      if (distance >= length) {
        std::memcpy(out.data() + at, out.data() + at - distance, length);
      } else {
        for (std::size_t i = 0; i < length; ++i) out[at + i] = out[at + i - distance];  // overlaps itself: copied byte by byte
      }
      at += length;
    }
  }
  if (in != packed.size()) {
    return Result::failure("compressed entry: the output is complete but " + std::to_string(packed.size() - in) + " of " + std::to_string(packed.size()) + " packed bytes are unused");
  }
  return Result::success(std::move(out));
}

}  // namespace kamata::assets
