#include "assets/camera_path_selector.h"

#include <string>

namespace kamata::assets {
namespace {

core::Outcome<CameraPathSelector> fail(const std::string& what) { return core::Outcome<CameraPathSelector>::failure("camera-path selector: " + what); }

}  // namespace

std::uint32_t CameraPathSelector::entryOf(std::int32_t group, std::int32_t courseSub, std::int32_t direction) const {
  // `0x240FF0`: sltiu against the group count and the sub count, movz to 0 when it is not below.
  const std::uint32_t g = static_cast<std::uint32_t>(group) < groups ? static_cast<std::uint32_t>(group) : 0;
  const std::uint32_t s = static_cast<std::uint32_t>(courseSub) < subsPerGroup ? static_cast<std::uint32_t>(courseSub) : 0;
  const std::uint32_t half = direction != 0 ? groups * subsPerGroup : 0;
  return words[half + g * subsPerGroup + s];
}

core::Outcome<CameraPathSelector> readCameraPathSelector(const ExecutableImage& image, const ReleaseInfo& release) {
  const CameraPathRelease& row = release.cameraPath;
  const std::uint32_t count = 2 * row.groups * row.subsPerGroup;
  if (count == 0) return fail("the release row has no table");
  CameraPathSelector selector;
  selector.groups = row.groups;
  selector.subsPerGroup = row.subsPerGroup;
  selector.words.resize(count);
  ImageReader reader(image);
  for (std::uint32_t i = 0; i < count; ++i) selector.words[i] = reader.u32(row.selectorTable + 4 * i);
  if (!reader.status().ok()) return fail(reader.status().error);
  for (std::uint32_t i = 0; i < count; ++i) {
    const std::uint32_t word = selector.words[i];
    if (word < row.firstEntry || word - row.firstEntry >= row.entryCount) {
      return fail("word " + std::to_string(i) + " is " + std::to_string(word) + ", not one of the " + std::to_string(row.entryCount) + " camera-path entries from " + std::to_string(row.firstEntry));
    }
  }
  return core::Outcome<CameraPathSelector>::success(std::move(selector));
}

}  // namespace kamata::assets
