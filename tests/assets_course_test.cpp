// The course pack parser (docs/formats/COURSE.md) over a pack the test makes: three nodes, no byte of the game. A good pack gives back every
// value written; every refusal names the section and the value that disagree.
#include <array>
#include <bit>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include "assets/course_pack.h"
#include "assets/course_survey.h"
#include "check.h"
#include "core/byte_io.h"

using namespace kamata;
using namespace kamata::assets;

int g_failures = 0;

namespace {

constexpr std::uint32_t kNodes = 3, kGroup = 5;

void f32(core::ByteWriter& w, float v) { w.u32(std::bit_cast<std::uint32_t>(v)); }
void s16(core::ByteWriter& w, int v) { w.u16(static_cast<std::uint16_t>(v)); }
void zeros(core::ByteWriter& w, std::size_t count) {
  for (std::size_t i = 0; i < count; ++i) w.u8(0);
}
void padTo16(core::ByteWriter& w, std::size_t start) {
  while ((w.bytes().size() - start) % 16 != 0) w.u8(0);
}

// The knobs a refusal test turns.
struct Make {
  std::uint32_t count = 8;
  std::uint32_t nodes = kNodes;
  std::uint32_t vertexAt = 16;
  std::uint32_t segmentAt = 16 + 64 * kNodes;
  std::uint32_t laneForwardAt = 16;
  std::uint32_t flagsGroup = kGroup;
  std::uint32_t flagsNodes = kNodes;
  std::size_t startGridBytes = 2 * 0x170;
  std::size_t zoneBytes = 64;
  std::size_t classBytes = 864;
  std::size_t colourBytes = 3024;
  int lastOffsetExtra = 0;
  bool risingOffsets = true;
};

std::vector<std::uint8_t> section0(const Make& m) {
  core::ByteWriter w;
  w.u32(m.nodes);
  f32(w, 7.5f);
  w.u32(m.vertexAt);
  w.u32(m.segmentAt);
  for (std::uint32_t i = 0; i < kNodes; ++i) {
    f32(w, 10.0f * static_cast<float>(i));
    f32(w, 1.0f);
    f32(w, -2.0f * static_cast<float>(i));
    f32(w, 0.0f);
    for (int k = 0; k < 6; ++k) {
      s16(w, 0);
      s16(w, 0);
      s16(w, 100 * (k - 3) + static_cast<int>(i));
      w.u16(k == 2 || k == 3 ? 0x8000 : 0);
    }
  }
  for (std::uint32_t i = 0; i < kNodes; ++i) {
    w.u32(250 + i);
    f32(w, 0.5f);
    f32(w, 10.0f);
    f32(w, 11.0f);
    f32(w, 9.0f);
    f32(w, 8.0f);
    f32(w, 0.25f);
    f32(w, 2.5f);
    f32(w, 0.0f);
    f32(w, 0.0f);
  }
  padTo16(w, 0);
  return w.release();
}

std::vector<std::uint8_t> section1(const Make& m) {
  core::ByteWriter w;
  for (int direction = 0; direction < 2; ++direction) {
    w.u32(1 + direction);
    w.u32(2);
    w.u32(3);
    w.u32(static_cast<std::uint32_t>(direction == 0 ? 2 : -3));
    zeros(w, 8);
    f32(w, -2.2f);
    f32(w, 2.2f);
    for (int i = 0; i < 18; ++i) s16(w, 10 + i);
    zeros(w, 12);
    for (int i = 0; i < 18; ++i) {
      f32(w, static_cast<float>(i));
      f32(w, 1.0f);
      f32(w, static_cast<float>(-i));
      f32(w, 0.5f);
    }
  }
  std::vector<std::uint8_t> bytes = w.release();
  bytes.resize(m.startGridBytes, 0);
  return bytes;
}

std::vector<std::uint8_t> section2(const Make& m) {
  core::ByteWriter w;
  w.u32(0);
  w.u32(0);
  w.u32(m.laneForwardAt);
  w.u32(16 + 32 * kNodes);
  for (int direction = 0; direction < 2; ++direction) {
    for (std::uint32_t i = 0; i < kNodes; ++i) {
      s16(w, 0);
      s16(w, 0);
      s16(w, -395 + 100 * direction + static_cast<int>(i));
      s16(w, 0);
      f32(w, 0.125f);
      f32(w, 2.5f);
      f32(w, 0.0f);
      f32(w, -3.95f);
      f32(w, 5.0f);
      f32(w, 12.0f);
    }
  }
  return w.release();
}

std::vector<std::uint8_t> counted(std::size_t bytes, std::uint8_t first) {
  std::vector<std::uint8_t> out(bytes);
  for (std::size_t i = 0; i < bytes; ++i) out[i] = static_cast<std::uint8_t>(first + i);
  return out;
}

std::vector<std::uint8_t> section3(const Make& m) {
  core::ByteWriter w;
  for (int i = 0; i < 16; ++i) w.u32(static_cast<std::uint32_t>(i < 4 ? 2 - i % 3 : 0));
  std::vector<std::uint8_t> bytes = w.release();
  bytes.resize(m.zoneBytes, 0);
  return bytes;
}

std::vector<std::uint8_t> section7(const Make& m) {
  core::ByteWriter w;
  w.u32(m.flagsGroup);
  w.u32(m.flagsNodes);
  for (std::uint32_t i = 0; i < kNodes; ++i) w.u32(0x80000a10u + i);
  padTo16(w, 0);
  return w.release();
}

std::vector<std::uint8_t> makePack(const Make& m = {}) {
  const std::vector<std::vector<std::uint8_t>> sections = {section0(m),         section1(m), section2(m), section3(m), counted(m.classBytes, 1),
                                                           counted(2624, 9),    counted(m.colourBytes, 7), section7(m)};
  core::ByteWriter w;
  w.u32(m.count);
  std::uint32_t at = 0x30;
  std::vector<std::uint32_t> offsets;
  for (const auto& section : sections) {
    offsets.push_back(at);
    at += static_cast<std::uint32_t>(section.size());
  }
  offsets.push_back(at + static_cast<std::uint32_t>(m.lastOffsetExtra));
  if (!m.risingOffsets) offsets[3] = offsets[2];
  for (std::uint32_t offset : offsets) w.u32(offset);
  zeros(w, 0x30 - w.bytes().size());
  for (const auto& section : sections) w.raw(section);
  return w.release();
}

bool refusedWith(const std::vector<std::uint8_t>& pack, const char* wanted) {
  const auto parsed = parseCoursePack(pack, kGroup);
  if (parsed.ok()) {
    std::printf("  accepted, wanted a refusal naming '%s'\n", wanted);
    return false;
  }
  if (parsed.error.find(wanted) == std::string::npos) std::printf("  error was: %s\n  wanted: %s\n", parsed.error.c_str(), wanted);
  return parsed.error.find(wanted) != std::string::npos;
}

}  // namespace

