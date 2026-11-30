#pragma once
// Reading an indexed texture out of an image memory: the texel indices of a rectangle and the entries of a 32-bit palette. The two
// halves a car's texture (car_texture_readback.h) and a course's (course_texture_reader.h) have in common; each decides for itself
// which places of memory it accepts and which fields of its draw register it reads.
#include <array>
#include <cstdint>
#include <vector>

#include "assets/texture/gs_address.h"
#include "assets/texture/gs_image_memory.h"

namespace kamata::assets::gs {

// The index of palette entry `entry` (0 to 255, counted from the start of the palette's 16 x 16 block of 32-bit pixels): entries run in
// rows of 16, except that the groups of eight at 8 to 15 and 16 to 23 of every 32 trade places between the upload in order and the
// reading by index (docs/formats/GS_IMAGE_MEMORY.md, 6).
std::uint32_t paletteSlot(std::uint32_t entry);

// The block of 256 bytes that holds the 32-bit word at place `wordPlace`, and the block that holds the byte or nibble at `place` of an
// indexed buffer of mode `format`.
std::uint32_t blockOfWord(std::uint32_t wordPlace);
std::uint32_t blockOfIndexed(PixelFormat format, std::uint32_t place);

// The `count` entries of the palette at block `paletteBlock`, from entry `firstEntry`, placed from index 0 of the result (the rest zero). `firstEntry + count` must not pass 256 (a contract: it aborts).
std::array<std::uint32_t, 256> readPalette(const ImageMemory& memory, std::uint32_t paletteBlock, std::uint32_t firstEntry, std::uint32_t count);

// The block of the palette entry `entry` of the palette at `paletteBlock` (to check it lies where the caller allows).
std::uint32_t paletteEntryBlock(std::uint32_t paletteBlock, std::uint32_t entry);

// The indices of the `width` x `height` texture in `texels`, row after row.
std::vector<std::uint8_t> readIndices(const ImageMemory& memory, const PixelBuffer& texels, std::uint32_t width, std::uint32_t height);
// The same for the rectangle of `width` x `height` whose top left corner is (`x`, `y`) of the buffer.
std::vector<std::uint8_t> readIndices(const ImageMemory& memory, const PixelBuffer& texels, std::uint32_t x, std::uint32_t y, std::uint32_t width, std::uint32_t height);

}  // namespace kamata::assets::gs
