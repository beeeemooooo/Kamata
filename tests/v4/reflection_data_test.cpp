// The cars' reflection facts: `load::loadReflectionData` over an executable made here (the tables of modes of 0x226298 and their refusals) and `sim::carReflection` (the row search, the fade,
// the course's heading at the car, the map's two offsets and the choice of texture function) over a table and a course made here. No disc; the disc's own tables are checked by the
// measurement against the oracle's frames (docs/status/k3b-cars.md 9).
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

#include "assets/executable_image.h"
#include "assets/release.h"
#include "check.h"
#include "core/angle.h"
#include "load/reflection_data_load.h"
#include "load_test_support.h"
#include "sim/draw_select_reflection.h"

int g_failures = 0;

namespace {

namespace load = kamata::load;
namespace assets = kamata::assets;
namespace sim = kamata::sim;

constexpr std::uint32_t kPointers = 0x1000, kFirst = 0x1100, kSecond = kFirst + 0x24;   // the second table follows the first in memory, as the game's do

assets::ReflectionRelease release() { return {.modeTables = kPointers, .modeGroups = 2, .modeTableEnd = 4000.0f}; }

void put32(std::vector<std::uint8_t>& out, std::size_t at, std::uint32_t value) { kamata::load_test::put(out, at, value, 4); }
void putRow(std::vector<std::uint8_t>& out, std::size_t at, float start, float end, std::uint32_t mode) {
  put32(out, at, std::bit_cast<std::uint32_t>(start)), put32(out, at + 4, std::bit_cast<std::uint32_t>(end)), put32(out, at + 8, mode);
}

struct Tables {
  std::vector<std::uint8_t> pointers = std::vector<std::uint8_t>(8, 0);
  std::vector<std::uint8_t> rows = std::vector<std::uint8_t>(0x30, 0);   // the first table's three rows, then the second's one
};

// Two tables: the first of three rows (-100 to 241 mode 2, 241 to 330 mode 1, 330 to 4000 mode 2), the second of one (-100 to 4000 mode 0).
Tables made() {
  Tables t;
  put32(t.pointers, 0, kFirst), put32(t.pointers, 4, kSecond);
  putRow(t.rows, 0, -100.0f, 241.0f, 2), putRow(t.rows, 12, 241.0f, 330.0f, 1), putRow(t.rows, 24, 330.0f, 4000.0f, 2);
  putRow(t.rows, 36, -100.0f, 4000.0f, 0);
  return t;
}

assets::ExecutableImage image(const Tables& t) {
  auto parsed = assets::ExecutableImage::parse(kamata::load_test::makeElf({{kPointers, t.pointers}, {kFirst, t.rows}}));
  CHECK(parsed.ok());
  return std::move(parsed.value);
}

void testLoad() {
  const auto data = load::loadReflectionData(image(made()), release());
  CHECK(data.ok());
  CHECK(data.value.rows.size() == 4 && data.value.first[0] == 0 && data.value.first[1] == 3);
  CHECK(data.value.rows[1].start == 241.0f && data.value.rows[1].end == 330.0f && data.value.rows[1].mode == 1);
  Tables noEnd = made();
  putRow(noEnd.rows, 36, -100.0f, 3999.0f, 0);   // the last table never reaches the end value
  CHECK(!load::loadReflectionData(image(noEnd), release()).ok());
  Tables backwards = made();
  putRow(backwards.rows, 12, 330.0f, 241.0f, 1);
  CHECK(!load::loadReflectionData(image(backwards), release()).ok());
  Tables modeThree = made();
  putRow(modeThree.rows, 12, 241.0f, 330.0f, 3);   // the third strip picture's mode (D1104): the table's last entry, loaded
  CHECK(load::loadReflectionData(image(modeThree), release()).ok());
  Tables pastTable = made();
  putRow(pastTable.rows, 12, 241.0f, 330.0f, 4);   // past the word table 0x226460 indexes: refused, naming the row
  const auto past = load::loadReflectionData(image(pastTable), release());
  CHECK(!past.ok() && past.error.find("row 1") != std::string::npos && past.error.find("mode 4") != std::string::npos);
  assets::ReflectionRelease tooMany = release();
  tooMany.modeGroups = 9;
  CHECK(!load::loadReflectionData(image(made()), tooMany).ok());
}

sim::Course makeCourse() {
  sim::Course course;
  course.nodes.resize(2);
  course.segments.resize(2);
  course.segments[0].angle = 0.0f;   // 0x20C790 reads the record's `angle` (+0x18); the road angle (+4) is another word and must not be read (D1131)
  course.segments[1].angle = 1.0f;
  course.segments[0].roadAngle = 2.0f;
  course.segments[1].roadAngle = -2.0f;
  return course;
}

void testFacts() {
  const sim::ReflectionData data = load::loadReflectionData(image(made()), release()).value;
  const sim::Course course = makeCourse();
  const sim::CourseView view(course);
  const auto withData = [&](const sim::ReflectionData& table, const sim::CourseView& onCourse, std::uint32_t group, std::uint32_t node, float fraction, float across, std::int32_t key, bool reverse, std::int32_t state) {
    auto race = std::make_unique<sim::Race>();
    auto car = std::make_unique<sim::Car>();
    race->surfaceWord = group, race->reverse = reverse ? 1u : 0u, race->courseSub = state;
    car->node = node, car->carFraction = fraction, car->acrossOverWidth = across, car->trackKey = static_cast<std::uint32_t>(key);
    return sim::carReflection(table, *race, onCourse, *car);
  };
  const auto with = [&](const sim::CourseView& onCourse, std::uint32_t group, std::uint32_t node, float fraction, float across, std::int32_t key, bool reverse, std::int32_t state) {
    return withData(data, onCourse, group, node, fraction, across, key, reverse, state);
  };
  const auto at = [&](std::uint32_t group, std::uint32_t node, float fraction, float across, std::int32_t key, bool reverse, std::int32_t state) { return with(view, group, node, fraction, across, key, reverse, state); };
  // The row search and the fade: 128 inside a row, the ramp over the three nodes at each end (truncated), the mode of the row, the decal for mode 1 or the game state 2.
  CHECK(at(0, 0, 0.5f, 0, 0, false, 0).mode == 2 && at(0, 0, 0.5f, 0, 0, false, 0).fade == 128);
  CHECK(at(1, 0, 0.5f, 0, 0, false, 0).mode == 0);
  CHECK(!at(0, 0, 0.5f, 0, 0, false, 0).decal && at(0, 0, 0.5f, 0, 0, false, 2).decal);
  sim::Course farCourse = makeCourse();
  farCourse.nodes.resize(400);
  farCourse.segments.resize(400);
  const sim::CourseView far(farCourse);
  CHECK(with(far, 0, 300, 0.0f, 0, 0, false, 0).mode == 1 && with(far, 0, 300, 0.0f, 0, 0, false, 0).decal);
  CHECK(with(far, 0, 240, 0.5f, 0, 0, false, 0).mode == 2);                 // 240.5: the first row still holds it
  CHECK(with(far, 0, 240, 0.5f, 0, 0, false, 0).fade == 21);                // 0.5 nodes from the end: 0.5 * 128 / 3 = 21.3
  CHECK(with(far, 0, 241, 0.5f, 0, 0, false, 0).fade == 21);                // and 0.5 into the next row
  CHECK(with(far, 0, 242, 0.0f, 0, 0, false, 0).fade == 42);                // 1 into it: 42.7
  // The course's heading at the car: from the node's angle toward the next one's by the fraction.
  CHECK(std::fabs(at(0, 0, 0.5f, 0, 0, false, 0).angle - 0.5f) < 1e-6f);
  CHECK(std::fabs(at(0, 1, 0.25f, 0, 0, false, 0).angle - (1.0f + kamata::core::angleDifference(0.0f, 1.0f) * 0.25f)) < 1e-6f);   // the last node's next is the first
  // The strips' V offset: the place across the road in 1/512 plus 0x800.
  CHECK(at(0, 0, 0.0f, 0.5f, 0, false, 0).heading == 256 + 0x800 && at(0, 0, 0.0f, -0.5f, 0, false, 0).heading == -256 + 0x800);
  // The strips' U offset: a quarter of the key, negated going reverse, folded into one turn (a key of 0 is a whole turn).
  CHECK(at(0, 0, 0.0f, 0, 0, false, 0).uOffset == 0x2000);
  CHECK(at(0, 0, 0.0f, 0, 400, false, 0).uOffset == 0x2000 - 100);
  CHECK(at(0, 0, 0.0f, 0, 400, true, 0).uOffset == 100);
  CHECK(at(0, 0, 0.0f, 0, 4 * 0x2000 + 400, false, 0).uOffset == 0x2000 - 100);
  CHECK(at(0, 0, 0.0f, 0, -401, false, 0).uOffset == 100);
  // A position between two rows of a table is found in the rows that follow it, the next table's (the original reads on in memory): a gap 330 to 331 here, then the second table's row.
  Tables gap = made();
  putRow(gap.rows, 24, 331.0f, 4000.0f, 2);
  const sim::ReflectionData gapped = load::loadReflectionData(image(gap), release()).value;
  CHECK(withData(gapped, far, 0, 330, 0.5f, 0, 0, false, 0).mode == 0);   // 330.5 is in no row of table 0: the walk ends in the second table's row (mode 0)
  // Refusals: a surface word with no table, a position past the table, a node outside the course.
  bool refused = false;
  try { at(8, 0, 0.0f, 0, 0, false, 0); } catch (const sim::SimFault&) { refused = true; }
  CHECK(refused);
  refused = false;
  try { with(far, 0, 399, 0.0f, 0, 0, false, 0); with(far, 0, 399, 0.0f, 0, 0, false, 0); } catch (const sim::SimFault&) { refused = true; }
  CHECK(!refused);   // 399 is inside the last row (330 to 4000)
  refused = false;
  try { at(0, 2, 0.0f, 0, 0, false, 0); } catch (const sim::SimFault&) { refused = true; }
  CHECK(refused);
}

}  // namespace

