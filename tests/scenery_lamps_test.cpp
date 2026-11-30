// The scenery objects' lamps and the night beacon (src/sim/scenery_lamps.h, docs/behaviour/scenery-objects.md 4) over made-up words: the table of each type as the start function writes it, the nibble of the course,
// the blink (period, threshold, start, the pause), and the beacon's turn, wrap and pause. No byte of the game is in it.
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <vector>

#include "check.h"
#include "sim/scenery.h"

using namespace kamata;
using namespace kamata::sim;

int g_failures = 0;

namespace {

constexpr float kPi = 3.1415927f, kTwoPi = 6.2831855f;

bool near(float a, float b, float tolerance = 1e-3f) { return std::fabs(a - b) <= tolerance; }

// Words that tell each other apart: word `i` is 100 + i.
SceneryLampWords madeUpWords() {
  SceneryLampWords words;
  for (std::size_t i = 0; i < words.size(); ++i) words[i] = 100.0f + static_cast<float>(i);
  return words;
}
float word(SceneryLampWord w) { return 100.0f + static_cast<float>(w); }
std::array<float, 3> place(float x, float y, float z) { return {x, y, z}; }
std::array<std::uint8_t, 3> rgb(std::uint8_t r, std::uint8_t g, std::uint8_t b) { return {r, g, b}; }

// One event of a type that lives while the node is 0 to 10, and the skeletons the traffic type (skeleton 3, one bone) and the helicopter (skeleton 0, three bones) need.
SceneryData dataWith(std::int32_t type) {
  SceneryData d;
  d.constants = {kPi, kTwoPi, 0.62831855f, 0.015707964f, 0.10471976f};
  d.lamps = makeSceneryLampTable(madeUpWords());
  d.skeletons[0].bones = {{-1, true, {0, 0, 0, 1}}, {0, false, {0, 0, 0, 1}}, {0, false, {0, 0, 0, 1}}};
  d.skeletons[3].bones = {{-1, true, {0, 0, 0, 1}}};
  SceneryAnimation a;
  a.rotation = {1, 2, {0, 0, 0, 0, 0, 0}};
  a.translation = {1, 2, {0.0f, 0.0f, 0.0f}, 1.0f, {0, 0, 0, 0, 0, 0}};
  d.animations.push_back(a);
  SceneryEvent e;
  e.courses = 0x0FFF;
  e.nodes = {0, 10, 0, 10, 0, 10, -1, -1};
  e.type = type;
  e.ranged = true;
  e.lightNodes = {1, 1, 1};
  d.events.push_back(e);
  return d;
}

SceneryInput at(std::int32_t sub, bool paused = false) {
  SceneryInput in;
  in.node = 5;
  in.lap = 1;
  in.lapThreshold = 3;
  in.courseSub = sub;
  in.paused = paused;
  return in;
}

std::size_t shown(const SceneryPool& pool) { return static_cast<std::size_t>(std::popcount(pool.objects[0].shownMask)); }
bool shows(const SceneryPool& pool, std::size_t lamp) { return ((pool.objects[0].shownMask >> lamp) & 1u) != 0; }

void theTableOfEachType() {
  const SceneryLampTable table = makeSceneryLampTable(madeUpWords());
  for (std::size_t type = 0; type < kSceneryTypeCount; ++type) {
    const bool has = type == 0 || type == 1 || type == 3 || type == 4 || type == 8 || type == 0x12 || type == 0x13;
    const std::size_t count = type == 0 || type == 3 || type == 4 ? 5 : has ? 2 : 0;
    CHECK(table[type].count == count);
  }
  const SceneryLampSet& heli = table[0];
  CHECK(heli.lamps[0].place == place(word(SceneryLampWord::HelicopterSideX), word(SceneryLampWord::HelicopterSideY), word(SceneryLampWord::HelicopterSideZ)));
  CHECK(heli.lamps[1].place[0] == word(SceneryLampWord::HelicopterSideXOther) && heli.lamps[1].colour == rgb(255, 64, 64) && heli.lamps[0].colour == rgb(144, 144, 255));
  CHECK(heli.lamps[0].courses == 0xF00 && heli.lamps[0].sizeMin == word(SceneryLampWord::HelicopterSize) && heli.lamps[0].sizeMul == heli.lamps[0].sizeMin && heli.lamps[0].levelA == 128 && heli.lamps[0].levelB == 0);
  CHECK(heli.lamps[2].place == place(0.0f, -4.0f, -120.0f) && heli.lamps[2].blinkPeriod == 60 && heli.lamps[2].blinkThreshold == 10 && heli.lamps[2].blinkStart == 0 && heli.lamps[2].courses == 0xFFF);
  CHECK(heli.lamps[3].facing && heli.lamps[3].levelA == 112 && heli.lamps[3].levelB == 48 && heli.lamps[3].sizeMin == 1.5f && heli.lamps[3].sizeMul == 1.5f);
  CHECK(!heli.lamps[4].facing && heli.lamps[4].place == heli.lamps[3].place && heli.lamps[4].levelA == 64 && heli.lamps[4].levelB == 16 && heli.lamps[4].sizeMin == word(SceneryLampWord::HelicopterSmallSize));
  for (const std::size_t type : {1u, 0x13u}) {
    CHECK(table[type].lamps[0].place == place(word(SceneryLampWord::PlaneX), word(SceneryLampWord::PlaneY), 16.0f) && table[type].lamps[1].place[2] == -16.0f);
    CHECK(table[type].lamps[1].levelA == 80 && table[type].lamps[1].levelB == 48 && table[type].lamps[1].sizeMin == 1.0f && table[type].lamps[1].courses == 0xF00);
  }
  CHECK(table[3].lamps[2].place == place(0.0f, word(SceneryLampWord::WideTailY), word(SceneryLampWord::WideTailZ)) && table[3].lamps[2].blinkPeriod == 60);
  CHECK(table[3].lamps[3].place == table[3].lamps[0].place && table[3].lamps[4].colour == table[3].lamps[1].colour && table[3].lamps[0].place[0] == word(SceneryLampWord::WideXLeft));   // the two coloured lamps come twice
  CHECK(table[4].lamps[0].place == table[3].lamps[0].place);
  CHECK(table[8].lamps[0].blinkStart == 0 && table[8].lamps[1].blinkStart == 10 && table[8].lamps[0].blinkPeriod == 20 && table[8].lamps[0].blinkThreshold == 3 && table[8].lamps[0].courses == 0xFF0);
  CHECK(table[8].lamps[0].sizeMin == word(SceneryLampWord::FlasherSizeMin) && table[8].lamps[0].sizeMul == 1.0f && table[8].lamps[1].place[0] == word(SceneryLampWord::FlasherXRight) && table[0x12].lamps[0].colour == rgb(255, 144, 0));
}

void theBeaconIsTheCoursesOnSubTwo() {
  for (std::int32_t group = 0; group < 7; ++group) {
    for (std::int32_t sub = 0; sub < 3; ++sub) CHECK(sceneryBeaconOn(group, sub) == (sub == 2 && (group == 0 || group == 1 || group == 3 || group == 5)));
  }
}

// Each lamp has a nibble for the course: the helicopter's lamps are lit at night (sub 2) and its blinking one on every course.
void theNibbleOfTheCourse() {
  const SceneryData d = dataWith(0);
  for (const std::int32_t sub : {0, 1, 2}) {
    SceneryPool pool;
    stepScenery(pool, d, at(sub));
    CHECK(pool.objects[0].alive && shown(pool) == (sub == 2 ? 5u : 1u));
  }
  SceneryPool pool;
  stepScenery(pool, d, at(2));
  CHECK(pool.objects[0].shownMask == 0x1F && d.lamps[0].lamps[3].facing && d.lamps[0].lamps[2].blinkPeriod == 60);   // the table's own lamps, one bit each, in the table's order
  const SceneryData flashers = dataWith(8);
  SceneryPool evening;
  stepScenery(evening, flashers, at(0));
  CHECK(shown(evening) == 0);   // a course the nibble is zero on: no lamp, and no counter counts
  CHECK(evening.objects[0].blink[0] == 0 && evening.objects[0].blink[1] == 10);
}

// A blinking lamp shows while its counter is at or under the threshold, then the counter counts on and wraps: the helicopter's tail lamp (period 60, threshold 10) shows 11 fields of each 60.
void theBlink() {
  const SceneryData d = dataWith(0);
  SceneryPool pool;
  for (int field = 0; field < 130; ++field) {
    stepScenery(pool, d, at(0));
    CHECK(shown(pool) == (field % 60 <= 10 ? 1u : 0u));
  }
  // The two flashers of a type 8 (period 20, threshold 3) are half a period apart: the second starts at counter 10.
  const SceneryData flashers = dataWith(8);
  SceneryPool strobe;
  for (int field = 0; field < 45; ++field) {
    stepScenery(strobe, flashers, at(1));
    const bool first = field % 20 <= 3, second = (field + 10) % 20 <= 3;
    CHECK(shown(strobe) == (first ? 1u : 0u) + (second ? 1u : 0u));
    CHECK(shows(strobe, 0) == first && shows(strobe, 1) == second);   // the first flasher is the left lamp, the second the right
  }
}

// The pause holds the counters (the lamp keeps showing or not) and the events go on.
void thePauseHoldsTheBlink() {
  const SceneryData d = dataWith(0);
  SceneryPool pool;
  stepScenery(pool, d, at(0));   // the object starts; its counter is 1 afterwards
  CHECK(shown(pool) == 1 && pool.objects[0].blink[2] == 1);
  for (int field = 0; field < 100; ++field) {
    stepScenery(pool, d, at(0, true));
    CHECK(shown(pool) == 1 && pool.objects[0].blink[2] == 1);
  }
  stepScenery(pool, d, at(0));
  CHECK(pool.objects[0].blink[2] == 2);
}

SceneryData withBeacon() {
  SceneryData d = dataWith(5);
  d.beacon = {true, 0.5f, kPi, kTwoPi, 10.0f, 20.0f, 5.0f, 0.8f};
  return d;
}

// The beacon's angle goes on by a step each field and wraps by 2 pi past pi; its bone sits `arm` along the turning bone's z axis, `arm` from the turning point at its height.
void theBeaconTurns() {
  const SceneryData d = withBeacon();
  SceneryPool pool;
  CHECK(!pool.beacon.turned);
  float expected = 0.0f;
  for (int field = 1; field <= 20; ++field) {
    stepScenery(pool, d, at(2));
    expected += 0.5f;
    if (kPi < expected) expected -= kTwoPi;
    CHECK(pool.beacon.turned && near(pool.beacon.angle, expected, 1e-4f));
    const core::Mat4& w = pool.beacon.world;
    CHECK(near(w.row[3].y, kSceneryBeaconY) && near(std::hypot(w.row[3].x - 10.0f, w.row[3].z - 20.0f), 5.0f));   // on a circle about the turning point
    CHECK(near(w.row[2].x * 5.0f, w.row[3].x - 10.0f) && near(w.row[2].z * 5.0f, w.row[3].z - 20.0f) && near(w.row[2].y, 0.0f));   // and the z axis points along the arm
  }
  const core::Mat4 held = pool.beacon.world;
  for (int field = 0; field < 3; ++field) stepScenery(pool, d, at(2, true));
  CHECK(near(pool.beacon.angle, expected, 1e-4f) && pool.beacon.world.row[3].x == held.row[3].x && pool.beacon.world.row[3].z == held.row[3].z);   // the pause holds the turn
}

void theBeaconNeedsItsCourseAndAnUnpausedField() {
  SceneryPool paused;
  stepScenery(paused, withBeacon(), at(2, true));
  CHECK(!paused.beacon.turned);   // not turned yet: the game's matrix is zero and the lamp does not show
  SceneryData without = withBeacon();
  without.beacon.present = false;
  SceneryPool pool;
  stepScenery(pool, without, at(2));
  CHECK(!pool.beacon.turned);
  SceneryData noEvents;
  noEvents.beacon = withBeacon().beacon;
  SceneryPool bare;
  stepScenery(bare, noEvents, at(2));
  CHECK(!bare.beacon.turned);   // a course with no events returns before the lamps and the beacon are reached (`0x239740`)
}

}  // namespace

int main() {
  theTableOfEachType();
  theBeaconIsTheCoursesOnSubTwo();
  theNibbleOfTheCourse();
  theBlink();
  thePauseHoldsTheBlink();
  theBeaconTurns();
  theBeaconNeedsItsCourseAndAnUnpausedField();
  if (g_failures != 0) {
    std::printf("%d check(s) failed\n", g_failures);
    return 1;
  }
  std::printf("ok\n");
  return 0;
}
