#pragma once
// The visibility lists of a course (docs/formats/COURSE_MODEL.md, 7): for every section of the course (a run of 20 of its nodes) and
// every heading octant, the numbers of the blocks to draw, nearest first. The original picks a list from the camera's node and
// heading (functions 0x21D850, 0x21AE80) and copies it to the draw state (0x21D0B0, 0x21AF20); the choice is the selection code's, not the
// data's, so this holds the lists as the file gives them.
#include <cstddef>
#include <cstdint>
#include <vector>

#include "assets/geometry/file_view.h"
#include "core/outcome.h"

namespace kamata::assets::geometry {

inline constexpr std::size_t kVisibilityOctants = 8;

struct VisibilityList {
  // The list's header: how many blocks the list holds, and the counts a view mode takes instead. The original reads one of five
  // numbers by the view's detail value (0x21AF20) and clamps it to 256: the whole list when the value is 0 or above 3, `countView1`
  // for 1, `countView23` for 2 and 3, and the "near" count `nearView1` for 1 and `nearOther` for the rest.
  std::uint32_t count = 0;
  std::uint8_t countView1 = 0;
  std::uint8_t countView23 = 0;
  std::uint8_t nearOther = 0;
  std::uint8_t nearView1 = 0;
  std::vector<std::uint16_t> blocks;  // `count` block numbers (indices of the course's blocks)
};

struct CourseVisibility {
  std::int16_t nodeShift = 0;          // the second half-word of the model header: the loader `0x21AFF0` stores it in the word `0x334DA8`, which the course draw `0x21D850` adds to the viewed node before it takes the section (0 in the owner's course; -311 in the demo's, group 3; -220 in course 41)
  std::vector<VisibilityList> lists;   // section-major: lists[section * kVisibilityOctants + octant]

  std::size_t sections() const { return lists.size() / kVisibilityOctants; }
  const VisibilityList& list(std::size_t section, std::size_t octant) const { return lists[section * kVisibilityOctants + octant]; }
};

// Reads the lists of the model that starts at `modelAt`, whose `blockCount` blocks they number. Strict: every list lies inside the file,
// the lists tile the space before the block records in pointer order (each is its header, its blocks and padding to 4 bytes, and the next
// begins there), every block number is below `blockCount`, and no header count exceeds the list's.
core::Outcome<CourseVisibility> liftVisibility(const FileView& file, std::size_t modelAt, std::size_t blockCount);

// FNV-1a of the lists in order, value by value (the sections, then per list its header fields and blocks).
std::uint64_t hashVisibility(const CourseVisibility& visibility);

}  // namespace kamata::assets::geometry
