#pragma once
// A hash and the counts of lifted geometry, for the tests and the survey that must see the same geometry on every host and for
// every thread count. The hash runs over a canonical serialization (every field in a fixed order, floats by their bits), never
// over the bytes of a struct, so padding and layout do not enter.
#include <cstdint>

#include "assets/geometry/car_model.h"
#include "assets/geometry/course_geometry.h"

namespace kamata::assets::geometry {

struct GeometryCounts {
  std::uint64_t vertices = 0;
  std::uint64_t triangles = 0;
  std::uint64_t ranges = 0;     // draw ranges: one per strip batch or per car block
  std::uint64_t billboards = 0; // billboard quads (anchors)
  std::uint64_t billboardBatches = 0;
  std::uint64_t redraws = 0;
  std::uint64_t flips = 0;
  std::uint64_t glowPoints = 0;  // points of light of the glow batches
  std::uint64_t sprites = 0;     // flare sprites
  std::uint64_t shadowPieces = 0;
  std::uint64_t trailRecords = 0;  // light-trail ribbons of the car models

  void add(const GeometryCounts& o);
  bool operator==(const GeometryCounts&) const = default;
};

GeometryCounts countGeometry(const PassGeometry& pass);
GeometryCounts countGeometry(const CourseGeometry& course);
GeometryCounts countGeometry(const CarPart& part);
GeometryCounts countGeometry(const CarModel& model);

std::uint64_t hashGeometry(const PassGeometry& pass);
std::uint64_t hashGeometry(const CourseGeometry& course);
std::uint64_t hashGeometry(const CarPart& part);
std::uint64_t hashGeometry(const CarModel& model);

}  // namespace kamata::assets::geometry