static void test_a_good_pack_gives_back_what_was_written() {
  const auto parsed = parseCoursePack(makePack(), kGroup);
  CHECK(parsed.ok());
  if (!parsed.ok()) {
    std::printf("  %s\n", parsed.error.c_str());
    return;
  }
  const CoursePack& p = parsed.value;
  CHECK(p.nodeCount() == kNodes && p.segments.size() == kNodes && p.flags.size() == kNodes);
  CHECK(p.totalLength == 7.5f);
  CHECK(p.nodes[2].point[0] == 20.0f && p.nodes[2].point[2] == -4.0f && p.nodes[1].point[1] == 1.0f);
  CHECK(p.nodes[1].lanePoints[0].offset[2] == -299 && p.nodes[1].lanePoints[5].offset[2] == 201);
  CHECK(p.nodes[0].lanePoints[2].flags == 0x8000 && p.nodes[0].lanePoints[1].flags == 0);
  CHECK(p.segments[2].lengthWord == 252 && p.segments[2].roadAngle == 0.5f && p.segments[2].leftWidth == 10.0f && p.segments[2].rightWidth == 11.0f);
  CHECK(p.segments[0].leftRoom == 9.0f && p.segments[0].rightRoom == 8.0f && p.segments[0].angle == 0.25f && p.segments[0].length == 2.5f);
  CHECK(p.startGrids[0].words[0] == 1 && p.startGrids[1].words[0] == 2 && p.startGrids[0].words[3] == 2 && p.startGrids[1].words[3] == -3);
  CHECK(p.startGrids[0].sideBounds[1] == 2.2f && p.startGrids[0].gaps[17] == 27 && p.startGrids[1].slots[17].x == 17.0f && p.startGrids[1].slots[17].z == -17.0f &&
        p.startGrids[1].slots[3].heading == 0.5f && p.startGrids[0].slots[4].y == 1.0f);
  CHECK(p.lanes[0].size() == kNodes && p.lanes[1].size() == kNodes);
  CHECK(p.lanes[0][1].shift[2] == -394 && p.lanes[1][2].shift[2] == -293 && p.lanes[1][0].angle == 0.125f && p.lanes[0][0].center == -3.95f && p.lanes[0][0].right == 12.0f);
  CHECK(p.zones[0][0].first == 2 && p.zones[0][0].second == 1 && p.zones[0][2].first == 0);
  CHECK(p.classRows[0][0][0] == 0x04030201u + 0 && p.classRows[1][26][3] != 0);
  CHECK(p.drawPacket.size() == 2624 && p.drawPacket[0] == 9);
  CHECK(p.colours[0][0][0] == 7 && p.colours[0][0][1] == 8 && p.colours[251][3][2] == static_cast<std::uint8_t>(7 + 3023));
  CHECK(p.flagsCourseWord == kGroup && p.flags[2] == 0x80000a12u);
}

