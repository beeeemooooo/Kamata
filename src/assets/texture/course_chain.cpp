#include "assets/texture/course_chain.h"

#include <cstdio>
#include <string>

namespace kamata::assets {
namespace {

constexpr std::size_t kTagBytes = 16;
constexpr std::uint32_t kIdCount = 1;   // "cnt": the data follows the tag
constexpr std::uint32_t kIdReturn = 6;  // "ret": the end of a chain that was called
constexpr std::uint32_t kVifNop = 0;
constexpr std::uint32_t kVifDirect = 0x50;      // sends the quadwords that follow straight to the GIF (the HUD's files use this one or the next)
constexpr std::uint32_t kVifDirectHigh = 0x51;  // the same, ahead of other transfers (the course's files and some of the HUD's)

std::uint32_t word(std::span<const std::uint8_t> bytes, std::size_t at) {
  return std::uint32_t{bytes[at]} | std::uint32_t{bytes[at + 1]} << 8 | std::uint32_t{bytes[at + 2]} << 16 | std::uint32_t{bytes[at + 3]} << 24;
}

core::Outcome<std::vector<std::uint8_t>> refuse(std::size_t at, const char* what) {
  char text[160];
  std::snprintf(text, sizeof text, "course texture chain, tag at offset 0x%zX: %s", at, what);
  return core::Outcome<std::vector<std::uint8_t>>::failure(text);
}

}  // namespace

core::Outcome<std::vector<std::uint8_t>> extractChainGifStream(std::span<const std::uint8_t> chain, DirectCodes codes) {
  std::vector<std::uint8_t> stream;
  std::size_t at = 0;
  while (true) {
    if (at + kTagBytes > chain.size()) return refuse(at, "the chain ends before its closing tag");
    const std::uint32_t head = word(chain, at);
    const std::uint32_t quadwords = head & 0xFFFFu;
    const std::uint32_t id = (head >> 28) & 7u;
    // Bits 16 to 27 (the tag's flags and the prefix control) and bit 31 (the interrupt) are zero, as is the address; the upper half is
    // a no-op, then the code that says what the data is.
    if ((head & 0x8FFF0000u) != 0 || word(chain, at + 4) != 0) return refuse(at, "a transfer tag with flags or an address");
    if (word(chain, at + 8) != kVifNop) return refuse(at, "the first vector-unit code is not a no-op");
    const std::uint32_t code = word(chain, at + 12);
    if (id == kIdReturn) {
      if (quadwords != 0 || code != 0) return refuse(at, "a closing tag that carries data");
      if (at + kTagBytes != chain.size()) return refuse(at, "bytes after the closing tag");
      return core::Outcome<std::vector<std::uint8_t>>::success(std::move(stream));
    }
    if (id != kIdCount) return refuse(at, "a tag that is neither \"cnt\" nor \"ret\"");
    const bool codeAllowed = (code >> 24) == kVifDirectHigh || (codes == DirectCodes::Either && (code >> 24) == kVifDirect);
    if (!codeAllowed || (code & 0xFFFFu) != quadwords || (code & 0x00FF0000u) != 0) {
      return refuse(at, "the vector-unit code is not a direct transfer of the block's own quadword count");
    }
    const std::size_t bytes = std::size_t{quadwords} * 16;
    if (at + kTagBytes + bytes > chain.size()) return refuse(at, "a block that runs past the end of the chain");
    stream.insert(stream.end(), chain.begin() + static_cast<std::ptrdiff_t>(at + kTagBytes), chain.begin() + static_cast<std::ptrdiff_t>(at + kTagBytes + bytes));
    at += kTagBytes + bytes;
  }
}

}  // namespace kamata::assets
