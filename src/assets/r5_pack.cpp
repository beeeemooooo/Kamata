#include "assets/r5_pack.h"

#include <string>

#include "core/byte_io.h"

namespace kamata::assets {

core::Outcome<std::uint32_t> r5PackSectionCount(std::span<const std::uint8_t> pack) {
  core::ByteReader reader(pack);
  const std::uint32_t count = reader.u32();
  if (!reader.ok()) return core::Outcome<std::uint32_t>::failure("a pack shorter than its count");
  return core::Outcome<std::uint32_t>::success(count);
}

core::Outcome<std::span<const std::uint8_t>> r5PackSection(std::span<const std::uint8_t> pack, std::uint32_t index) {
  using Result = core::Outcome<std::span<const std::uint8_t>>;
  const auto sections = r5PackSectionCount(pack);
  if (!sections.ok()) return Result::failure(sections.error);
  const std::uint32_t count = sections.value;
  core::ByteReader reader(pack.subspan(4));
  const std::string what = "section " + std::to_string(index) + " of a pack of " + std::to_string(count);
  if (index >= count) return Result::failure(what + ": past the count");
  if (std::size_t{4} + std::size_t{4} * count > pack.size()) return Result::failure(what + ": the offset table runs past the pack");
  std::uint64_t from = 0, to = pack.size();
  std::uint64_t previous = 0;
  for (std::uint32_t i = 0; i < count; ++i) {
    const std::uint64_t offset = reader.u32();
    if (offset < previous || offset > pack.size()) return Result::failure(what + ": the offsets fall or lie past the pack");
    previous = offset;
    if (i == index) from = offset;
    if (i == index + 1) to = offset;
  }
  return Result::success(pack.subspan(static_cast<std::size_t>(from), static_cast<std::size_t>(to - from)));
}

}  // namespace kamata::assets