static void test_the_header_cuts_the_pack_into_its_sections() {
  const std::vector<std::uint8_t> pack = makePack();
  const auto split = splitCoursePack(pack);
  CHECK(split.ok());
  if (!split.ok()) return;
  CHECK(split.value[0].data() == pack.data() + 0x30 && split.value[1].size() == 0x2E0 && split.value[7].data() + split.value[7].size() == pack.data() + pack.size());
  Make wrongCount;
  wrongCount.count = 7;
  CHECK(refusedWith(makePack(wrongCount), "counts 7 sections"));
  Make notRising;
  notRising.risingOffsets = false;
  CHECK(refusedWith(makePack(notRising), "do not rise"));
  Make wrongEnd;
  wrongEnd.lastOffsetExtra = 16;
  CHECK(refusedWith(makePack(wrongEnd), "the last section ends at"));
  CHECK(refusedWith({1, 2, 3}, "less than its 48-byte header"));
  std::vector<std::uint8_t> wordAfter = pack;
  wordAfter[44] = 1;
  CHECK(refusedWith(wordAfter, "two words after the offsets are not zero"));
  std::vector<std::uint8_t> firstAt = pack;
  firstAt[4] = 0x40;
  CHECK(refusedWith(firstAt, "section 0 starts at 64"));
}

static void test_every_section_refuses_what_its_node_count_contradicts() {
  Make noNodes;
  noNodes.nodes = 0;
  CHECK(refusedWith(makePack(noNodes), "section 0: no nodes"));
  Make nodeTable;
  nodeTable.vertexAt = 32;
  CHECK(refusedWith(makePack(nodeTable), "section 0: the node table starts at 32"));
  Make segmentTable;
  segmentTable.segmentAt = 16 + 64 * kNodes + 8;
  CHECK(refusedWith(makePack(segmentTable), "section 0: the segment table starts at"));
  Make grid;
  grid.startGridBytes = 0x2E0 - 16;
  CHECK(refusedWith(makePack(grid), "section 1:"));
  Make lanes;
  lanes.laneForwardAt = 48;
  CHECK(refusedWith(makePack(lanes), "section 2: the lane tables start at"));
  Make zones;
  zones.zoneBytes = 48;
  CHECK(refusedWith(makePack(zones), "section 3:"));
  Make rows;
  rows.classBytes = 848;
  CHECK(refusedWith(makePack(rows), "section 4:"));
  Make colours;
  colours.colourBytes = 3008;
  CHECK(refusedWith(makePack(colours), "section 6:"));
  Make flagsGroup;
  flagsGroup.flagsGroup = 4;
  CHECK(refusedWith(makePack(flagsGroup), "section 7: its course word is 4, not the group 5"));
  Make flagsNodes;
  flagsNodes.flagsNodes = 4;
  CHECK(refusedWith(makePack(flagsNodes), "section 7: it counts 4 nodes, section 0 has 3"));
}

static void test_a_short_section_zero_is_refused_before_it_is_read() {
  Make m;
  std::vector<std::uint8_t> pack = makePack(m);
  // Section 0 cut to 8 bytes: move every later offset down so that the header still describes the pack.
  const auto split = splitCoursePack(pack);
  const std::uint32_t cut = static_cast<std::uint32_t>(split.value[0].size()) - 8;
  std::array<std::uint32_t, kCourseSections + 1> at{};
  for (std::size_t i = 0; i < kCourseSections; ++i) at[i] = static_cast<std::uint32_t>(split.value[i].data() - pack.data());
  at[kCourseSections] = static_cast<std::uint32_t>(pack.size());
  pack.erase(pack.begin() + 0x30 + 8, pack.begin() + 0x30 + 8 + cut);
  for (std::size_t i = 1; i <= kCourseSections; ++i) {
    for (int b = 0; b < 4; ++b) pack[4 + 4 * i + static_cast<std::size_t>(b)] = static_cast<std::uint8_t>((at[i] - cut) >> (8 * b));
  }
  CHECK(refusedWith(pack, "section 0: only 8 bytes"));
}

