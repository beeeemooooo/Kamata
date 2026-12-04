#pragma once
#include <span>
#include <string_view>

namespace kamata::tool {

inline constexpr const char* kTableUsage =
    "usage: kamatatool materials table <disc> (--course N | --all) [--check] [--threads N]\n"
    "       kamatatool materials table <disc> --car-roles <out.tsv> [--labels docs/materials/labels.tsv] [--threads N]\n";

// materials table <disc> (--course N | --all) [--check]: RT plan piece M3. Builds the runtime material table (render/frontend/material_table.h) of each course's prepared scene (the frame tools' race: three cars) and prints,
// per course and in all, the course textures by class and by source, then the cars' textures of all 18 models (course 0, as the material sheets have them) the same way, and the keys that fell back. `--check` exits 1
// when any key is unclassified. materials table <disc> --car-roles <out.tsv>: writes the car role labels (docs/materials/car_roles.tsv) by giving each user of a pooled picture the label of that picture's `carpoolN` row in the
// labels file, and checks that a second colour entry and number name the same roles. Exit 0, 1 for a failed check, 2 usage or a disc that cannot be read.
int runMaterialsTable(std::span<const std::string_view> args);

}  // namespace kamata::tool
