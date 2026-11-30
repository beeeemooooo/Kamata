#include "assets/geometry/part_set.h"

#include <cstdio>
#include <string>

namespace kamata::assets::geometry {
namespace {

constexpr std::size_t kMaxParts = 128;  // a model has 15 to about 25 parts per set, the props 20, the scenery objects' set 75 (docs/behaviour/scenery-objects.md 1.1); a larger count is a misread

}  // namespace

core::Outcome<std::vector<CarPart>> liftPartSet(const FileView& file, std::size_t setAt) {
  using Result = core::Outcome<std::vector<CarPart>>;
  FileReader r(file);
  const std::size_t count = r.u32(setAt);
  if (!r.ok()) return Result::failure(r.error());
  if (count == 0 || count > kMaxParts) {
    char where[48];
    std::snprintf(where, sizeof where, " at offset 0x%zX", setAt);
    return Result::failure("a part set of " + std::to_string(count) + " parts" + where);
  }
  std::vector<CarPart> parts;
  parts.reserve(count);
  for (std::size_t i = 0; i < count; ++i) {
    const std::size_t source = r.pointer(setAt + 4 + 8 * i, setAt);
    if (!r.ok()) return Result::failure("part " + std::to_string(i) + ": " + r.error());
    const std::uint32_t word = r.u32(setAt + 4 + 8 * i + 4);
    if (!r.ok()) return Result::failure("part " + std::to_string(i) + "'s word: " + r.error());
    auto part = liftCarPart(file, source);
    if (!part.ok()) return Result::failure("part " + std::to_string(i) + ": " + part.error);
    part.value.reflectionStrength = static_cast<std::uint8_t>(word >> 24);
    parts.push_back(std::move(part.value));
  }
  return Result::success(std::move(parts));
}

}  // namespace kamata::assets::geometry
