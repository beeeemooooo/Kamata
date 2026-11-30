#include "assets/geometry/course_props.h"

#include <string>

#include "assets/geometry/part_set.h"

namespace kamata::assets::geometry {
namespace {

constexpr std::size_t kLargestTable = 64;  // the files hold 1 or 25 entries; a larger count is a misread

core::Outcome<CourseProps> fail(const std::string& what) { return core::Outcome<CourseProps>::failure("course props: " + what); }

}  // namespace

core::Outcome<CourseProps> liftCourseProps(const FileView& file) {
  FileReader r(file);
  const std::size_t count = r.u32(0);
  if (!r.ok()) return fail(r.error());
  if (count == 0 || count > kLargestTable) return fail("a table of " + std::to_string(count) + " entries");
  std::vector<std::size_t> at(count);
  for (std::size_t i = 0; i < count; ++i) at[i] = r.pointer(4 + 4 * i, 0);
  if (!r.ok()) return fail(r.error());
  for (std::size_t i = 0; i + 1 < count; ++i) {
    if (at[i] >= at[i + 1]) return fail("the table's entries are not in ascending order");
  }
  CourseProps props;
  for (std::size_t i = 0; i + 1 < count; ++i) props.frameChains.push_back({at[i], at[i + 1] - at[i]});
  auto parts = liftPartSet(file, at[count - 1]);
  if (!parts.ok()) return fail(parts.error);
  props.parts = std::move(parts.value);
  return core::Outcome<CourseProps>::success(std::move(props));
}

}  // namespace kamata::assets::geometry
