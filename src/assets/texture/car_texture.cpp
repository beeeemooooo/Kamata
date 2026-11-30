#include "assets/texture/car_texture.h"

#include "assets/texture/car_cache.h"
#include "assets/texture/car_texture_readback.h"
#include "core/fixed_split.h"

namespace kamata::assets {

std::vector<CarTextureSet> buildCarTextures(std::span<const CarTextureContext> contexts, unsigned threads) {
  std::vector<CarTextureSet> sets(contexts.size());
  std::vector<std::uint64_t> weights(contexts.size());
  for (std::size_t i = 0; i < contexts.size(); ++i) weights[i] = 1 + contexts[i].tex0s.size();
  const std::vector<core::IndexRange> blocks = core::splitByWeight(weights, core::partsFor(contexts.size(), threads));
  core::runBlocks(blocks, [&](std::size_t, core::IndexRange block) {
    for (std::size_t i = block.begin; i < block.end; ++i) {
      CarTextureSet& set = sets[i];
      gs::ImageMemory memory;
      set.composition = composeChains(contexts[i].chains, memory);
      for (std::uint64_t tex0 : contexts[i].tex0s) {
        set.textures.push_back(set.composition.ok() ? readCarTexture(memory, tex0) : core::Outcome<CpuTexture>::failure(set.composition.error));
      }
    }
  });
  return sets;
}

}  // namespace kamata::assets
