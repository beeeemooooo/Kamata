#pragma once
// The scenery objects' models and pictures (docs/behaviour/scenery-objects.md 1.1 and 2.3): entry 0 of the course group's pack is the part set of every object, and the entries 1 to 0x13 are the texture
// chains of the types, each uploaded to the same place of the graphics chip's memory (the 4-bit atlas at block 0x1A80, its palettes after it), so a part's pictures are its own type's chain's. Every key
// of a type's parts names the whole atlas and one of its palettes; only a small rectangle of the atlas is sampled, so the type's textures are cut to the rectangle all its parts sample (one texel more on each
// side for the filter) and the parts' texture coordinates are moved into it. Load-time and stateless (D55).
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "assets/render_assets.h"
#include "assets/scenery_pack.h"
#include "core/outcome.h"

namespace kamata::assets {

// What the race asks of the pack for one type of object: the parts it draws (a run of entry 0's part set), the entry of its texture chain and whether it is drawn again with the environment (sky) pass.
// The numbers are the game's (`sim::kSceneryTypes`); the load layer fills the request, this layer does not know the simulation.
struct SceneryTypeRequest {
  std::uint32_t type = 0;
  std::uint32_t firstPart = 0;
  std::uint32_t parts = 0;
  std::uint32_t textureEntry = 0;
  bool environment = false;
};

// Lifts entry 0 of `pack` as a part set and, for each requested type (each once, ascending), its textures. Fails, naming the type, for a part the set lacks, a block of type 10 to 16 (they take the car's
// table colour, which an object has none of), a key with mip levels or one the type's other keys do not match in size, a chain that does not play and a key the chain did not write.
core::Outcome<RenderScenery> liftScenery(const SceneryPack& pack, std::span<const SceneryTypeRequest> types, unsigned threads);

// What the check of one type found: how many keys its parts name, how many texels of them some draw samples, and how many of those and of the palette entries its own chain did not write (the texels
// that two playings of the chain on a zero and a 0xFF memory read differently).
struct SceneryTextureCoverage {
  std::uint32_t type = 0;
  std::size_t keys = 0;
  std::size_t sampledTexels = 0;
  std::size_t unwrittenTexels = 0;
  std::size_t unwrittenPaletteEntries = 0;
};

// The check of 2.3: for each requested type, whether the texels its parts sample and the palette entries they read are all written by the type's own chain. Fails as `liftScenery` does on the parts and the chain.
core::Outcome<std::vector<SceneryTextureCoverage>> checkSceneryTextures(const SceneryPack& pack, std::span<const SceneryTypeRequest> types);

}  // namespace kamata::assets
