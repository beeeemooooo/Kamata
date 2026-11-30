#pragma once
// A car's reflection facts (docs/formats/ENV_MAP.md 3; docs/status/k3b-cars.md 8): what `0x226EB0`'s caller hands the reflection map's builder `0x226460` for a car, from where the car is on the
// course: the mode and fade (`0x226298`), the course's heading at the car (`0x20C790`), the map's two offsets into the panorama and the choice of texture function. Pure functions over `ReflectionData`
// and the course; nothing here knows an address.
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "core/angle.h"
#include "core/convert.h"
#include "sim/car_record.h"
#include "sim/course_data.h"
#include "sim/draw_data.h"
#include "sim/race_record.h"
#include "sim/sim_fault.h"

namespace kamata::sim {

// The values the map is made from. `angle` turns the sphere's grid about its centre; `heading` and `uOffset` are the strips' texture offsets in 1/16 texel (the picture is the panorama
// wrapped on the sphere); `decal` is the texture function of the environment pass (the map replaces the surface's colour instead of multiplying it).
struct CarReflection {
  std::uint32_t mode = 0;     // 0: no map, 1: the tunnel's strips, 2: the sky and the open road's strips, 3: as 2 with the third strip picture (D1104, D1133); the row's mode, at most `kMaxReflectionMode`
  std::int32_t fade = 0;      // 0 to 128: the colour of the map's strips and sky (0x80 is one)
  float angle = 0;            // the course's heading at the car, radians
  std::int32_t heading = 0;   // the strips' V offset: the car's place across the road, truncated to 1/512, plus 0x800
  std::int32_t uOffset = 0;   // the strips' U offset: the car's progress along the course, folded to 0 to 0x2000
  bool decal = false;
};

namespace reflection_detail {

constexpr float kFadeRamp = 3.0f;   // the nodes over which the map fades in and out at the ends of a row
constexpr std::int32_t kHeadingBase = 0x800;
constexpr std::int32_t kTurn = 0x2000;

struct ModeAndFade {
  std::uint32_t mode = 0;
  std::int32_t fade = 0;
};

// 0x226298: the row of the table that holds the position `p` (the node plus the car's fraction), found by walking forward from the table's first row as the original does (a position between two rows is found in the rows that follow, the next table's, as in memory), its mode and the fade
// (`3` at most, `p - start` at the start, `end - p` at the end, over 3 times 128). A table the position runs off is the original's read past it: refused.
inline ModeAndFade modeAndFade(const std::vector<ReflectionRow>& rows, std::size_t first, float p) {
  std::size_t at = first;
  const auto row = [&](std::size_t i) -> const ReflectionRow& {
    if (i >= rows.size()) throw SimFault("reflection 0x226298: the position " + std::to_string(p) + " is past the table's last row (" + std::to_string(rows.size()) + " rows)");
    return rows[i];
  };
  bool searching = p < row(at).start || row(at).end <= p;   // the original's loop: the first row is taken when it holds p, else the search walks on to the next row that starts at or before p
  while (searching) {
    do ++at;
    while (p < row(at).start);
    searching = row(at).end <= p;
  }
  const ReflectionRow& r = row(at);
  float ramp = kFadeRamp;
  if (p <= r.start + kFadeRamp) ramp = p - r.start;
  else if (r.end - kFadeRamp < p) ramp = r.end - p;
  return {r.mode, core::truncateToInt32((ramp * 128.0f) / kFadeRamp)};
}

// The strips' U offset: a quarter of the car's key (+0x1F4, 100 a unit of the course; divided toward zero), negated when the course runs reverse, folded into one turn of the
// panorama (0x2000 is 128 texels) the way the original's integer code does it (for a quarter of 0 the offset is a whole turn).
inline std::int32_t folded(std::int32_t key, bool reverse) {
  const std::int32_t quarter = (key < 0 ? key + 3 : key) >> 2;
  const std::int32_t signedQuarter = reverse ? -quarter : quarter;
  if (signedQuarter < 0) {
    const std::int32_t magnitude = -signedQuarter;
    return magnitude % kTurn;
  }
  return kTurn - signedQuarter % kTurn;
}

}  // namespace reflection_detail

// The car's reflection facts where it is on the course: the race's surface word picks the table, its direction word and game state word the offsets and the texture function.
inline CarReflection carReflection(const ReflectionData& data, const Race& race, const CourseView& course, const Car& car) {
  const std::uint32_t group = race.surfaceWord;
  if (group >= data.first.size()) throw SimFault("reflection: the surface word is not one of the loaded tables'");
  const auto nodeIndex = static_cast<std::int32_t>(car.node);
  const std::int32_t count = course.count();
  if (count <= 0 || nodeIndex >= count) throw SimFault("reflection 0x20C790: a node outside the course");
  const reflection_detail::ModeAndFade picked = reflection_detail::modeAndFade(data.rows, data.first[group], static_cast<float>(nodeIndex) + car.carFraction);
  CarReflection out;
  out.mode = picked.mode;
  out.fade = picked.fade;
  // 0x20C790 reads the segment record's `angle` (+0x18, the one the aim steps by), not the road angle (+4): D1131.
  out.angle = core::interpolateAngle(course.segmentRecord(nodeIndex).angle, course.segmentRecord((nodeIndex + 1) % count).angle, car.carFraction);
  out.heading = core::truncateToInt32(car.acrossOverWidth * 512.0f) + reflection_detail::kHeadingBase;
  out.uOffset = reflection_detail::folded(static_cast<std::int32_t>(car.trackKey), race.reverse != 0);
  out.decal = race.courseSub == 2 || picked.mode == 1;
  return out;
}

}  // namespace kamata::sim
