#pragma once
// The layout of a car's texture file (docs/formats/CAR_PAINT.md, 1), owned here for the paint and for the walk of the sections: word 0 is the section count, the
// next six words the offsets of the sections, and a section is a palette upload (0x440 bytes: four setup quadwords, then 256 colour words) followed by the DMA tags of
// its chain.
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

#include "core/outcome.h"

namespace kamata::assets {

inline constexpr std::uint32_t kCarFileSections = 6;
inline constexpr std::size_t kCarFileHeaderBytes = 4 + 4 * kCarFileSections;
inline constexpr std::size_t kCarPaletteInSection = 0x40;  // the palette's words, after the upload's setup quadwords
inline constexpr std::size_t kCarPaletteBytes = 0x400;     // 256 words
inline constexpr std::size_t kCarChainInSection = 0x440;   // the chain's tags, after the palette upload

// The entry of a model's ten that holds the texture file of body variant 0 (variants 1 and 2 follow): `firstCarEntry + entriesPerCar * model + 4 + variant`.
inline constexpr std::size_t kCarTextureFileEntry = 4;
inline constexpr std::int32_t kCarBodyVariants = 3;

using CarFileSections = std::array<std::uint32_t, kCarFileSections>;

// The offsets of the six sections. Fails, naming the section, for a file that does not start with the count, whose offsets leave the file (a section must hold its
// palette upload) or are not increasing.
core::Outcome<CarFileSections> carTextureSections(std::span<const std::uint8_t> file);

}  // namespace kamata::assets
