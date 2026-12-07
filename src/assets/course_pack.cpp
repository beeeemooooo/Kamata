#include "assets/course_pack.h"

#include <bit>
#include <string>

#include "core/byte_io.h"
#include "core/status.h"

namespace kamata::assets {
namespace {

constexpr std::uint32_t kHeaderBytes = 0x30;  // the count, nine offsets and two zero words
constexpr std::uint32_t kNodeBytes = 64, kSegmentBytes = 40, kLaneBytes = 32;
constexpr std::uint32_t kTablesHeaderBytes = 16, kLanesHeaderBytes = 16, kFlagsHeaderBytes = 8;
constexpr std::uint32_t kStartGridBytes = 0x170;
constexpr std::uint32_t kZonesBytes = kCourseZonesPerDirection * 8, kClassRowBytes = 16;
constexpr std::uint32_t kColoursBytes = kCourseColourEntries * kCourseColoursPerEntry * 3;
constexpr std::uint32_t kSectionAlignment = 16;

std::uint64_t padded(std::uint64_t bytes) { return (bytes + kSectionAlignment - 1) / kSectionAlignment * kSectionAlignment; }

float readFloat(core::ByteReader& reader) { return std::bit_cast<float>(reader.u32()); }
std::int16_t readS16(core::ByteReader& reader) { return static_cast<std::int16_t>(reader.u16()); }
std::int32_t readS32(core::ByteReader& reader) { return static_cast<std::int32_t>(reader.u32()); }

std::string where(std::size_t section) { return "course pack, section " + std::to_string(section) + ": "; }

// Section 0.
core::Status parseTables(std::span<const std::uint8_t> bytes, CoursePack& out) {
  if (bytes.size() < kTablesHeaderBytes) return core::failed(where(0) + "only " + std::to_string(bytes.size()) + " bytes, less than its header");
  core::ByteReader header(bytes);
  const std::uint32_t count = header.u32();
  out.totalLength = readFloat(header);
  const std::uint32_t vertexAt = header.u32(), segmentAt = header.u32();
  if (count == 0) return core::failed(where(0) + "no nodes");
  if (vertexAt != kTablesHeaderBytes) return core::failed(where(0) + "the node table starts at " + std::to_string(vertexAt) + ", not " + std::to_string(kTablesHeaderBytes));
  const std::uint64_t segmentsExpected = kTablesHeaderBytes + std::uint64_t{kNodeBytes} * count;
  if (segmentAt != segmentsExpected) {
    return core::failed(where(0) + "the segment table starts at " + std::to_string(segmentAt) + ", where " + std::to_string(count) + " nodes of 64 bytes end at " + std::to_string(segmentsExpected));
  }
  const std::uint64_t used = segmentsExpected + std::uint64_t{kSegmentBytes} * count;
  if (padded(used) != bytes.size()) {
    return core::failed(where(0) + std::to_string(bytes.size()) + " bytes, where " + std::to_string(count) + " nodes and segments take " + std::to_string(used) + " (" + std::to_string(padded(used)) + " padded)");
  }
  out.nodes.resize(count);
  core::ByteReader nodes(bytes.subspan(vertexAt, std::uint64_t{kNodeBytes} * count));
  for (CourseNode& node : out.nodes) {
    for (float& coordinate : node.point) coordinate = readFloat(nodes);
    for (CourseLanePoint& point : node.lanePoints) {
      for (std::int16_t& offset : point.offset) offset = readS16(nodes);
      point.flags = nodes.u16();
    }
  }
  out.segments.resize(count);
  core::ByteReader segments(bytes.subspan(segmentAt, std::uint64_t{kSegmentBytes} * count));
  for (CourseSegment& segment : out.segments) {
    segment.lengthWord = readS32(segments);
    segment.roadAngle = readFloat(segments);
    segment.leftWidth = readFloat(segments);
    segment.rightWidth = readFloat(segments);
    segment.leftRoom = readFloat(segments);
    segment.rightRoom = readFloat(segments);
    segment.angle = readFloat(segments);
    segment.length = readFloat(segments);
    segment.taper = readFloat(segments);
    segment.unread = readFloat(segments);
  }
  return core::done();
}

// Section 1.
core::Status parseStartGrids(std::span<const std::uint8_t> bytes, CoursePack& out) {
  if (bytes.size() != kCourseDirections * kStartGridBytes) {
    return core::failed(where(1) + std::to_string(bytes.size()) + " bytes, not two start lines of " + std::to_string(kStartGridBytes));
  }
  for (std::size_t direction = 0; direction < kCourseDirections; ++direction) {
    core::ByteReader reader(bytes.subspan(direction * kStartGridBytes, kStartGridBytes));
    CourseStartGrid& grid = out.startGrids[direction];
    for (std::int32_t& word : grid.words) word = readS32(reader);
    reader.u32();
    reader.u32();
    for (float& bound : grid.sideBounds) bound = readFloat(reader);
    for (std::int16_t& gap : grid.gaps) gap = readS16(reader);
    reader.raw(0x50 - 0x20 - 2 * kCourseStartSlots);
    for (CourseStartSlot& slot : grid.slots) {
      slot.x = readFloat(reader);
      slot.y = readFloat(reader);
      slot.z = readFloat(reader);
      slot.heading = readFloat(reader);
    }
  }
  return core::done();
}

// Section 2.
core::Status parseLanes(std::span<const std::uint8_t> bytes, std::uint32_t count, CoursePack& out) {
  const std::uint64_t tableBytes = std::uint64_t{kLaneBytes} * count;
  if (bytes.size() != kLanesHeaderBytes + kCourseDirections * tableBytes) {
    return core::failed(where(2) + std::to_string(bytes.size()) + " bytes, where a header and two lane tables of " + std::to_string(count) + " records take " +
                                 std::to_string(kLanesHeaderBytes + kCourseDirections * tableBytes));
  }
  core::ByteReader header(bytes);
  const std::uint32_t zero0 = header.u32(), zero1 = header.u32(), forwardAt = header.u32(), reverseAt = header.u32();
  if (zero0 != 0 || zero1 != 0) return core::failed(where(2) + "the header's first two words are not zero");
  if (forwardAt != kLanesHeaderBytes || reverseAt != kLanesHeaderBytes + tableBytes) {
    return core::failed(where(2) + "the lane tables start at " + std::to_string(forwardAt) + " and " + std::to_string(reverseAt) + ", not at " + std::to_string(kLanesHeaderBytes) + " and " +
                                 std::to_string(kLanesHeaderBytes + tableBytes));
  }
  for (std::size_t direction = 0; direction < kCourseDirections; ++direction) {
    std::vector<CourseLane>& lanes = out.lanes[direction];
    lanes.resize(count);
    core::ByteReader reader(bytes.subspan(kLanesHeaderBytes + direction * tableBytes, tableBytes));
    for (CourseLane& lane : lanes) {
      for (std::int16_t& shift : lane.shift) shift = readS16(reader);
      lane.halfword = readS16(reader);
      lane.angle = readFloat(reader);
      lane.base = readFloat(reader);
      lane.factor = readFloat(reader);
      lane.center = readFloat(reader);
      lane.left = readFloat(reader);
      lane.right = readFloat(reader);
    }
  }
  return core::done();
}

// Sections 3 and 4.
core::Status parseZones(std::span<const std::uint8_t> bytes, CoursePack& out) {
  if (bytes.size() != kCourseDirections * kZonesBytes) return core::failed(where(3) + std::to_string(bytes.size()) + " bytes, not " + std::to_string(kCourseDirections * kZonesBytes));
  core::ByteReader reader(bytes);
  for (auto& direction : out.zones) {
    for (CourseZone& zone : direction) {
      zone.first = reader.u32();
      zone.second = reader.u32();
    }
  }
  return core::done();
}

core::Status parseClassRows(std::span<const std::uint8_t> bytes, CoursePack& out) {
  if (bytes.size() != kCourseDirections * kCourseClassRows * kClassRowBytes) {
    return core::failed(where(4) + std::to_string(bytes.size()) + " bytes, not " + std::to_string(kCourseDirections * kCourseClassRows * kClassRowBytes));
  }
  core::ByteReader reader(bytes);
  for (auto& direction : out.classRows) {
    for (CourseClassRow& row : direction) {
      for (std::uint32_t& word : row) word = reader.u32();
    }
  }
  return core::done();
}

// Section 6.
core::Status parseColours(std::span<const std::uint8_t> bytes, CoursePack& out) {
  if (bytes.size() != kColoursBytes) return core::failed(where(6) + std::to_string(bytes.size()) + " bytes, not " + std::to_string(kColoursBytes));
  core::ByteReader reader(bytes);
  for (CourseColourEntry& entry : out.colours) {
    for (auto& colour : entry) {
      for (std::uint8_t& channel : colour) channel = reader.u8();
    }
  }
  return core::done();
}

// Section 7.
core::Status parseFlags(std::span<const std::uint8_t> bytes, std::uint32_t count, std::uint32_t group, CoursePack& out) {
  const std::uint64_t used = kFlagsHeaderBytes + std::uint64_t{4} * count;
  if (bytes.size() != padded(used)) return core::failed(where(7) + std::to_string(bytes.size()) + " bytes, where " + std::to_string(count) + " flag words take " + std::to_string(used) + " (" + std::to_string(padded(used)) + " padded)");
  core::ByteReader reader(bytes);
  out.flagsCourseWord = reader.u32();
  const std::uint32_t words = reader.u32();
  if (out.flagsCourseWord != group) return core::failed(where(7) + "its course word is " + std::to_string(out.flagsCourseWord) + ", not the group " + std::to_string(group));
  if (words != count) return core::failed(where(7) + "it counts " + std::to_string(words) + " nodes, section 0 has " + std::to_string(count));
  out.flags.resize(count);
  for (std::uint32_t& flag : out.flags) flag = reader.u32();
  return core::done();
}

}  // namespace

core::Outcome<CoursePackSections> splitCoursePack(std::span<const std::uint8_t> pack) {
  using Result = core::Outcome<CoursePackSections>;
  core::ByteReader reader(pack);
  const std::uint32_t count = reader.u32();
  std::array<std::uint32_t, kCourseSections + 1> offsets{};
  for (std::uint32_t& offset : offsets) offset = reader.u32();
  const std::uint32_t zero0 = reader.u32(), zero1 = reader.u32();
  if (!reader.ok()) return Result::failure("course pack: " + std::to_string(pack.size()) + " bytes, less than its " + std::to_string(kHeaderBytes) + "-byte header");
  if (count != kCourseSections) return Result::failure("course pack: the header counts " + std::to_string(count) + " sections, not " + std::to_string(kCourseSections));
  if (offsets[0] != kHeaderBytes) return Result::failure("course pack: section 0 starts at " + std::to_string(offsets[0]) + ", not at the end of the header, " + std::to_string(kHeaderBytes));
  if (zero0 != 0 || zero1 != 0) return Result::failure("course pack: the two words after the offsets are not zero");
  for (std::size_t i = 0; i < kCourseSections; ++i) {
    if (offsets[i + 1] <= offsets[i]) {
      return Result::failure("course pack: section " + std::to_string(i) + " starts at " + std::to_string(offsets[i]) + " and the next at " + std::to_string(offsets[i + 1]) + ": the offsets do not rise");
    }
  }
  if (offsets[kCourseSections] != pack.size()) {
    return Result::failure("course pack: the last section ends at " + std::to_string(offsets[kCourseSections]) + ", the pack has " + std::to_string(pack.size()) + " bytes");
  }
  CoursePackSections sections;
  for (std::size_t i = 0; i < kCourseSections; ++i) sections[i] = pack.subspan(offsets[i], offsets[i + 1] - offsets[i]);
  return Result::success(sections);
}

core::Outcome<CourseClassRow> CoursePack::classRowAt(std::size_t direction, std::int32_t row) const {
  using Result = core::Outcome<CourseClassRow>;
  if (direction >= kCourseDirections || row < 0) return Result::failure("the class row " + std::to_string(row) + " of direction " + std::to_string(direction) + " is no address of the pack");
  const std::size_t flat = direction * kCourseClassRows + static_cast<std::size_t>(row);
  constexpr std::size_t rowsOfSection4 = kCourseDirections * kCourseClassRows;
  if (flat < rowsOfSection4) return Result::success(classRows[flat / kCourseClassRows][flat % kCourseClassRows]);
  const std::size_t at = (flat - rowsOfSection4) * kClassRowBytes;  // section 5 follows section 4
  if (at + kClassRowBytes > drawPacket.size())
    return Result::failure("the class row " + std::to_string(row) + " of direction " + std::to_string(direction) + " is past section 5 (" + std::to_string(drawPacket.size()) + " bytes)");
  CourseClassRow out{};
  for (std::size_t i = 0; i < out.size(); ++i) {
    const std::size_t b = at + i * 4;
    out[i] = static_cast<std::uint32_t>(drawPacket[b]) | static_cast<std::uint32_t>(drawPacket[b + 1]) << 8 | static_cast<std::uint32_t>(drawPacket[b + 2]) << 16 |
             static_cast<std::uint32_t>(drawPacket[b + 3]) << 24;
  }
  return Result::success(out);
}

core::Outcome<CoursePack> parseCoursePack(const CoursePackSections& sections, std::uint32_t group) {
  using Result = core::Outcome<CoursePack>;
  CoursePack out;
  const auto fail = [group](const core::Status& status) { return Result::failure("course group " + std::to_string(group) + ": " + status.error); };
  if (const auto s = parseTables(sections[0], out); !s.ok()) return fail(s);
  const auto count = static_cast<std::uint32_t>(out.nodes.size());
  if (const auto s = parseStartGrids(sections[1], out); !s.ok()) return fail(s);
  if (const auto s = parseLanes(sections[2], count, out); !s.ok()) return fail(s);
  if (const auto s = parseZones(sections[3], out); !s.ok()) return fail(s);
  if (const auto s = parseClassRows(sections[4], out); !s.ok()) return fail(s);
  out.drawPacket.assign(sections[5].begin(), sections[5].end());
  if (const auto s = parseColours(sections[6], out); !s.ok()) return fail(s);
  if (const auto s = parseFlags(sections[7], count, group, out); !s.ok()) return fail(s);
  return Result::success(std::move(out));
}

core::Outcome<CourseNodeTable> parseCourseNodeTable(std::span<const std::uint8_t> section) {
  CoursePack scratch;
  if (const auto s = parseTables(section, scratch); !s.ok()) return core::Outcome<CourseNodeTable>::failure(s.error);
  return core::Outcome<CourseNodeTable>::success({scratch.totalLength, std::move(scratch.nodes), std::move(scratch.segments)});
}

core::Outcome<CoursePack> parseCoursePack(std::span<const std::uint8_t> pack, std::uint32_t group) {
  const auto sections = splitCoursePack(pack);
  if (!sections.ok()) return core::Outcome<CoursePack>::failure("course group " + std::to_string(group) + ": " + sections.error);
  return parseCoursePack(sections.value, group);
}

}  // namespace kamata::assets
