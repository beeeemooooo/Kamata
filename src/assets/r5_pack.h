#pragma once
// The pack container of R5.ALL (docs/formats/R5_ALL.md 5): a u32 count, that many u32 section offsets, then the sections. Many entries are packs (the HUD's common
// file, the course map files); the course pack (course_pack.h) is a stricter case of it.
#include <cstdint>
#include <span>

#include "core/outcome.h"

namespace kamata::assets {

// How many sections `pack` holds. Fails for a pack shorter than its count.
core::Outcome<std::uint32_t> r5PackSectionCount(std::span<const std::uint8_t> pack);

// The bytes of section `index` of `pack`. A section ends where the next begins and the last ends with the pack. Fails, saying what is wrong, for a pack shorter
// than its count, an index past the count, an offset table that runs past the pack, offsets that fall, and an offset past the end.
core::Outcome<std::span<const std::uint8_t>> r5PackSection(std::span<const std::uint8_t> pack, std::uint32_t index);

}  // namespace kamata::assets
