#include "ui/menu/kit/ext/vs_frame_race.h"

#include <string>

#include "ui/menu/kit/ext/vs_names.h"

namespace kamata::ui::menu::kit::ext::vs {

namespace {

constexpr std::uint32_t kLastCourseOfTheClass = 6, kClassLaps = 3, kLongLaps = 10, kFirstFixedPaintCar = 0x12;
constexpr std::uint8_t kVariantNextRow = 2;   // the variant byte 2 reads the next row's variant (`0x304A50 + 12 * car + 12`)

core::Outcome<PlayerChoice> playerOf(const Pool& pool, std::uint32_t player, const exe::CarRows& cars) {
  using Result = core::Outcome<PlayerChoice>;
  const std::uint32_t base = kPlayerRecordBytes * player;
  PlayerChoice out;
  out.car = byteAt(pool, kPlayerBytes + player_byte::kCar + base);
  std::size_t row = out.car;
  if (byteAt(pool, kPlayerBytes + player_byte::kVariant + base) == kVariantNextRow) ++row;
  if (row >= cars.size()) return Result::failure("player " + std::to_string(player + 1) + "'s car row " + std::to_string(row) + " is past the car table's " + std::to_string(cars.size()) + " rows");
  out.number = signedByteAt(pool, kPlayerBytes + player_byte::kNumber + base);
  out.carClass = cars[out.car][exe::kCarRowClass];   // the class is the car's own row's (`0x304A50 + 12 * car`)
  out.carVariant = cars[row][exe::kCarRowVariant];
  out.gearbox = signedByteAt(pool, kPlayerBytes + player_byte::kGearbox + base);
  out.paint = signedByteAt(pool, kPlayerBytes + player_byte::kPaint + base);
  out.emblem = signedByteAt(pool, kPlayerBytes + player_byte::kEmblem + base);
  if (out.car < kFirstFixedPaintCar) {
    out.ownColours = -1;
    const std::uint32_t group = byteAt(pool, kPlayerBytes + player_byte::kColourGroup + base);
    for (std::uint32_t line = 0; line < 4; ++line)
      for (std::uint32_t k = 0; k < 3; ++k) out.colours[line][k] = wordAt(pool, playerColourAt(player, group, line, k));
  }
  return Result::success(out);
}

}  // namespace

core::Outcome<RaceChoice> raceChoiceOf(const Pool& pool, const exe::CarRows& cars) {
  using Result = core::Outcome<RaceChoice>;
  RaceChoice out;
  out.carRace = classRules(pool);
  const int course = signedByteAt(pool, out.carRace ? kClassCourse : kPlainCourse);
  out.opponents = out.carRace ? static_cast<std::uint32_t>(signedByteAt(pool, kClassOpponent) + 1) : 0;
  out.reverse = static_cast<std::uint32_t>(course / 7);
  out.course = static_cast<std::uint32_t>(course % 7);
  out.timeOfDay = static_cast<std::uint32_t>(signedByteAt(pool, out.carRace ? kClassTime : kPlainTime));
  out.rubberBand = static_cast<std::uint32_t>(signedByteAt(pool, out.carRace ? kClassChoice : kPlainChoice));
  out.laps = out.carRace ? (out.course == kLastCourseOfTheClass ? kLongLaps : kClassLaps) : static_cast<std::uint32_t>(signedByteAt(pool, kPlainLaps));
  for (std::uint32_t p = 0; p < out.players.size(); ++p) {
    auto player = playerOf(pool, p, cars);
    if (!player.ok()) return Result::failure(player.error);
    out.players[p] = player.value;
  }
  return Result::success(out);
}

}  // namespace kamata::ui::menu::kit::ext::vs
