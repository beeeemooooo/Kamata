#pragma once
// The compression of the entries of R5.ALL (docs/formats/R5_ALL.md, 4): a 10-byte header and groups of flag bits over literal
// bytes and back references.
#include <cstdint>
#include <span>
#include <vector>

#include "core/outcome.h"

namespace kamata::assets {

constexpr std::size_t kR5PackedHeaderBytes = 10;

// Unpacks the stored bytes of a compressed entry, which are the header and the stream and nothing else. `unpackedBytes` is the
// size the table gives. Fails, saying what disagrees, when the header's sizes differ from the table's or from the stored size,
// its parameters are outside what the format can mean, a reference reaches before the start or past the end of the output, the
// stream ends early, or bytes are left over.
core::Outcome<std::vector<std::uint8_t>> unpackR5(std::span<const std::uint8_t> stored, std::uint32_t unpackedBytes);

}  // namespace kamata::assets
