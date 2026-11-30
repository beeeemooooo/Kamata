#pragma once
// One course file or car body file lifted, checked, counted and hashed: what the survey does for every file of a disc and the
// oracle comparison does for every image of a load, in one place so that the two cannot drift apart.
#include <cstdint>
#include <string>
#include <vector>

#include "assets/geometry/car_lod_tables.h"
#include "assets/geometry/file_view.h"
#include "assets/geometry/geometry_hash.h"
#include "assets/geometry/release_geometry.h"

namespace kamata::assets::geometry {

struct LiftedFile {
  bool lifted = false;  // the file decoded
  std::uint64_t hash = 0;
  std::uint64_t visibilityHash = 0;  // a course's visibility lists (not part of `hash`, which the K2 gate fixed); zero for a car model
  GeometryCounts counts;
  std::vector<std::string> problems;  // why it did not decode, or what its invariants found wrong
};

// Lifts `file` as a course, or as the car model `carModel`. A course is lifted a second time on several threads and its hash must
// not change: the blocks are cut by index and the geometry must not depend on how many threads lift them.
LiftedFile liftFile(const FileView& file, FileKind kind, unsigned carModel, const CarLodTables& lodTables);

}  // namespace kamata::assets::geometry
