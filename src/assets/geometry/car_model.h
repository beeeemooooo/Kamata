#pragma once
// A car model's geometry, lifted from its body file: R5.ALL entry 269 + 10 x model (docs/formats/CAR_MODEL.md). The file is a
// table of five sections; two of them are part sets, lists of (source, word) records of the car's parts: the body's (parts
// that stand for the shell at each level of detail, and the pieces drawn with it) and the wheels' (four wheels at each level, and
// two hub faces). The variants of a car (paint, number) are other files and change the textures, not this geometry.
#include <array>
#include <cstdint>
#include <vector>

#include "assets/geometry/car_part.h"
#include "assets/geometry/file_view.h"
#include "core/outcome.h"

namespace kamata::assets::geometry {

// A piece of the car's drop shadow: points on the ground under the car, in the car's own frame (the units of its parts). The
// shadow is a chain of such pieces; how a piece's points join into triangles is the renderer's (the original's program builds the
// volume at run time) and the flags are kept as the data has them (0 and 0x40, alternating).
struct ShadowPiece {
  std::uint8_t flags = 0;
  std::vector<std::array<float, 3>> points;
};

// One light-trail ribbon of the car (the section at +0x10, docs/formats/CAR_MODEL.md 7; the draw `0x226A98` reads it, docs/behaviour/render-trails.md 1.4): the lamp channel it belongs to
// (0 the front lamps, 1 the tail lamps, 2 the centre lamp: which finished flag and which level gate it), two points in the car's own frame (the units of its parts: point A is the lamp,
// point B an offset from it) and the colour of each end as the bytes the file has (the picture shows the byte as it is).
struct TrailRecord {
  std::uint8_t channel = 0;
  std::array<float, 3> a{}, b{};
  std::array<std::uint8_t, 3> colourA{}, colourB{};
};

struct CarModel {
  std::vector<CarPart> body;      // the part set at offset 8 of the file's section table
  std::vector<CarPart> wheels;    // the part set at offset 0x14
  std::vector<ShadowPiece> shadow;  // the chain of pieces at offset 0xC, up to the section at 0x10
  std::vector<TrailRecord> trails;  // the section at offset 0x10, up to the wheel set: the light-trail ribbons, in the file's order
};

core::Outcome<CarModel> liftCarModel(const FileView& file);

}  // namespace kamata::assets::geometry