// D2004: a race whose group's table has a mode 3 row needs a reflection file with mode 3's picture; a group with none does not (the odd files, which have no such picture, belong to those).
void testModeThreePicture() {
  sim::ReflectionData modes;   // three tables: group 0 holds a mode 3 row, group 1 none, group 2 a mode 3 row in its last row; group 3 shares group 1's table (an alias)
  modes.rows = {{-100.0f, 10.0f, 2}, {10.0f, 20.0f, 3}, {20.0f, 4000.0f, 1}, {-100.0f, 30.0f, 1}, {30.0f, 4000.0f, 2}, {-100.0f, 5.0f, 0}, {5.0f, 4000.0f, 3}};
  modes.first = {0, 3, 5, 3};
  CHECK(load::checkModeThreePicture(modes, 0, true).ok() && load::checkModeThreePicture(modes, 1, true).ok());   // a file with the picture serves every group
  CHECK(!load::checkModeThreePicture(modes, 0, false).ok());
  CHECK(load::checkModeThreePicture(modes, 1, false).ok() && load::checkModeThreePicture(modes, 3, false).ok());   // no mode 3 row: the file without the picture is the game's
  const kamata::core::Status last = load::checkModeThreePicture(modes, 2, false);   // the last table runs to the end of the rows
  CHECK(!last.ok() && last.error.find("group 2") != std::string::npos && last.error.find("mode 3") != std::string::npos);
  CHECK(!load::checkModeThreePicture(modes, 4, false).ok());   // a group the data has no table for
}

int main() {
  testLoad();
  testFacts();
  testModeThreePicture();
  if (g_failures == 0) std::printf("reflection data tests passed\n");
  return g_failures == 0 ? 0 : 1;
}
