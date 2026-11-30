#pragma once
// The cars' levels of detail: ten rows of eight bytes in the executable's data, one byte per level (0 the nearest to 4 the
// farthest, 5 to 7 unused), which name the parts of a model that stand for each piece at each level. The ids index the part sets
// of the car file (car_model.h). The same tables serve every model; the draw order and what is drawn at which level are the
// renderer's (docs/formats/CAR_MODEL.md, 5).
#include <array>
#include <cstdint>
#include <cstddef>

#include "assets/file_system.h"
#include "assets/release.h"
#include "core/outcome.h"

namespace kamata::assets::geometry {

inline constexpr unsigned kCarLodLevels = 5;

enum class CarLodRow : unsigned {
  Body,             // the shell
  ChainSelectA,     // selects a row of the car's texture chains (not geometry)
  Underbody,        // the glass: drawn below level 3, first and again with the shell
  ChainSelectB,     // selects another row of texture chains
  SpinningWheels,   // the first of four wheels that spin
  FixedWheels,      // the first of four wheels that do not
  ExtraClass4,      // models 4 and 5: two further pieces
  ExtraClass8,      // model 8
  ExtraClass16,     // model 0x10
  ExtraClass17,     // model 0x11
};
inline constexpr unsigned kCarLodRows = 10;

struct CarLodTables {
  std::array<std::array<std::uint8_t, 8>, kCarLodRows> rows{};
  std::uint8_t id(CarLodRow row, unsigned level) const { return rows[static_cast<unsigned>(row)][level]; }
};

// How many parts of each of a model's part sets the levels of detail name (one more than the highest id any level takes from the
// set): the shell and its pieces from the body set (the models 4, 5, 8, 16 and 17 have the pieces of their class after the others),
// the wheels and the hub faces from the wheel set. A model's sets are exactly this long (docs/formats/CAR_MODEL.md, 4).
struct NamedPartCounts {
  std::size_t body = 0;
  std::size_t wheels = 0;
};
NamedPartCounts namedPartCounts(const CarLodTables& tables, unsigned modelNumber);

// Reads the tables from the executable of `release`.
core::Outcome<CarLodTables> readCarLodTables(FileSystem& files, const ReleaseInfo& release);

}  // namespace kamata::assets::geometry
