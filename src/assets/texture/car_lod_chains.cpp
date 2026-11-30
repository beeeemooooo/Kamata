#include "assets/texture/car_lod_chains.h"

#include <string>

#include "assets/texture/car_cache.h"

namespace kamata::assets {

core::Status composeCarLodChains(const CarChainSet& chains, std::span<const CarChainRef> refs, gs::ImageMemory& memory) {
  std::vector<std::span<const std::uint8_t>> played;
  for (const CarChainRef& ref : refs) {
    const std::vector<std::uint8_t>* bytes = nullptr;
    switch (ref.source) {
      case CarChainSource::Variant: bytes = ref.index < chains.variant.size() ? &chains.variant[ref.index] : nullptr; break;
      case CarChainSource::Painted: bytes = ref.index < chains.painted.size() ? &chains.painted[ref.index] : nullptr; break;
      case CarChainSource::PartSet: bytes = ref.index < chains.partSet.size() ? &chains.partSet[ref.index] : nullptr; break;
    }
    if (bytes == nullptr) return core::failed("the car has no chain " + std::to_string(ref.index) + " of source " + std::to_string(static_cast<unsigned>(ref.source)));
    played.emplace_back(*bytes);
  }
  return composeChains(played, memory);
}

}  // namespace kamata::assets
