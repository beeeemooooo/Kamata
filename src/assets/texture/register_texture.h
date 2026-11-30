#pragma once
// Reading the texture a texture register value names out of an image memory (docs/formats/GS_IMAGE_MEMORY.md, 6): the texels in the mode the register gives and,
// for an indexed texture, its palette. Shared by the car path (which limits it to the cache's areas) and the HUD (which does not).
#include <cstdint>
#include <map>
#include <optional>

#include "assets/texture/cpu_texture.h"
#include "assets/texture/gs_image_memory.h"
#include "core/outcome.h"

namespace kamata::assets {

// The fields of the register (the chip's own layout).
struct RegisterFields {
  std::uint32_t texelBlock = 0;
  std::uint32_t widthIn64 = 0;
  std::uint32_t formatCode = 0;
  std::uint32_t widthLog2 = 0;
  std::uint32_t heightLog2 = 0;
  std::uint32_t paletteBlock = 0;
  std::uint32_t paletteFormat = 0;
  std::uint32_t paletteMode = 0;
  std::uint32_t paletteOffset = 0;  // in groups of 16 entries
};

RegisterFields parseTextureRegister(std::uint64_t texture);

// Where a texture's texels and palette may lie, in blocks of 256 bytes: texels in [firstTexelBlock, endTexelBlock), palettes in [endTexelBlock, endPaletteBlock).
struct TextureArea {
  std::uint32_t firstTexelBlock = 0;
  std::uint32_t endTexelBlock = 0;
  std::uint32_t endPaletteBlock = 0;
};

// The texture `fields` name, read from `memory`: 4-bit or 8-bit indexed with a 32-bit palette in the first layout, or 32-bit colour, each texel and palette
// entry inside `area` when one is given (the memory wraps at its end as the chip's does). Fails, saying which field, for anything else.
core::Outcome<CpuTexture> readRegisterTexture(const gs::ImageMemory& memory, const RegisterFields& fields, const std::optional<TextureArea>& area);

// A rectangle of a texture, in texels from its top left corner.
struct TextureRect {
  std::uint32_t u = 0, v = 0, width = 0, height = 0;
};

// The rectangle of texels a caller will look at, by register: the union of the rectangles added for the register (cut at the texture's top left corner; the texture's own size cuts it at the other
// sides). A register that was named has an entry even when its rectangle is empty. Asking for a register never named is a contract violation (it aborts).
class RegisterRects {
 public:
  void include(std::uint64_t texture, std::int64_t u, std::int64_t v, std::int64_t width, std::int64_t height);
  TextureRect of(std::uint64_t texture) const;

 private:
  struct Extent {
    std::int64_t u0 = 0, v0 = 0, u1 = 0, v1 = 0;
    bool any = false;
  };
  std::map<std::uint64_t, Extent> byRegister_;
};

// Part of a register's texture: `texture` holds only the texels of the rectangle (width and height those of the part, indices or colours row after row; the palette is whole), which starts at (u, v) of
// the full texture, `fullWidth` x `fullHeight` texels in all.
struct RegisterWindow {
  CpuTexture texture;
  std::uint32_t u = 0, v = 0;
  std::uint32_t fullWidth = 0, fullHeight = 0;
};

// `readRegisterTexture` for the part of the texture inside `wanted` (cut to the texture): the same checks and failures, the same texels, but only those texels are read from the memory.
core::Outcome<RegisterWindow> readRegisterTextureRect(const gs::ImageMemory& memory, const RegisterFields& fields, const std::optional<TextureArea>& area, const TextureRect& wanted);

}  // namespace kamata::assets
