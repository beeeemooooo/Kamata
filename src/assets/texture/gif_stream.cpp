#include "assets/texture/gif_stream.h"

#include <string>

#include "core/byte_io.h"

namespace kamata::assets::gs {

namespace {

constexpr std::uint32_t kFormatPacked = 0;
constexpr std::uint32_t kFormatRegisterList = 1;
constexpr std::uint32_t kFormatImage = 2;
constexpr std::uint32_t kDescriptorAddressAndData = 0xE;
constexpr std::uint32_t kDescriptorNoOperation = 0xF;
constexpr std::uint32_t kPrimRegister = 0x00;

struct Tag {
  std::uint32_t loops;
  bool primEnabled;
  std::uint32_t prim;
  std::uint32_t format;
  std::uint32_t registerCount;      // 1 to 16
  std::uint64_t descriptors;        // four bits per register of a loop
};

Tag parseTag(std::uint64_t low, std::uint64_t high) {
  Tag tag;
  tag.loops = static_cast<std::uint32_t>(low & 0x7FFF);
  tag.primEnabled = ((low >> 46) & 1) != 0;
  tag.prim = static_cast<std::uint32_t>((low >> 47) & 0x7FF);
  tag.format = static_cast<std::uint32_t>((low >> 58) & 3);
  tag.registerCount = static_cast<std::uint32_t>((low >> 60) & 15);
  if (tag.registerCount == 0) tag.registerCount = 16;
  tag.descriptors = high;
  return tag;
}

std::string at(std::size_t offset) { return " (byte " + std::to_string(offset) + " of the stream)"; }

}  // namespace

core::Status walkGifStream(std::span<const std::uint8_t> stream, GifSink& sink) {
  std::size_t offset = 0;
  while (offset < stream.size()) {
    if (stream.size() - offset < 16) return core::failed("GIF stream: a tag cut short" + at(offset));
    core::ByteReader tagReader(stream.subspan(offset, 16));
    const std::uint64_t low = tagReader.u64();
    const Tag tag = parseTag(low, tagReader.u64());
    const std::size_t tagOffset = offset;
    offset += 16;

    if (tag.format == kFormatImage) {
      const std::size_t bytes = std::size_t{tag.loops} * 16;
      if (stream.size() - offset < bytes) return core::failed("GIF stream: image data cut short" + at(tagOffset));
      if (bytes > 0) {
        core::Status status = sink.imageData(stream.subspan(offset, bytes));
        if (!status.ok()) return status;
      }
      offset += bytes;
      continue;
    }
    if (tag.format != kFormatPacked && tag.format != kFormatRegisterList) return core::failed("GIF stream: a tag that disables its data" + at(tagOffset));

    if (tag.format == kFormatPacked && tag.primEnabled) {
      core::Status status = sink.writeRegister(kPrimRegister, tag.prim);
      if (!status.ok()) return status;
    }
    const std::size_t entryBytes = tag.format == kFormatPacked ? 16 : 8;
    const std::size_t total = std::size_t{tag.loops} * tag.registerCount * entryBytes;
    // A list of 64-bit values is padded to a whole quadword.
    const std::size_t padded = tag.format == kFormatRegisterList ? (total + 15) / 16 * 16 : total;
    if (stream.size() - offset < padded) return core::failed("GIF stream: register data cut short" + at(tagOffset));
    core::ByteReader data(stream.subspan(offset, padded));
    for (std::uint32_t loop = 0; loop < tag.loops; ++loop) {
      for (std::uint32_t r = 0; r < tag.registerCount; ++r) {
        const std::uint32_t descriptor = static_cast<std::uint32_t>((tag.descriptors >> (4 * r)) & 15);
        core::Status status;
        if (tag.format == kFormatPacked) {
          const std::uint64_t value = data.u64();
          const std::uint64_t address = data.u64();
          if (descriptor == kDescriptorNoOperation) continue;
          if (descriptor != kDescriptorAddressAndData) return core::failed("GIF stream: a PACKED register other than address-and-data" + at(tagOffset));
          status = sink.writeRegister(static_cast<std::uint32_t>(address & 0xFF), value);
        } else {
          const std::uint64_t value = data.u64();
          if (descriptor == kDescriptorNoOperation) continue;
          if (descriptor == kDescriptorAddressAndData) return core::failed("GIF stream: address-and-data in a register list" + at(tagOffset));
          status = sink.writeRegister(descriptor, value);  // the descriptor of a list is the register's own address
        }
        if (!status.ok()) return status;
      }
    }
    offset += padded;
  }
  return core::done();
}

}  // namespace kamata::assets::gs
