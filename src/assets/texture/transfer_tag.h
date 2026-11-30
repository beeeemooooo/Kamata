#pragma once
// The head word of a 16-byte DMA transfer tag, as the car chains use it: the low 16 bits are the quadword count, bits 28 to 30 the kind, and the bits between
// (the tag's flags and priority control) and bit 31 (the interrupt) are zero in every tag a car's file holds. (The course's chains use a stricter form,
// course_chain.h.)
#include <cstdint>

namespace kamata::assets {

inline constexpr std::uint32_t kTagCount = 1;      // "cnt": the data follows the tag
inline constexpr std::uint32_t kTagReference = 3;  // "ref": the data is at the address in the tag's second word
inline constexpr std::uint32_t kTagReturn = 6;     // "ret": the end of a chain

struct TransferTag {
  std::uint32_t kind = 0;
  std::uint32_t quadwords = 0;
  bool plain = false;  // no flags and no interrupt bit
};

constexpr TransferTag decodeTransferTag(std::uint32_t head) { return {(head >> 28) & 7u, head & 0xFFFFu, (head & 0x8FFF0000u) == 0}; }
constexpr std::uint32_t transferTagHead(std::uint32_t kind, std::uint32_t quadwords) { return (kind << 28) | quadwords; }

}  // namespace kamata::assets
