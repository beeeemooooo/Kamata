// `load::loadDrawData` (src/load/draw_data_load.h) over a visibility lift and an executable made here: every field of a list maps, the two angle words are read from the
// executable's data section, and the refusals (lists that do not tile whole sections, a word the executable does not hold). No disc; the disc's own lists are checked by
// `select_lockstep` against the oracle.
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

#include "assets/executable_image.h"
#include "check.h"
#include "load/draw_data_load.h"
#include "load_test_support.h"

int g_failures = 0;

namespace {

namespace assets = kamata::assets;
namespace load = kamata::load;

constexpr std::uint32_t kFullTurn = 0x332D48;   // gp - 0x7928; the octant turn follows at 0x332D4C

assets::ExecutableImage executableWithTurns(float fullTurn, float octantTurn, std::uint32_t at = kFullTurn) {
  std::vector<std::uint8_t> bytes(8);
  std::memcpy(bytes.data(), &fullTurn, 4);
  std::memcpy(bytes.data() + 4, &octantTurn, 4);
  std::vector<std::uint8_t> projection(8);
  const float yScale = 0.46f, depthMax = 16777215.0f;
  std::memcpy(projection.data(), &yScale, 4);
  std::memcpy(projection.data() + 4, &depthMax, 4);
  std::vector<std::uint8_t> bias(4);
  const float trailBias = 12000.0f;
  std::memcpy(bias.data(), &trailBias, 4);
  std::vector<std::uint8_t> rows(6 * 0x14);
  for (std::size_t i = 0; i < 30; ++i) {
    const float value = static_cast<float>(i) + 0.5f;   // row r, word w holds 5 r + w + 0.5
    std::memcpy(rows.data() + 4 * i, &value, 4);
  }
  // The cars' lamp glow: class c's point is (c, c + 0.25, c + 0.5, 1) and its push c + 0.75.
  std::vector<std::uint8_t> glowPoints(18 * 16), glowPush(18 * 4);
  for (std::size_t c = 0; c < 18; ++c) {
    const float row[4] = {static_cast<float>(c), static_cast<float>(c) + 0.25f, static_cast<float>(c) + 0.5f, 1.0f};
    std::memcpy(glowPoints.data() + 16 * c, row, 16);
    const float push = static_cast<float>(c) + 0.75f;
    std::memcpy(glowPush.data() + 4 * c, &push, 4);
  }
  auto image = assets::ExecutableImage::parse(kamata::load_test::makeElf({{at, bytes}, {0x332688, projection}, {0x2F5460, rows}, {0x332F50, bias}, {0x2F5640, glowPoints}, {0x2F5760, glowPush}}));
  CHECK(image.ok());
  return std::move(image.value);
}

assets::geometry::CourseVisibility visibilityOf(std::size_t lists) {
  assets::geometry::CourseVisibility visibility;
  for (std::size_t i = 0; i < lists; ++i) {
    assets::geometry::VisibilityList list;
    list.count = 3 + static_cast<std::uint32_t>(i);
    list.countView1 = 1;
    list.countView23 = 2;
    list.nearOther = 3;
    list.nearView1 = 4;
    for (std::uint32_t b = 0; b < list.count; ++b) list.blocks.push_back(static_cast<std::uint16_t>(10 * i + b));
    visibility.lists.push_back(list);
  }
  return visibility;
}

void testMapsEveryField() {
  const auto image = executableWithTurns(6.2831855f, 0.7853982f);
  assets::geometry::CourseVisibility visibility = visibilityOf(16);
  visibility.nodeShift = -311;
  const auto data = load::loadDrawData(visibility, image);
  CHECK(data.ok());
  CHECK(data.value.nodeShift == -311);   // the course file's node shift is copied (D543)
  CHECK(data.value.sections() == 2 && data.value.visibility.size() == 16 && !data.value.empty());
  CHECK(data.value.constants.fullTurn == 6.2831855f && data.value.constants.octantTurn == 0.7853982f);
  CHECK(data.value.cull.trailDepthBias == 12000.0f);
  CHECK(data.value.glow.point[0][2] == 0.5f && data.value.glow.point[17][0] == 17.0f && data.value.glow.point[17][1] == 17.25f && data.value.glow.push[16] == 16.75f);
  CHECK(data.value.cull.projectionDepthMax == 16777215.0f);   // the y scale is the camera constants', put in by DiscGame::viewData
  CHECK(data.value.cull.lodRows[0].level[0] == 0.5f && data.value.cull.lodRows[1].level[2] == 7.5f && data.value.cull.lodRows[2].cullDistance == 14.5f);   // row 2, word 4 (+0x10)
  for (std::size_t r = 0; r < 6; ++r) CHECK(data.value.cull.lodRows[r].level[0] == 5.0f * static_cast<float>(r) + 0.5f && data.value.cull.lodRows[r].cullDistance == 5.0f * static_cast<float>(r) + 4.5f);   // all six rows (the demo's are 4 and 5)
  const kamata::sim::VisibilityList& list = data.value.visibility[5];
  CHECK(list.count == 8 && list.countView1 == 1 && list.countView23 == 2 && list.nearOther == 3 && list.nearView1 == 4);
  CHECK(list.blocks.size() == 8 && list.blocks[0] == 50 && list.blocks[7] == 57);
}

void testRefusals() {
  const auto image = executableWithTurns(6.2831855f, 0.7853982f);
  CHECK(!load::loadDrawData(visibilityOf(0), image).ok());    // no lists
  CHECK(!load::loadDrawData(visibilityOf(12), image).ok());   // not whole sections of eight octants
  const auto elsewhere = executableWithTurns(6.2831855f, 0.7853982f, 0x100000);   // the words are not in the bytes the file holds
  const auto missing = load::loadDrawData(visibilityOf(8), elsewhere);
  CHECK(!missing.ok());
}

// The billboards' words: the turns and the two angles, the course's angle picked by its key's remainder (0x21B708), and the weight's arithmetic in the game's order (0x21B348).
void testBillboardTint() {
  const float words[5] = {6.2831855f, 3.1415927f, 6.2831855f, 4.452f, 5.846f};   // 0x332D54 .. 0x332D64
  std::vector<std::uint8_t> bytes(sizeof words);
  std::memcpy(bytes.data(), words, sizeof words);
  auto elf = assets::ExecutableImage::parse(kamata::load_test::makeElf({{0x332D54, bytes}}));
  CHECK(elf.ok());
  const auto first = load::loadBillboardTint(elf.value, 7);    // 7 % 3 = 1: the first angle
  const auto second = load::loadBillboardTint(elf.value, 6);   // divisible by 3: the second
  CHECK(first.ok() && second.ok());
  CHECK(first.value.courseAngle == 4.452f && second.value.courseAngle == 5.846f && first.value.fullTurn == 6.2831855f && first.value.halfTurn == 3.1415927f);
  CHECK(!load::loadBillboardTint(executableWithTurns(6.2831855f, 0.7853982f), 7).ok());   // the words are not in the bytes the file holds

  const kamata::sim::BillboardTint tint = first.value;
  CHECK(kamata::sim::billboardWeight(tint, 4.452f) == 0.0f);                                  // along the course's angle
  const float wrapped = -0.5f + 6.2831855f;                                                    // a negative heading is brought up by a turn first
  CHECK(kamata::sim::billboardWeight(tint, -0.5f) == (wrapped - 4.452f) / 3.1415927f);
  CHECK(kamata::sim::billboardWeight(tint, 4.452f + 1.0f) == 1.0f / 3.1415927f);              // above it, within half a turn
  CHECK(kamata::sim::billboardWeight(tint, 4.452f - 1.0f) == 1.0f / 3.1415927f);              // below it
  CHECK(kamata::sim::billboardWeight(tint, 0.5f) == (6.2831855f - (4.452f - 0.5f)) / 3.1415927f);   // more than half a turn away: the other way round
  CHECK(kamata::sim::billboardWeight(kamata::sim::BillboardTint{}, 1.0f) == 0.0f);            // an unfilled tint
}

}  // namespace

int main() {
  testMapsEveryField();
  testRefusals();
  testBillboardTint();
  if (g_failures == 0) std::printf("draw data loader tests passed\n");
  return g_failures == 0 ? 0 : 1;
}
