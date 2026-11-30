#include "assets/geometry/course_visibility.h"

#include <algorithm>
#include <numeric>
#include <string>

#include "core/value_hash.h"

namespace kamata::assets::geometry {
namespace {

constexpr std::size_t kModelHeaderSections = 0;  // u16: the number of sections
constexpr std::size_t kModelHeaderShift = 2;     // s16
constexpr std::size_t kModelHeaderBlockCount = 4;
constexpr std::size_t kModelHeaderRecords = 8;
constexpr std::size_t kModelHeaderLists = 12;    // sections x 8 pointers
constexpr std::size_t kListHeaderBytes = 8;

std::size_t listBytes(std::uint32_t count) { return (kListHeaderBytes + std::size_t{count} * 2 + 3) / 4 * 4; }

core::Outcome<CourseVisibility> fail(const std::string& what) { return core::Outcome<CourseVisibility>::failure("visibility lists: " + what); }

}  // namespace

core::Outcome<CourseVisibility> liftVisibility(const FileView& file, std::size_t modelAt, std::size_t blockCount) {
  FileReader r(file);
  const std::size_t sections = r.u16(modelAt + kModelHeaderSections);
  const std::size_t recordsAt = r.pointer(modelAt + kModelHeaderRecords, modelAt);
  if (!r.ok()) return fail(r.error());
  if (r.u32(modelAt + kModelHeaderBlockCount) != blockCount) return fail("the model header's block count is not the one given");
  if (sections == 0) return fail("a course with no sections");

  CourseVisibility out;
  out.nodeShift = r.s16(modelAt + kModelHeaderShift);
  const std::size_t listCount = sections * kVisibilityOctants;
  std::vector<std::size_t> at(listCount);
  for (std::size_t i = 0; i < listCount; ++i) at[i] = r.pointer(modelAt + kModelHeaderLists + 4 * i, modelAt);
  if (!r.ok()) return fail(r.error());

  out.lists.resize(listCount);
  for (std::size_t i = 0; i < listCount; ++i) {
    VisibilityList& list = out.lists[i];
    list.count = r.u32(at[i]);
    list.countView1 = r.u8(at[i] + 4);
    list.countView23 = r.u8(at[i] + 5);
    list.nearOther = r.u8(at[i] + 6);
    list.nearView1 = r.u8(at[i] + 7);
    if (!r.ok()) return fail("list " + std::to_string(i) + ": " + r.error());
    if (list.count > blockCount) return fail("list " + std::to_string(i) + " holds more blocks than the course has");
    if (std::max({std::uint32_t{list.countView1}, std::uint32_t{list.countView23}, std::uint32_t{list.nearOther}, std::uint32_t{list.nearView1}}) > list.count) {
      return fail("list " + std::to_string(i) + " has a header count above its length");
    }
    const auto bytes = r.bytes(at[i] + kListHeaderBytes, std::size_t{list.count} * 2);
    if (!r.ok()) return fail("list " + std::to_string(i) + ": " + r.error());
    list.blocks.resize(list.count);
    for (std::uint32_t k = 0; k < list.count; ++k) {
      list.blocks[k] = static_cast<std::uint16_t>(bytes[2 * k] | bytes[2 * k + 1] << 8);
      if (list.blocks[k] >= blockCount) return fail("list " + std::to_string(i) + " names block " + std::to_string(list.blocks[k]) + " of " + std::to_string(blockCount));
    }
  }

  // The lists tile: in pointer order each ends where the next begins, and the last ends at or before the block records.
  std::vector<std::size_t> order(listCount);
  std::iota(order.begin(), order.end(), std::size_t{0});
  std::sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) { return at[a] < at[b]; });
  for (std::size_t k = 0; k + 1 < listCount; ++k) {
    if (at[order[k]] + listBytes(out.lists[order[k]].count) != at[order[k + 1]]) return fail("list " + std::to_string(order[k]) + " does not end where the next begins");
  }
  if (at[order.back()] + listBytes(out.lists[order.back()].count) > recordsAt) return fail("the last list runs into the block records");
  return core::Outcome<CourseVisibility>::success(std::move(out));
}

std::uint64_t hashVisibility(const CourseVisibility& visibility) {
  std::uint64_t hash = core::kFnvOffset;
  hash = core::mixValue(hash, static_cast<std::uint32_t>(visibility.sections()));
  hash = core::mixValue(hash, visibility.nodeShift);
  for (const VisibilityList& list : visibility.lists) {
    hash = core::mixValue(hash, list.count);
    hash = core::mixValue(hash, list.countView1);
    hash = core::mixValue(hash, list.countView23);
    hash = core::mixValue(hash, list.nearOther);
    hash = core::mixValue(hash, list.nearView1);
    for (const std::uint16_t block : list.blocks) hash = core::mixValue(hash, block);
  }
  return hash;
}

}  // namespace kamata::assets::geometry
