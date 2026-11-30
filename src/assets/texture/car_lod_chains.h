#pragma once
// Playing a car's chains on the texture cache in the order the rule gives (car_lod_rule.h). A car's chains are the bundles' streams and the sections of its painted
// file; composing a prefix of a level's list on an image memory gives the cache a part's draw sees (docs/formats/CAR_PAINT.md, 5). Load-time and stateless (D55).
#include <array>
#include <cstdint>
#include <span>
#include <vector>

#include "assets/texture/car_lod_rule.h"
#include "assets/texture/car_texture_file.h"
#include "assets/texture/gs_image_memory.h"
#include "core/status.h"

namespace kamata::assets {

// A car's chains, in the bundles' own order.
struct CarChainSet {
  std::vector<std::vector<std::uint8_t>> variant;  // kCarVariantChains
  std::vector<std::vector<std::uint8_t>> partSet;  // kCarPartSetChains
  std::array<std::vector<std::uint8_t>, kCarFileSections> painted;
};

// Plays the chains of `refs` on `memory` in order (on what it already holds: a caller may play a list in pieces). Fails, naming the reference, when the set lacks it
// or a chain does not play.
core::Status composeCarLodChains(const CarChainSet& chains, std::span<const CarChainRef> refs, gs::ImageMemory& memory);

}  // namespace kamata::assets