// A course of three nodes whose figures are worked by hand: nodes at (0, 0), (3, 0), (3, 4) in x and z, so the segments (the last one back to the
// first) are 3, 4 and 5 long, with road angles atan2(0, 3) = 0, atan2(4, 0) = pi / 2 and atan2(-4, -3).
static CoursePack handMadeCourse() {
  CoursePack c;
  c.nodes.resize(3);
  c.nodes[0].point = {0.0f, 0.0f, 0.0f, 0.0f};
  c.nodes[1].point = {3.0f, 0.0f, 0.0f, 0.0f};
  c.nodes[2].point = {3.0f, 0.0f, 4.0f, 0.0f};
  c.segments.resize(3);
  const float lengths[3] = {3.0f, 4.0f, 5.0f}, angles[3] = {0.0f, 1.5707963f, -2.2142974f};
  for (int i = 0; i < 3; ++i) {
    c.segments[static_cast<std::size_t>(i)].length = lengths[i];
    c.segments[static_cast<std::size_t>(i)].lengthWord = static_cast<std::int32_t>(lengths[i] * 100.0f);
    c.segments[static_cast<std::size_t>(i)].roadAngle = angles[i];
  }
  c.totalLength = 12.0f;
  c.startGrids[0].words[0] = 2;
  c.startGrids[1].words[0] = 3;  // not a node of a course of three
  c.zones[0][0] = {2, 1};
  c.zones[1][0] = {0, 7};  // 7 is not a node
  return c;
}

static void test_the_survey_counts_what_holds_and_not_what_does_not() {
  CourseSurvey survey;
  CoursePack course = handMadeCourse();
  addCourseFigures(course, survey);
  CHECK(survey.nodes == 3 && survey.segmentLengths == 3 && survey.segmentLengthWords == 3 && survey.segmentRoadAngles == 3 && survey.lengthTotals == 1);
  CHECK(survey.startNodes == 1 && survey.startNodesExpected == 2);
  CHECK(survey.zoneRangesExpected == 8 && survey.zoneRanges == 7);
  // The wrap of the last node to the first (a length of 5.5 is not the distance 5, and its length word 500 is not 550), a length word one off, a road angle a hair out and a header length that is not the sum are each counted.
  course.segments[2].length = 5.5f;
  course.segments[1].lengthWord = 399;
  course.segments[0].roadAngle = 0.01f;
  course.totalLength = 13.0f;
  CourseSurvey changed;
  addCourseFigures(course, changed);
  CHECK(changed.segmentLengths == 2 && changed.segmentLengthWords == 1 && changed.segmentRoadAngles == 2 && changed.lengthTotals == 0);
}

static void test_a_copy_is_the_start_of_its_section_with_zero_padding() {
  const std::vector<std::uint8_t> section = {1, 2, 3, 4, 0, 0};
  CHECK(isCourseCopy({section.data(), 4}, section));
  CHECK(isCourseCopy(section, section));
  CHECK(!isCourseCopy({section.data(), 3}, section));  // the byte after it is not padding
  std::vector<std::uint8_t> other = {1, 2, 9, 4};
  CHECK(!isCourseCopy(other, section));
  const std::vector<std::uint8_t> padded(20, 0);
  CHECK(!isCourseCopy({padded.data(), 4}, padded));  // sixteen bytes of padding or more is not padding
  CHECK(isCourseCopy({padded.data(), 5}, padded));
  CHECK(!isCourseCopy({section.data(), 6}, {section.data(), 5}));  // longer than its section
}

int main() {
  test_a_good_pack_gives_back_what_was_written();
  test_the_header_cuts_the_pack_into_its_sections();
  test_every_section_refuses_what_its_node_count_contradicts();
  test_a_short_section_zero_is_refused_before_it_is_read();
  test_the_survey_counts_what_holds_and_not_what_does_not();
  test_a_copy_is_the_start_of_its_section_with_zero_padding();
  if (g_failures) {
    std::printf("%d check(s) failed\n", g_failures);
    return 1;
  }
  std::printf("assets course: all checks passed\n");
  return 0;
}
