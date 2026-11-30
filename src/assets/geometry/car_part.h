#pragma once
// One part of a car model, lifted from its source (docs/formats/CAR_MODEL.md, 3): chunks of blocks, a block being the header of
// a packet tag and either the draw state to set (type 0) or a run of vertices that draw as one triangle strip (types 1 to 16,
// which say what each vertex carries). The game draws a car on the main processor, one vertex at a time; what its programs do
// to a vertex at run time (lighting, the environment map, the cull of strips that leave the screen) is not part of the data
// and is not lifted: a triangle here is every triangle of the strip, before that cull.
#include <cstddef>
#include <cstdint>
#include <vector>

#include "assets/geometry/file_view.h"
#include "assets/geometry/mesh.h"
#include "core/outcome.h"

namespace kamata::assets::geometry {

// A block's type, as the data states it: 1 to 3 carry a colour, 4 to 9 a normal and a texture coordinate (and 5 and 7 an alpha),
// 10 to 16 only a texture coordinate and take their colour from the car's table of that type at run time.
inline constexpr std::uint8_t kLastBlockType = 16;
inline constexpr bool hasEnvironmentPass(std::uint8_t type) { return type >= 6 && type <= 9; }  // drawn a second time, environment-mapped
inline constexpr bool takesTableColour(std::uint8_t type) { return type >= 10; }

struct CarRange {
  DrawRange draw;
  std::uint8_t blockType = 0;
};

// One range per block, in the order the part draws them.
using CarMesh = Mesh<CarVertex, CarRange>;

struct CarPart {
  CarMesh mesh;
  std::uint32_t chunks = 0;
  std::size_t sourceBytes = 0;  // how far the walk went from the start of the source (chunk sizes added up)
  // The top byte of the part's record word in its part set (`liftPartSet`; 0x80 when the part was lifted alone): the strength its environment pass adds the map at, the pass's fixed alpha (0x80 the whole map, 0x40,
  // 0x20, 0 none). Read by the menus' engines (docs/formats/MENU_REFLECTION.md 2); the race's cars and scenery objects add at 0x80 whatever it says (not examined for them).
  std::uint8_t reflectionStrength = 0x80;
};

// Lifts the part whose source starts at `sourceAt` in the file. The source has no length of its own: the walk ends at the first
// chunk of size zero, or at the end of the file.
core::Outcome<CarPart> liftCarPart(const FileView& file, std::size_t sourceAt);

}  // namespace kamata::assets::geometry
