#include "assets/car_extra_hinges.h"

#include <cmath>
#include <string>

namespace kamata::assets {
namespace {

struct ExtraHingeRow {
  std::int32_t model;
  std::uint8_t piece;
  CarExtraTurn turn;
  std::int8_t angle;   // which of the four angles is the piece's fixed turn, -1 none
};
// The table's seven points in its order (`0x227298`: the classes 4 and 5 take two points and the first two angles, 8 one point and none, 16 and 17 one point and the third and fourth angle).
constexpr std::array<ExtraHingeRow, kCarExtraHinges> kRows = {{
    {4, 0, CarExtraTurn::Lamp, 0}, {4, 1, CarExtraTurn::Lamp, 1}, {5, 0, CarExtraTurn::Lamp, 0}, {5, 1, CarExtraTurn::Lamp, 1},
    {8, 0, CarExtraTurn::Lamp, -1}, {16, 0, CarExtraTurn::Steering, 2}, {17, 0, CarExtraTurn::Steering, 3},
}};
constexpr bool piecesFit() {
  for (const ExtraHingeRow& row : kRows) {
    if (row.piece >= kCarExtraPiecesMost) return false;
  }
  return true;
}
static_assert(piecesFit(), "a model has more hinged pieces than kCarExtraPiecesMost");

}  // namespace

unsigned carExtraHingeCount(std::int32_t model) {
  unsigned count = 0;
  for (const ExtraHingeRow& row : kRows) count += row.model == model ? 1u : 0u;
  return count;
}

core::Outcome<CarExtraHinges> readCarExtraHinges(const ExecutableImage& image, const ReleaseInfo& release) {
  using Result = core::Outcome<CarExtraHinges>;
  constexpr std::uint32_t kPointBytes = 0x10;
  ImageReader reader(image);
  CarExtraHinges out;
  for (std::size_t row = 0; row < kCarExtraHinges; ++row) {
    const ExtraHingeRow& rule = kRows[row];
    CarExtraHinge& hinge = out[row];
    hinge.model = rule.model;
    hinge.piece = rule.piece;
    hinge.turn = rule.turn;
    for (std::uint32_t axis = 0; axis < 3; ++axis) hinge.hinge[axis] = reader.f32(release.carExtra.hingeTable + kPointBytes * static_cast<std::uint32_t>(row) + 4 * axis);
    hinge.hasFixedTurn = rule.angle >= 0;
    if (hinge.hasFixedTurn) hinge.fixedTurn = reader.f32(release.carExtra.angleTable + 4 * static_cast<std::uint32_t>(rule.angle));
  }
  if (!reader.status().ok()) return Result::failure(reader.status().error);
  for (const CarExtraHinge& hinge : out) {
    if (!std::isfinite(hinge.hinge[0]) || !std::isfinite(hinge.hinge[1]) || !std::isfinite(hinge.hinge[2]) || !std::isfinite(hinge.fixedTurn)) {
      return Result::failure("a hinge of model " + std::to_string(hinge.model) + " is not finite");
    }
  }
  for (const std::size_t first : {std::size_t{0}, std::size_t{2}}) {
    const CarExtraHinge &a = out[first], &b = out[first + 1];
    if (a.hinge[0] != -b.hinge[0] || a.hinge[1] != b.hinge[1] || a.hinge[2] != b.hinge[2] || a.fixedTurn != -b.fixedTurn) {
      return Result::failure("the two lamp hinges of model " + std::to_string(a.model) + " are not mirror images across x");
    }
  }
  return Result::success(out);
}

}  // namespace kamata::assets
