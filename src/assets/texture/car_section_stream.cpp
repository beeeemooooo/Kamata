#include "assets/texture/car_section_stream.h"

#include <string>

#include "assets/texture/car_texture_file.h"
#include "assets/texture/transfer_tag.h"
#include "core/hash.h"

namespace kamata::assets {
namespace {

constexpr std::size_t kTagBytes = 16;
constexpr std::size_t kQuadwordBytes = 16;
constexpr std::size_t kMostBlocks = 4096;  // a chain has a few dozen; the bound only keeps a damaged file from looping

std::uint32_t word(std::span<const std::uint8_t> bytes, std::size_t at) {
  return std::uint32_t{bytes[at]} | std::uint32_t{bytes[at + 1]} << 8 | std::uint32_t{bytes[at + 2]} << 16 | std::uint32_t{bytes[at + 3]} << 24;
}

core::Outcome<std::vector<std::uint8_t>> refuse(std::size_t at, const std::string& what) {
  return core::Outcome<std::vector<std::uint8_t>>::failure("car chain, tag at file offset 0x" + core::toHexNumber(at) + ": " + what);
}

}  // namespace

core::Outcome<std::vector<std::uint8_t>> carChainStream(std::span<const std::uint8_t> file, std::size_t first, std::size_t base, const ExecutableImage* image) {
  using Result = core::Outcome<std::vector<std::uint8_t>>;
  std::vector<std::uint8_t> stream;
  std::size_t at = first;
  for (std::size_t block = 0; block < kMostBlocks; ++block) {
    if (at + kTagBytes > file.size()) return refuse(at, "the chain ends before its closing tag");
    const TransferTag tag = decodeTransferTag(word(file, at));
    if (!tag.plain) return refuse(at, "a transfer tag with flags or the interrupt bit");
    if (tag.kind == kTagReturn) {
      if (tag.quadwords != 0) return refuse(at, "a closing tag that carries data");
      return Result::success(std::move(stream));
    }
    if (tag.kind != kTagCount && tag.kind != kTagReference) return refuse(at, "a tag that is neither \"cnt\", \"ref\" nor \"ret\"");
    const std::size_t bytes = std::size_t{tag.quadwords} * kQuadwordBytes;
    std::span<const std::uint8_t> data;
    if (tag.kind == kTagCount) {
      if (at + kTagBytes + bytes > file.size()) return refuse(at, "a block that runs past the end of the file");
      data = file.subspan(at + kTagBytes, bytes);
      at += kTagBytes + bytes;
    } else {
      // The address is the executable's (a number's glyph, which the paint wrote) or an offset from `base` (the palette, which the disc holds): the executable's
      // addresses are far above any offset in a file, so the image answering says which.
      const std::uint32_t address = word(file, at + 4);
      if (image != nullptr) data = image->bytesAt(address, static_cast<std::uint32_t>(bytes));
      if (data.empty() && bytes != 0) {
        if (base + std::size_t{address} + bytes > file.size()) return refuse(at, "a block neither the executable nor the file holds");
        data = file.subspan(base + address, bytes);
      }
      at += kTagBytes;
    }
    stream.insert(stream.end(), data.begin(), data.end());
  }
  return refuse(at, "the chain does not close");
}

core::Outcome<std::vector<std::uint8_t>> carSectionStream(std::span<const std::uint8_t> file, std::size_t section, const ExecutableImage& image) {
  using Result = core::Outcome<std::vector<std::uint8_t>>;
  const auto sections = carTextureSections(file);
  if (!sections.ok()) return Result::failure(sections.error);
  if (section >= kCarFileSections) return Result::failure("car texture section " + std::to_string(section) + ": a car texture file has " + std::to_string(kCarFileSections));
  const std::size_t start = sections.value[section];
  auto stream = carChainStream(file, start + kCarChainInSection, start, &image);
  if (!stream.ok()) return Result::failure("car texture section " + std::to_string(section) + ": " + stream.error);
  return stream;
}

}  // namespace kamata::assets
