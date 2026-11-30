#pragma once
// What an archive entry is for the geometry lifters, by the release's row (`assets::ReleaseInfo::geometry`, release.h).
#include <cstdint>
#include <optional>

#include "assets/release.h"

namespace kamata::assets::geometry {

enum class FileKind : std::uint8_t { Course, CarModel };

// What an archive entry is for the lifters: a course file, the body file of a car model, or neither.
std::optional<FileKind> kindOf(const GeometryRelease& release, std::uint16_t entry);

}  // namespace kamata::assets::geometry
