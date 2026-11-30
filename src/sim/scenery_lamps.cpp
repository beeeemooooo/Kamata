#include "sim/scenery_lamps.h"

#include <initializer_list>

namespace kamata::sim {
namespace {

constexpr std::int32_t kEveryCourse = 0xFFF, kNightOnly = 0xF00, kEveningAndNight = 0xFF0;
constexpr std::uint8_t kFull = 0xFF;

using Word = SceneryLampWord;

SceneryLamp lamp(std::array<float, 3> place, std::array<std::uint8_t, 3> colour, std::int32_t levelA, std::int32_t levelB, std::int32_t courses, float sizeMin, float sizeMul) {
  SceneryLamp l;
  l.place = place;
  l.colour = colour;
  l.levelA = levelA;
  l.levelB = levelB;
  l.courses = courses;
  l.sizeMin = sizeMin;
  l.sizeMul = sizeMul;
  return l;
}

SceneryLamp blinking(SceneryLamp l, std::int32_t period, std::int32_t threshold, std::int32_t start) {
  l.blinkPeriod = period;
  l.blinkThreshold = threshold;
  l.blinkStart = start;
  return l;
}

SceneryLamp facingLamp(SceneryLamp l) {
  l.facing = true;
  return l;
}

SceneryLampSet setOf(std::initializer_list<SceneryLamp> lamps) {
  SceneryLampSet set;
  for (const SceneryLamp& l : lamps) set.lamps[set.count++] = l;
  return set;
}

// `0x239B20` case 0: the helicopter's two side lamps, its blinking tail lamp, its searchlight (a facing lamp, then the small glow at the same place).
SceneryLampSet helicopter(const SceneryLampWords& w) {
  const auto at = [&w](Word word) { return w[static_cast<std::size_t>(word)]; };
  const float size = at(Word::HelicopterSize);
  return setOf({
      lamp({at(Word::HelicopterSideX), at(Word::HelicopterSideY), at(Word::HelicopterSideZ)}, {144, 144, kFull}, 128, 0, kNightOnly, size, size),
      lamp({at(Word::HelicopterSideXOther), at(Word::HelicopterSideY), at(Word::HelicopterSideZ)}, {kFull, 64, 64}, 128, 0, kNightOnly, size, size),
      blinking(lamp({0.0f, -4.0f, -120.0f}, {kFull, kFull, kFull}, 128, 0, kEveryCourse, size, size), 60, 10, 0),
      facingLamp(lamp({0.0f, at(Word::HelicopterNoseY), at(Word::HelicopterNoseZ)}, {kFull, kFull, kFull}, 112, 48, kNightOnly, 1.5f, 1.5f)),
      lamp({0.0f, at(Word::HelicopterNoseY), at(Word::HelicopterNoseZ)}, {kFull, kFull, kFull}, 64, 16, kNightOnly, at(Word::HelicopterSmallSize), at(Word::HelicopterSmallSize)),
  });
}

// Cases 1 and 0x13: an aeroplane's two wing lamps.
SceneryLampSet aeroplane(const SceneryLampWords& w) {
  const float x = w[static_cast<std::size_t>(Word::PlaneX)], y = w[static_cast<std::size_t>(Word::PlaneY)];
  return setOf({
      lamp({x, y, 16.0f}, {kFull, kFull, kFull}, 80, 48, kNightOnly, 1.0f, 1.0f),
      lamp({x, y, -16.0f}, {kFull, kFull, kFull}, 80, 48, kNightOnly, 1.0f, 1.0f),
  });
}

// Cases 3 and 4: two coloured lamps at the sides, a blinking lamp behind, and the two coloured lamps again.
SceneryLampSet wide(const SceneryLampWords& w) {
  const auto at = [&w](Word word) { return w[static_cast<std::size_t>(word)]; };
  const float size = at(Word::WideSize), y = at(Word::WideY), z = at(Word::WideZ);
  const SceneryLamp left = lamp({at(Word::WideXLeft), y, z}, {kFull, 64, 64}, 128, 0, kNightOnly, size, size);
  const SceneryLamp right = lamp({at(Word::WideXRight), y, z}, {144, 144, kFull}, 128, 0, kNightOnly, size, size);
  return setOf({left, right, blinking(lamp({0.0f, at(Word::WideTailY), at(Word::WideTailZ)}, {kFull, kFull, kFull}, 128, 0, kEveryCourse, size, size), 60, 10, 0), left, right});
}

// Cases 8 and 0x12: a flashing pair, the second half a cycle behind the first.
SceneryLampSet flashers(const SceneryLampWords& w) {
  const auto at = [&w](Word word) { return w[static_cast<std::size_t>(word)]; };
  const float y = at(Word::FlasherY), z = at(Word::FlasherZ), least = at(Word::FlasherSizeMin);
  return setOf({
      blinking(lamp({at(Word::FlasherXLeft), y, z}, {kFull, 144, 0}, 96, 48, kEveningAndNight, least, 1.0f), 20, 3, 0),
      blinking(lamp({at(Word::FlasherXRight), y, z}, {kFull, 144, 0}, 96, 48, kEveningAndNight, least, 1.0f), 20, 3, 10),
  });
}

}  // namespace

SceneryLampTable makeSceneryLampTable(const SceneryLampWords& words) {
  SceneryLampTable table;
  table[0] = helicopter(words);
  table[1] = table[0x13] = aeroplane(words);
  table[3] = table[4] = wide(words);
  table[8] = table[0x12] = flashers(words);
  return table;
}

}  // namespace kamata::sim
