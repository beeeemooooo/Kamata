#include "assets/menu/menu_blocks.h"

#include <string>

#include "assets/r5_pack.h"
#include "assets/texture/course_chain.h"

namespace kamata::assets {
namespace {

std::uint32_t u16(std::span<const std::uint8_t> b, std::size_t at) { return b[at] | b[at + 1] << 8; }
std::uint32_t u32(std::span<const std::uint8_t> b, std::size_t at) { return u16(b, at) | u16(b, at + 2) << 16; }

// `0x250848`'s block: a u16 count, a u16 the loader overwrites with the count, then `count` u32 offsets into the block.
std::uint32_t relocationCountOf(std::span<const std::uint8_t> section) {
  if (section.size() < 8) return 0;
  const std::uint32_t count = u16(section, 0);
  if (count == 0 || u16(section, 2) > count || 4 + 4 * static_cast<std::size_t>(count) > section.size()) return 0;
  std::uint32_t last = 0;
  for (std::uint32_t i = 0; i < count; ++i) {
    const std::uint32_t offset = u32(section, 4 + 4 * i);
    if (offset >= section.size() || offset < last) return 0;
    last = offset;
  }
  return count;
}

}  // namespace

core::Outcome<MenuBlockPack> describeMenuPack(std::uint32_t entry, std::span<const std::uint8_t> bytes) {
  using Result = core::Outcome<MenuBlockPack>;
  const auto count = r5PackSectionCount(bytes);
  if (!count.ok()) return Result::failure("entry " + std::to_string(entry) + ": " + count.error);
  MenuBlockPack pack;
  pack.entry = entry;
  for (std::uint32_t s = 0; s < count.value; ++s) {
    const auto section = r5PackSection(bytes, s);
    if (!section.ok()) return Result::failure("entry " + std::to_string(entry) + ": " + section.error);
    MenuBlockSection out;
    out.bytes = static_cast<std::uint32_t>(section.value.size());
    out.relocationCount = relocationCountOf(section.value);
    out.chain = extractChainGifStream(section.value, DirectCodes::Either).ok();
    pack.sections.push_back(out);
  }
  return Result::success(std::move(pack));
}

core::Outcome<MenuBlocks> readMenuBlocks(R5Archive& archive, const MenuRelease& release) {
  using Result = core::Outcome<MenuBlocks>;
  MenuBlocks blocks;
  for (const std::uint32_t entry : {release.layoutEntry, release.blockEntries[0], release.blockEntries[1], release.backdropEntry, release.fontMeshEntry}) {
    const auto bytes = archive.readUnpacked(entry);
    if (!bytes.ok()) return Result::failure("entry " + std::to_string(entry) + ": " + bytes.error);
    auto pack = describeMenuPack(entry, bytes.value);
    if (!pack.ok()) return Result::failure(pack.error);
    blocks.packs.push_back(std::move(pack.value));
  }
  return Result::success(std::move(blocks));
}

}  // namespace kamata::assets
