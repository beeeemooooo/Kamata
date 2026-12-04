#pragma once
#include <span>
#include <string_view>

namespace kamata::tool {

inline constexpr const char* kRoadUsage = "usage: kamatatool materials road <disc> (--course N | --all) [--out docs/materials/drivable.tsv] [--stats] [--threads N]\n";

// materials road <disc> (--course N | --all) [--out file.tsv]: RT plan piece M5. Finds the course keys that are drawn on the drivable surface. The simulation's course is a ring of nodes (a centre point, a segment with its left and
// right width: `assets::CoursePack`), not a mesh, so the road is a corridor along the ring: a triangle of the render scene is on the road when its centre is within the segment's width of the ring's centre line in the
// plan and within `kRoadHeight` of its height, and it faces up. A key is drivable when at least a fifth of the area of its up-facing triangles is on the road, that road area is at least a twentieth of the course's road area in all, and at least `kMinRoadTriangles` of its triangles are on it (see the constants in the .cpp for why). The rows
// (course, key, area on the road, share) are Kamata's own data, text only (rule M-1), and the input of scripts/gen_material_labels.py. `--stats` also prints the diagnostics of the corridor.
int runMaterialsRoad(std::span<const std::string_view> args);

}  // namespace kamata::tool
