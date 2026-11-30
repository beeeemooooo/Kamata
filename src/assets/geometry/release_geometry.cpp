#include "assets/geometry/release_geometry.h"

#include <algorithm>

namespace kamata::assets::geometry {

std::optional<FileKind> kindOf(const GeometryRelease& release, std::uint16_t entry) {
  if (std::find(release.courseEntries.begin(), release.courseEntries.end(), entry) != release.courseEntries.end()) return FileKind::Course;
  if (entry >= release.firstCarEntry && entry < release.firstCarEntry + release.carModels * release.entriesPerCar &&
      (entry - release.firstCarEntry) % release.entriesPerCar == 0) {
    return FileKind::CarModel;
  }
  return std::nullopt;
}

}  // namespace kamata::assets::geometry
