#pragma once
// Which chains a car's draw plays before its parts at each level of detail, and which state of the texture cache each part's draw sees (docs/formats/CAR_PAINT.md,
// 5). The game's car draw (0x227298) sends the chains of three bundles (car_chain_bundle.h, car_texture_file.h) into the cache, chosen by two rows of the
// level-of-detail tables, and its parts draw between them: a part's texture is what the cache holds once the leading chains have played. Pure arithmetic over the
// tables: no chain bytes and no image memory here (car_lod_chains.h plays them).
#include <cstddef>
#include <cstdint>
#include <vector>

#include "assets/geometry/car_lod_tables.h"

namespace kamata::assets {

enum class CarChainSource : std::uint8_t {
  Variant,  // the body variant's bundle of twelve chains (the texels and palettes)
  Painted,  // a section of the car's own painted texture file
  PartSet,  // the part-set bundle of five chains (the hub faces)
};

struct CarChainRef {
  CarChainSource source = CarChainSource::Variant;
  std::uint8_t index = 0;

  auto operator<=>(const CarChainRef&) const = default;
};

enum class CarPartSet : std::uint8_t { Body, Wheels };

// The levels below this play the second row's chains and the underbody's, and draw the underbody (`carLodChains`; `carDrawnParts`, assets/geometry/car_draw_parts.h).
inline constexpr unsigned kCarLevelsWithSecondRow = 3;

// The chains a car's draw at `level` (0 to 4) plays, in the order the chip takes them. The game builds its draw list backwards (each chain call is pushed on a stack
// that runs last in, first out), so this is the reverse of the order the code calls them in: the second row's texels and palette section (levels 0 to 2), the
// first row's texels, section and second texel chain, the hub faces' chains (levels 0 to 3; levels 1 and 2 play two), and at levels 0 to 2 the chain of the
// underbody's own call, which runs on a second list that follows the first. The underbody's later call (the glass proper) draws with the whole cache, every chain of
// this list played: `carDrawnParts` (assets/geometry/car_draw_parts.h) lists it at that state (docs/behaviour/car-draw-passes.md 9).
std::vector<CarChainRef> carLodChains(const geometry::CarLodTables& tables, unsigned level);

}  // namespace kamata::assets
