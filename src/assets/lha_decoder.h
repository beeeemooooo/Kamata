#pragma once
// The decoder of the cinematic's cards (docs/formats/CINEMATIC.md 6.1): the game's `0x2488C8` and its helpers `0x2489A0`, `0x2489E0`, `0x248AF8`, `0x248BB8`, `0x248E28`, a decoder of the LHA "lh6" family: a leading byte
// counts the blocks; a block is a 16-bit count of symbols, a table of code lengths for the lengths of the code tables (19 symbols, 5-bit count, a gap of up to three zeros after the third), a table for the literal and
// length symbols (510 symbols, 9-bit count, runs of zeros coded by the first three symbols of the length table) and a table for the distances (16 symbols, 4-bit count), then the symbols. A literal is a byte; a symbol of
// 256 or more is a match of `symbol - 253` bytes from `distance + 1` back, a distance symbol `p` over 1 being `(1 << (p - 1))` plus `p - 1` more bits. Bits are read most significant first and the codes are the
// canonical ones (shorter first, then the symbol's order). Written from the game's code and the standard's description; no third-party source.
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "core/outcome.h"

namespace kamata::assets {

// Decodes `packed` (the leading block count included). Refuses a stream that ends inside a block, a code table that is over-subscribed or empty where a code is read, a distance past the start of the output and an output
// over `maxBytes`.
core::Outcome<std::vector<std::uint8_t>> lhaDecode(std::span<const std::uint8_t> packed, std::size_t maxBytes);

}  // namespace kamata::assets
