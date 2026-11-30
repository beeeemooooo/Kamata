#pragma once
// A bundle of a car's texture chains (docs/formats/CAR_PAINT.md, 5): the entries `+1` to `+3` of a model (one per body variant: twelve chains, the texels and palettes
// of the model's levels of detail) and `+7` to `+9` (five chains, the wheels' hub faces). Word 0 is the count, words 1 to count the offsets of the chains from the
// start of the entry; a chain is a DMA chain (a "cnt" tag, its data, a "ret" tag) whose data is a flat GIF stream.
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "core/outcome.h"

namespace kamata::assets {

inline constexpr std::size_t kCarVariantBundleEntry = 1;  // `+1` plus the body variant
inline constexpr std::size_t kCarPartSetBundleEntry = 7;  // `+7` plus the body variant
inline constexpr std::size_t kCarVariantChains = 12;
inline constexpr std::size_t kCarPartSetChains = 5;

// The GIF stream of chain `index` of the bundle `entry`. Fails, naming what is wrong, for a count other than `expected`, an offset outside the entry or a chain that does
// not walk.
core::Outcome<std::vector<std::uint8_t>> carBundleChain(std::span<const std::uint8_t> entry, std::size_t expected, std::size_t index);

}  // namespace kamata::assets
