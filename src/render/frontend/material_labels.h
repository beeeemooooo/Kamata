#pragma once
// The compiled-in label rows (the data behind `courseLabel` and `carRoleLabel`, material_table.h). The rows are in `material_labels.inc`, which scripts/gen_material_labels.py writes from docs/materials/labels.tsv and
// docs/materials/car_roles.tsv (RT plan rule M-3: a Kamata-authored table keyed by ids is Kamata's data and is compiled in). Sorted by (course, key), bytewise, so that a lookup is a binary search.
#include <cstdint>
#include <span>

#include "render/frontend/material_signals.h"

namespace kamata::render::detail {

struct LabelRow {
  std::uint8_t course;    // the course number; `kCarCourse` for a car role row
  MaterialClass classId;
  std::uint8_t percent;   // confidence, 0 to 100
  const char* key;        // `textureKeyText` for a course row, the role text for a car row
};

inline constexpr std::uint8_t kCarCourse = 0xFF;

std::span<const LabelRow> labelRows();

// The course keys drawn on the drivable surface (`material_drivable.inc`, from docs/materials/drivable.tsv), sorted by course and key.
struct DrivableRow {
  std::uint8_t course;
  const char* key;
};
std::span<const DrivableRow> drivableRows();   // the course rows, then the car rows (sorted within each by course and key)

}  // namespace kamata::render::detail
