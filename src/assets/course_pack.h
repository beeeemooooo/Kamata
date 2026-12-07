#pragma once
// A course as the disc holds it: one pack of eight sections, R5.ALL entry 253 + course group (docs/formats/COURSE.md). The parser gives the
// sections as plain records and checks the pack against its own header, so that a damaged or foreign pack is refused with the section and
// the value that disagree. It decides nothing about a race: which of the two directions is played, the shift the loader applies to the nodes
// of group 2 and the ring of the length words are the loader's (src/load/course_load.h), not the format's.
//
// The records are the disc's bytes in native types, nothing more; the roles are in the format page, each with its tag.
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "core/outcome.h"

namespace kamata::assets {

inline constexpr std::uint32_t kCourseGroups = 7;
// The entry of the pack of group g is `EntryNumbers::coursePackFirst + g` (release.h; entries `courseTablesFirst + g` and `courseFlagsFirst + g` hold copies
// of its sections 0 and 7: course_survey.h).

inline constexpr std::size_t kCourseSections = 8;
inline constexpr std::size_t kCourseDirections = 2;  // 0 the course run forwards, 1 run the other way (hub +0x10 of the original)
inline constexpr std::size_t kCourseLanePoints = 6;
inline constexpr std::size_t kCourseStartSlots = 18;
inline constexpr std::size_t kCourseZonesPerDirection = 4;
inline constexpr std::size_t kCourseClassRows = 27;  // the rows of a direction in section 4
inline constexpr std::size_t kCourseColourEntries = 252;
inline constexpr std::size_t kCourseColoursPerEntry = 4;

// Section 0. One of the six points across a node (the road's edges and walls): offsets in centimetres and a flags halfword.
struct CourseLanePoint {
  std::array<std::int16_t, 3> offset{};
  std::uint16_t flags = 0;
};

// A node of the ring: where it is (x, y, z and a fourth word that is zero) and its six points.
struct CourseNode {
  std::array<float, 4> point{};
  std::array<CourseLanePoint, kCourseLanePoints> lanePoints{};
};

// The record of the segment that starts at a node (0x28 bytes).
struct CourseSegment {
  std::int32_t lengthWord = 0;
  float roadAngle = 0;
  float leftWidth = 0, rightWidth = 0, leftRoom = 0, rightRoom = 0;
  float angle = 0;
  float length = 0;
  float taper = 0;
  float unread = 0;  // +0x24: nothing in the update tree reads it
};

// Section 2: a lane record of a node (0x20 bytes) of one direction.
struct CourseLane {
  std::array<std::int16_t, 3> shift{};
  std::int16_t halfword = 0;  // +6, zero in every record of the disc
  float angle = 0, base = 0, factor = 0, center = 0, left = 0, right = 0;
};

// Section 1: the start line of one direction (0x170 bytes).
struct CourseStartSlot {
  float x = 0, y = 0, z = 0, heading = 0;
};
struct CourseStartGrid {
  std::array<std::int32_t, 4> words{};         // +0, +4, +8, +0xC
  std::array<float, 2> sideBounds{};           // +0x18, +0x1C
  std::array<std::int16_t, kCourseStartSlots> gaps{};   // +0x20: nodes between a slot and the next
  std::array<CourseStartSlot, kCourseStartSlots> slots{};  // +0x50
};

// Section 3: a range of nodes (zero and zero when the direction has fewer than four).
struct CourseZone {
  std::uint32_t first = 0, second = 0;
};

// Section 4: four words a row, a row for each class of car and direction.
using CourseClassRow = std::array<std::uint32_t, 4>;

// Section 6: four colours of three bytes.
using CourseColourEntry = std::array<std::array<std::uint8_t, 3>, kCourseColoursPerEntry>;

// Section 0 alone: the node table and the segment table with the total length. The opening cinematic's city pack holds a section of this form (docs/formats/CINEMATIC.md 3.2) and no other section of a course pack.
struct CourseNodeTable {
  float totalLength = 0;
  std::vector<CourseNode> nodes;
  std::vector<CourseSegment> segments;
};

struct CoursePack {
  // Section 0: the header floats and the two tables.
  float totalLength = 0;  // +4 of the section: the sum of the segments' lengths (the original's hub +0xB4)
  std::vector<CourseNode> nodes;
  std::vector<CourseSegment> segments;
  // Section 1.
  std::array<CourseStartGrid, kCourseDirections> startGrids{};
  // Section 2: a lane record of each node, for each direction.
  std::array<std::vector<CourseLane>, kCourseDirections> lanes;
  // Section 3 and 4.
  std::array<std::array<CourseZone, kCourseZonesPerDirection>, kCourseDirections> zones{};
  std::array<std::array<CourseClassRow, kCourseClassRows>, kCourseDirections> classRows{};
  // Section 5: a draw-side packet, kept as bytes (the renderer's, not read here).
  std::vector<std::uint8_t> drawPacket;
  // Section 6.
  std::array<CourseColourEntry, kCourseColourEntries> colours{};
  // Section 7: the course word (the group, in every pack) and one flag word of each node.
  std::uint32_t flagsCourseWord = 0;
  std::vector<std::uint32_t> flags;

  [[nodiscard]] std::size_t nodeCount() const { return nodes.size(); }

  // The class row `0x215E58` points hub +0x394 at: row `row` of the direction's half, read at the address the original computes (section 4 + direction * 0x1B0 +
  // row * 16) with no bound, as the original reads it. A row number of `kCourseClassRows` or more therefore reads on into the next half (the forwards run's rows
  // 27 and up are the other direction's rows 0 and up) and, past the second half, into the first bytes of section 5, the draw packet, which follows section 4 in
  // the original's heap (docs/formats/COURSE.md 6). Fails for a negative row, a direction that is not 0 or 1, and an address past section 5.
  [[nodiscard]] core::Outcome<CourseClassRow> classRowAt(std::size_t direction, std::int32_t row) const;
};

// The eight sections of a pack as byte ranges of it, cut by the pack's own header (a count of 8, nine offsets and two zero words). The spans
// point into the pack, which must outlive them.
using CoursePackSections = std::array<std::span<const std::uint8_t>, kCourseSections>;

// Cuts a pack into its sections. Fails when the header does not describe the pack: a wrong count, a first section that is not at 0x30, a
// non-zero word after the offsets, offsets that do not rise or that end anywhere but at the pack's size.
core::Outcome<CoursePackSections> splitCoursePack(std::span<const std::uint8_t> pack);

// Parses the sections of the pack of course group `group` (entry `EntryNumbers::coursePackFirst + group`). Fails, naming the group, the section and the
// value, when a section does not have the size and the internal offsets its node count gives, or when section 7 does not carry the group.
core::Outcome<CoursePack> parseCoursePack(const CoursePackSections& sections, std::uint32_t group);

// Parses a section 0 on its own, with the checks `parseCoursePack` makes of it (the sizes its node count gives).
core::Outcome<CourseNodeTable> parseCourseNodeTable(std::span<const std::uint8_t> section);

// The two steps together, for a caller that has no use for the sections.
core::Outcome<CoursePack> parseCoursePack(std::span<const std::uint8_t> pack, std::uint32_t group);

}  // namespace kamata::assets
