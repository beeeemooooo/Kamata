#include "assets/prop_placements.h"

#include <cmath>
#include <string>

namespace kamata::assets {
namespace {

constexpr std::size_t kLongestList = 512;   // the lists hold 11 to 93 records; a longer one is a misread

core::Outcome<std::vector<PropPlacement>> fail(const std::string& what) { return core::Outcome<std::vector<PropPlacement>>::failure("prop placements: " + what); }

}  // namespace

core::Outcome<std::vector<PropPlacement>> readPropPlacements(const ExecutableImage& image, const ReleaseInfo& release, std::uint32_t group) {
  const PropsRelease& props = release.props;
  if (group >= props.groups) return fail("course group " + std::to_string(group) + ", and the table holds " + std::to_string(props.groups));
  ImageReader reader(image);
  std::uint32_t at = reader.u32(props.listTable + 4 * group);
  if (!reader.status().ok()) return fail(reader.status().error);
  std::vector<PropPlacement> out;
  for (;; at += 2) {
    const auto number = static_cast<std::int16_t>(reader.u16(at));
    if (!reader.status().ok()) return fail(reader.status().error);
    if (number == -1) break;
    if (number < 0 || out.size() >= kLongestList) return fail("the list of group " + std::to_string(group) + " does not end with -1 within " + std::to_string(kLongestList) + " records");
    const std::uint32_t record = props.records + props.recordStride * static_cast<std::uint32_t>(number);
    PropPlacement placement;
    placement.kind = reader.u32(record);
    placement.yaw = reader.f32(record + 4);
    for (std::uint32_t axis = 0; axis < 3; ++axis) placement.position[axis] = reader.f32(record + 8 + 4 * axis);
    if (!reader.status().ok()) return fail(reader.status().error);
    if (!std::isfinite(placement.yaw) || !std::isfinite(placement.position[0]) || !std::isfinite(placement.position[1]) || !std::isfinite(placement.position[2])) {
      return fail("record " + std::to_string(number) + " holds a float that is not finite");
    }
    out.push_back(placement);
  }
  return core::Outcome<std::vector<PropPlacement>>::success(std::move(out));
}

}  // namespace kamata::assets
