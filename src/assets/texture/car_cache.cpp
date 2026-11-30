#include "assets/texture/car_cache.h"

#include <string>

#include "assets/texture/chain_interpreter.h"

namespace kamata::assets {

core::Status composeChains(std::span<const std::span<const std::uint8_t>> chains, gs::ImageMemory& memory) {
  gs::ChainInterpreter interpreter(memory);
  for (std::size_t i = 0; i < chains.size(); ++i) {
    core::Status played = interpreter.play(chains[i]);
    if (!played.ok()) return core::failed("chain " + std::to_string(i) + " of the context: " + played.error);
  }
  return core::done();
}

}  // namespace kamata::assets
