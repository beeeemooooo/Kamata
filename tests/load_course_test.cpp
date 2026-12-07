// The course loader over a pack and an executable made here (src/load/course_load.h): the direction choice, the ring, group 2's shift and its refusals. No disc.
#include <array>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <string>
#include <vector>

#include "assets/course_pack.h"
#include "check.h"
#include "core/float_bits.h"
#include "load/course_load.h"
#include "load/race_rules_load.h"
#include "assets/executable_image.h"
#include "load_test_support.h"

int g_failures = 0;

namespace {

namespace assets = kamata::assets;
namespace load = kamata::load;
using kamata::core::floatToBits;

// An executable of one loadable segment from `address` that holds `bytes`.
assets::ExecutableImage executableWith(std::uint32_t address, const std::vector<std::uint8_t>& bytes) {
  auto image = assets::ExecutableImage::parse(kamata::load_test::makeElf({{address, bytes}}));
  CHECK(image.ok());
  return std::move(image.value);
}

void put(std::vector<std::uint8_t>& out, std::size_t at, std::uint32_t value) {
  for (std::size_t i = 0; i < 4; ++i) out[at + i] = static_cast<std::uint8_t>(value >> (8 * i));
}

// The fewest nodes the loader accepts (sim::kLookAheadMinNodes).
constexpr std::size_t kNodes = 41;

constexpr std::uint32_t kShiftAddress = 0x332B14;

// The two shift floats at their addresses (0x332B14 and 0x332B18).
assets::ExecutableImage executableWithShifts(float first, float second) {
  std::vector<std::uint8_t> bytes(8, 0);
  put(bytes, 0, floatToBits(first));
  put(bytes, 4, floatToBits(second));
  return executableWith(kShiftAddress, bytes);
}

// A pack of `count` nodes whose every field says which node and which direction it is.
assets::CoursePack makePack(std::uint32_t group, std::size_t count) {
  assets::CoursePack pack;
  pack.flagsCourseWord = group;
  for (std::size_t i = 0; i < count; ++i) {
    assets::CourseNode node;
    node.point = {static_cast<float>(i), 10.0f + static_cast<float>(i), 20.0f + static_cast<float>(i), 0.0f};
    for (std::size_t k = 0; k < node.lanePoints.size(); ++k) {
      node.lanePoints[k].offset = {static_cast<std::int16_t>(k), static_cast<std::int16_t>(-static_cast<int>(k)), 7};
      node.lanePoints[k].flags = k == 0 ? 0xFFFEu : static_cast<std::uint16_t>(k);
    }
    pack.nodes.push_back(node);
    assets::CourseSegment segment;
    segment.lengthWord = static_cast<std::int32_t>(100 + i);
    segment.roadAngle = 0.5f;
    segment.leftWidth = 1.0f, segment.rightWidth = 2.0f, segment.leftRoom = 3.0f, segment.rightRoom = 4.0f;
    segment.angle = 0.25f, segment.length = 5.0f, segment.taper = 6.0f;
    pack.segments.push_back(segment);
    for (std::size_t d = 0; d < assets::kCourseDirections; ++d) {
      assets::CourseLane lane;
      lane.shift = {static_cast<std::int16_t>(d), static_cast<std::int16_t>(i), -1};
      lane.angle = static_cast<float>(d) + 0.5f, lane.base = 1.5f, lane.factor = 2.5f, lane.center = 3.5f, lane.left = 4.5f, lane.right = 5.5f;
      pack.lanes[d].push_back(lane);
    }
    pack.flags.push_back(0x1000u + static_cast<std::uint32_t>(i));
  }
  for (std::size_t d = 0; d < assets::kCourseDirections; ++d) {
    assets::CourseStartGrid& grid = pack.startGrids[d];
    grid.words = {static_cast<std::int32_t>(10 + d), 1, 2, static_cast<std::int32_t>(20 + d)};
    for (std::size_t s = 0; s < grid.gaps.size(); ++s) grid.gaps[s] = static_cast<std::int16_t>(s + d);
    for (std::size_t s = 0; s < grid.slots.size(); ++s) grid.slots[s] = {static_cast<float>(s), 99.0f, static_cast<float>(d), static_cast<float>(s) / 2};
  }
  return pack;
}

void testFieldsAndDirection() {
  const assets::CoursePack pack = makePack(0, kNodes);
  const assets::ExecutableImage image = executableWithShifts(0.05f, 0.06f);
  for (bool other : {false, true}) {
    const auto loaded = load::loadCourse(pack, {0, other}, image);
    CHECK(loaded.ok());
    if (!loaded.ok()) continue;
    const kamata::sim::Course& c = loaded.value.course;
    CHECK(c.nodes.size() == kNodes && c.segments.size() == kNodes && c.lanes.size() == kNodes && c.flags.size() == kNodes);
    CHECK(c.ring == 100 * 41 + 41 * 40 / 2);
    CHECK(c.nodes[2].point.x == 2.0f && c.nodes[2].point.y == 12.0f && c.nodes[2].point.z == 22.0f);  // no shift outside group 2
    CHECK(c.nodes[1].lanePoints[0].flags == -2 && c.nodes[1].lanePoints[3].flags == 3);             // the halfword is signed
    CHECK(c.nodes[1].lanePoints[2].offset[0] == 2 && c.nodes[1].lanePoints[2].offset[1] == -2 && c.nodes[1].lanePoints[2].offset[2] == 7);
    CHECK(c.segments[1].lengthWord == 101 && c.segments[1].roadAngle == 0.5f && c.segments[1].leftWidth == 1.0f && c.segments[1].rightRoom == 4.0f);
    CHECK(c.segments[1].angle == 0.25f && c.segments[1].length == 5.0f && c.segments[1].taper == 6.0f);
    CHECK(c.flags[2] == 0x1002u);
    // The direction picks the lane table and the start line, and nothing else.
    const std::int32_t d = other ? 1 : 0;
    CHECK(c.lanes[1].shift[0] == d && c.lanes[1].shift[1] == 1 && c.lanes[1].shift[2] == -1 && c.lanes[1].angle == static_cast<float>(d) + 0.5f);
    CHECK(c.lanes[1].base == 1.5f && c.lanes[1].factor == 2.5f && c.lanes[1].center == 3.5f && c.lanes[1].left == 4.5f && c.lanes[1].right == 5.5f);
    const kamata::sim::StartGrid& g = loaded.value.startGrid;
    CHECK(g.firstWord == 10 + d && g.secondWord == 20 + d);  // words +0 and +0xC; the words between are not the grid's
    CHECK(g.gaps[0] == d && g.gaps[13] == 13 + d);
    CHECK(g.slots[5].x == 5.0f && g.slots[5].z == static_cast<float>(d) && g.slots[5].heading == 2.5f);  // x, z and the heading; the height (99) is not the grid's
  }
}

// What the walks of the stages need (D26), one refusal each; the pack is made right and then one thing is spoiled.
void testWalkabilityRefusals() {
  const assets::ExecutableImage image = executableWithShifts(0.05f, 0.06f);
  const auto refusal = [&](auto spoil, const char* mentions) {
    assets::CoursePack pack = makePack(0, kNodes);
    spoil(pack);
    const auto loaded = load::loadCourse(pack, {0, false}, image);
    CHECK(!loaded.ok() && loaded.error.find(mentions) != std::string::npos);
  };
  CHECK(load::loadCourse(makePack(0, kNodes), {0, false}, image).ok());
  refusal([](assets::CoursePack& p) { p.nodes.pop_back(), p.segments.pop_back(), p.lanes[0].pop_back(), p.flags.pop_back(); }, "fewer than");
  refusal([](assets::CoursePack& p) { p.flags.pop_back(); }, "record for each");
  refusal([](assets::CoursePack& p) { p.segments.pop_back(); }, "record for each");
  refusal([](assets::CoursePack& p) { p.lanes[0].pop_back(); }, "record for each");
  refusal([](assets::CoursePack& p) { p.segments[7].lengthWord = 0; }, "node 7");
  refusal([](assets::CoursePack& p) { p.segments[8].lengthWord = -5; }, "node 8");
  refusal([](assets::CoursePack& p) { p.segments[9].length = 0.0f; }, "node 9");
  refusal([](assets::CoursePack& p) { p.segments[10].length = std::numeric_limits<float>::quiet_NaN(); }, "node 10");
  refusal([](assets::CoursePack& p) { p.lanes[0][11].base = 0.0f; }, "node 11");
  refusal([](assets::CoursePack& p) { p.lanes[0][12].base = std::numeric_limits<float>::infinity(); }, "node 12");
  refusal([](assets::CoursePack& p) { p.lanes[0][13].base = std::numeric_limits<float>::quiet_NaN(); }, "node 13");
  refusal([](assets::CoursePack& p) { p.startGrids[0].words[0] = 41; }, "start line");
  refusal([](assets::CoursePack& p) { p.startGrids[0].words[0] = -1; }, "start line");
  refusal([](assets::CoursePack& p) { p.segments[0].lengthWord = 0x7FFFFFFF; }, "ring");  // the ring of the others does not fit beside it
  // The other direction's table is the one that is looked at: a spoiled first table does not matter when the course runs the other way.
  assets::CoursePack halfBad = makePack(0, kNodes);
  halfBad.lanes[0][3].base = -1.0f;
  CHECK(!load::loadCourse(halfBad, {0, false}, image).ok() && load::loadCourse(halfBad, {0, true}, image).ok());
  assets::CoursePack shortSecond = makePack(0, kNodes);
  shortSecond.lanes[1].pop_back();
  CHECK(load::loadCourse(shortSecond, {0, false}, image).ok() && !load::loadCourse(shortSecond, {0, true}, image).ok());
}

void testGroupTwoShift() {
  const assets::CoursePack pack = makePack(2, 152);
  const float first = 0.05f, second = 0.06f;
  const auto loaded = load::loadCourse(pack, {2, false}, executableWithShifts(first, second));
  CHECK(loaded.ok());
  if (!loaded.ok()) return;
  const kamata::sim::Course& c = loaded.value.course;
  // Plain float subtraction, in the game's order: the height of the node minus the float.
  CHECK(floatToBits(c.nodes[149].point.y) == floatToBits(159.0f - first));
  CHECK(floatToBits(c.nodes[150].point.y) == floatToBits(160.0f - second));
  CHECK(floatToBits(c.nodes[151].point.y) == floatToBits(161.0f - first));
  // The neighbours and the other coordinates are as the disc has them.
  CHECK(c.nodes[148].point.y == 158.0f && c.nodes[151].point.x == 151.0f && c.nodes[150].point.x == 150.0f && c.nodes[150].point.z == 170.0f);
  // The same pack under another group is not shifted.
  const auto other = load::loadCourse(makePack(3, 152), {3, false}, executableWithShifts(first, second));
  CHECK(other.ok() && other.value.course.nodes[149].point.y == 159.0f);
}

void testRefusals() {
  const assets::ExecutableImage image = executableWithShifts(0.05f, 0.06f);
  const auto badGroup = load::loadCourse(makePack(0, kNodes), {7, false}, image);
  CHECK(!badGroup.ok() && badGroup.error.find("group 7") != std::string::npos);
  const auto foreign = load::loadCourse(makePack(1, kNodes), {0, false}, image);
  CHECK(!foreign.ok() && foreign.error.find("group 1") != std::string::npos);
  const auto few = load::loadCourse(makePack(2, 151), {2, false}, image);  // node 151 does not exist
  CHECK(!few.ok() && few.error.find("151") != std::string::npos);
  // The executable's bytes end before the second float: the failure names the address, and no other group needs the floats.
  const assets::ExecutableImage cut = executableWith(kShiftAddress, std::vector<std::uint8_t>(6, 0));
  const auto noFloat = load::loadCourse(makePack(2, 152), {2, false}, cut);
  CHECK(!noFloat.ok() && noFloat.error.find("0x") != std::string::npos);
  CHECK(load::loadCourse(makePack(4, 152), {4, false}, cut).ok());
}

// The class rows (`0x215E58`). A pack whose section 4 words say which direction, row and word they are (1000 d + 100 r + i) and whose section 5 words are 0xA0000000 + index.
assets::CoursePack makeRowsPack() {
  assets::CoursePack pack;
  for (std::size_t d = 0; d < assets::kCourseDirections; ++d)
    for (std::size_t r = 0; r < assets::kCourseClassRows; ++r)
      for (std::size_t i = 0; i < 4; ++i) pack.classRows[d][r][i] = static_cast<std::uint32_t>(1000 * d + 100 * r + i);
  pack.drawPacket.assign(2624, 0);
  for (std::size_t w = 0; w < pack.drawPacket.size() / 4; ++w) put(pack.drawPacket, 4 * w, 0xA0000000u + static_cast<std::uint32_t>(w));
  return pack;
}

// What the original's unbounded read gives for a row number of direction `d`: the flat row `27 d + row` of the 54 rows of section 4, then section 5's words.
std::array<std::uint32_t, 4> expectedRow(std::size_t d, std::int32_t row) {
  const std::size_t flat = d * 27 + static_cast<std::size_t>(row);
  std::array<std::uint32_t, 4> out{};
  for (std::size_t i = 0; i < 4; ++i) {
    if (flat < 54) out[i] = static_cast<std::uint32_t>(1000 * (flat / 27) + 100 * (flat % 27) + i);
    else out[i] = 0xA0000000u + static_cast<std::uint32_t>(4 * (flat - 54) + i);
  }
  return out;
}

// Every class of the game (0 to 14) with every choice (0 to 2), in both directions: the row `0x215E58` names (the table written out, not the formula) and what is read there.
void testEveryClassAndChoiceNamesTheGamesRow() {
  // Classes 0 to 5 take class * 3 + choice; classes 6 to 14 take class + 18 whatever the choice. 9 to 14 name 27 to 32, past the half's 27 rows.
  const std::int32_t rowsOf[15][3] = {{0, 1, 2},    {3, 4, 5},    {6, 7, 8},    {9, 10, 11},  {12, 13, 14}, {15, 16, 17}, {24, 24, 24}, {25, 25, 25},
                                      {26, 26, 26}, {27, 27, 27}, {28, 28, 28}, {29, 29, 29}, {30, 30, 30}, {31, 31, 31}, {32, 32, 32}};
  const assets::CoursePack pack = makeRowsPack();
  const assets::ExecutableImage image = executableWith(0x3054B8, std::vector<std::uint8_t>(4 * assets::kRankTableEntries, 0));
  for (std::int32_t carClass = 0; carClass < 15; ++carClass) {
    for (std::int32_t variant = 0; variant < 3; ++variant) {
      const std::int32_t row = rowsOf[carClass][variant];
      CHECK(load::classRowNumber(carClass, variant) == row);
      for (std::size_t d = 0; d < assets::kCourseDirections; ++d) {
        const auto read = pack.classRowAt(d, row);
        CHECK(read.ok() && read.value == expectedRow(d, row));
        load::RaceSelection selection;
        selection.reverse = d == 1;
        selection.players[0].carClass = carClass;
        selection.players[0].variant = variant;
        const auto rules = load::loadRulesData(pack, selection, image);
        CHECK(rules.ok());
        if (!rules.ok()) {
          std::printf("  class %d choice %d direction %zu: %s\n", carClass, variant, d, rules.error.c_str());
          continue;
        }
        const auto want = expectedRow(d, row);
        for (std::size_t i = 0; i < 4; ++i) CHECK(rules.value.zoneLimits[i] == static_cast<std::int32_t>(want[i]));
      }
    }
  }
  // The Angelus' case (issue 17): class 9 reversed reads the first row of section 5, class 9 forwards the other direction's first row.
  CHECK(pack.classRowAt(1, 27).value[0] == 0xA0000000u && pack.classRowAt(0, 27).value[0] == 1000u);
}

void testClassRowRefusals() {
  const assets::CoursePack pack = makeRowsPack();
  CHECK(!pack.classRowAt(0, -1).ok());
  CHECK(!pack.classRowAt(2, 0).ok());
  CHECK(pack.classRowAt(1, 27 + 163).ok());   // the last row of section 5
  CHECK(!pack.classRowAt(1, 27 + 164).ok());  // the first past it
}

}  // namespace

int main() {
  testEveryClassAndChoiceNamesTheGamesRow();
  testClassRowRefusals();
  testFieldsAndDirection();
  testWalkabilityRefusals();
  testGroupTwoShift();
  testRefusals();
  if (g_failures == 0) std::printf("load course tests passed\n");
  return g_failures == 0 ? 0 : 1;
}
