#include "assets/geometry/car_lod_tables.h"

#include <algorithm>

namespace kamata::assets::geometry {

NamedPartCounts namedPartCounts(const CarLodTables& tables, unsigned modelNumber) {
  constexpr std::size_t kEnvironmentPart = 0xE;  // the piece drawn at the two nearest levels of the models below 16
  constexpr std::size_t kHubFaces = 0x11;        // the last two parts of the wheel set are the hub faces
  std::size_t highestBody = 0, highestWheel = kHubFaces;
  for (unsigned level = 0; level < kCarLodLevels; ++level) {
    highestBody = std::max<std::size_t>(highestBody, tables.id(CarLodRow::Body, level));
    if (level < 2 && modelNumber < 16) highestBody = std::max(highestBody, kEnvironmentPart);
    if (level < 3) highestBody = std::max<std::size_t>(highestBody, tables.id(CarLodRow::Underbody, level));
    if (level < 4) highestWheel = std::max<std::size_t>(highestWheel, tables.id(CarLodRow::SpinningWheels, level) + 3u);
    if (level < 3) highestWheel = std::max<std::size_t>(highestWheel, tables.id(CarLodRow::FixedWheels, level) + 3u);
    if (level >= 4) continue;
    switch (modelNumber) {
      case 4:
      case 5: highestBody = std::max<std::size_t>(highestBody, tables.id(CarLodRow::ExtraClass4, level) + 1u); break;
      case 8: highestBody = std::max<std::size_t>(highestBody, tables.id(CarLodRow::ExtraClass8, level)); break;
      case 16: highestBody = std::max<std::size_t>(highestBody, tables.id(CarLodRow::ExtraClass16, level)); break;
      case 17: highestBody = std::max<std::size_t>(highestBody, tables.id(CarLodRow::ExtraClass17, level) + (level < 3 ? 1u : 0u)); break;
      default: break;
    }
  }
  return {highestBody + 1, highestWheel + 1};
}

core::Outcome<CarLodTables> readCarLodTables(FileSystem& files, const ReleaseInfo& release) {
  using Result = core::Outcome<CarLodTables>;
  CarLodTables tables;
  std::array<std::uint8_t, kCarLodRows * 8> bytes{};
  if (auto s = readExactly(files, release.bootExecutable, release.geometry.carLodTableOffset, bytes); !s.ok()) {
    return Result::failure("the car level-of-detail tables: " + s.error);
  }
  for (unsigned row = 0; row < kCarLodRows; ++row)
    for (unsigned level = 0; level < 8; ++level) tables.rows[row][level] = bytes[row * 8 + level];
  return Result::success(tables);
}

}  // namespace kamata::assets::geometry
